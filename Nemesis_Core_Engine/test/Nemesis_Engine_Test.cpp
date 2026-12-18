#include <atomic>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

#include "Core/CacheManager.h"
#include "Core/EngineContext.h"
#include "Core/Hkx/HkxFile.h"
#include "Core/Hkx/HkxNode.h"
#include "Logger.h"
#include "NemesisInfo.h"
#include "Core/LineStream.h"
#include "Core/NObject.h"
#include "Core/SemanticManager.h"

#include "Utilities/ConditionSyntax.h"
#include "Utilities/ThreadPool.h"

std::atomic_bool StopProcessFlag(false);

namespace
{
    int g_failures = 0;

    void Check(bool cond, const char* expr, int line)
    {
        if (!cond)
        {
            std::cerr << "[FAIL] Line " << line << ": " << expr << std::endl;
            ++g_failures;
        }
    }

#define CHECK(expr) Check((expr), #expr, __LINE__)

    VecNstr SplitToLines(const std::string& text)
    {
        VecNstr lines;
        std::istringstream iss(text);
        std::string line;
        size_t line_num = 1;

        while (std::getline(iss, line))
        {
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }

            lines.emplace_back(line, line_num++, "memory_test.nemx");
        }

        return lines;
    }

    UPtr<nemesis::HkxNode> ParseNode(const std::string& text)
    {
        VecNstr lines = SplitToLines(text);
        nemesis::LineStream stream(lines.begin(), lines.end());
        nemesis::SemanticManager manager;
        auto node = std::make_unique<nemesis::HkxNode>();
        nemesis::HkxNode::Deserialize(*node, stream, manager);
        return node;
    }

    void TestThreadPoolSuccessAndError()
    {
        StopProcessFlag = false;

        // Normal execution
        {
            std::atomic<int> counter(0);
            nemesis::ThreadPool pool(2);

            for (int i = 0; i < 8; ++i)
            {
                pool.enqueue([&counter]() { ++counter; });
            }

            pool.join_all();
            CHECK(counter.load() == 8);
            CHECK(!pool.has_error());
        }

        // Worker exception must wake wait_for_all() without deadlocking
        {
            bool caught_thread_exception = false;

            try
            {
                nemesis::ThreadPool pool(2);
                pool.enqueue([]() { throw std::runtime_error("intentional test failure"); });

                for (int i = 0; i < 16; ++i)
                {
                    pool.enqueue([]() {});
                }

                pool.wait_for_all();
            }
            catch (const nemesis::ThreadPool::ThreadException&)
            {
                caught_thread_exception = true;
            }

            CHECK(caught_thread_exception);
            StopProcessFlag = false;
        }
    }

    void TestLineStreamTokens()
    {
        const std::string sample = "<!-- GOTO ^2^ -->\n"
                                   "<!-- MOD_CODE_OPEN ~testmod~ -->\n"
                                   "\t\t\t<hkparam name=\"flag\">true</hkparam>\n"
                                   "<!-- MOD_CODE_ORIGINAL -->\n"
                                   "\t\t\t<hkparam name=\"flag\">false</hkparam>\n"
                                   "<!-- MOD_CODE_CLOSE -->\n"
                                   "<!-- GOTOEND -->\n";

        VecNstr lines = SplitToLines(sample);
        nemesis::LineStream stream(lines.begin(), lines.end());

        CHECK(stream.GetToken().Type == nemesis::LineStream::TokenType::GO_TO);
        ++stream;
        CHECK(stream.GetToken().Type == nemesis::LineStream::TokenType::MOD_OPEN);
        ++stream;
        CHECK(stream.GetToken().Type == nemesis::LineStream::TokenType::NONE);
        ++stream;
        CHECK(stream.GetToken().Type == nemesis::LineStream::TokenType::MOD_ORG);
        ++stream;
        CHECK(stream.GetToken().Type == nemesis::LineStream::TokenType::NONE);
        ++stream;
        CHECK(stream.GetToken().Type == nemesis::LineStream::TokenType::MOD_CLOSE);
        ++stream;
        CHECK(stream.GetToken().Type == nemesis::LineStream::TokenType::GO_TO_END);
    }

    void TestHkxNodePatchAndMismatch()
    {
        const std::string vanilla_xml
            = "\t\t<hkobject name=\"#0085\" class=\"hkbBehaviorGraphStringData\" signature=\"0xc713064e\">\n"
              "\t\t\t<hkparam name=\"eventNames\" numelements=\"2\">\n"
              "\t\t\t\t<hkcstring>attackStart</hkcstring>\n"
              "\t\t\t\t<hkcstring>attackStop</hkcstring>\n"
              "\t\t\t</hkparam>\n"
              "\t\t</hkobject>\n";

        const std::string patch_xml
            = "\t\t<hkobject name=\"#0085\" class=\"hkbBehaviorGraphStringData\" signature=\"0xc713064e\">\n"
              "<!-- GOTO ^4^ -->\n"
              "<!-- MOD_CODE_OPEN ~testmod~ -->\n"
              "\t\t\t\t<hkcstring>CustomModEvent</hkcstring>\n"
              "<!-- MOD_CODE_CLOSE -->\n"
              "<!-- GOTOEND -->\n";

        auto vanilla = ParseNode(vanilla_xml);
        auto patch   = ParseNode(patch_xml);

        CHECK(vanilla->GetNodeId() == "#0085");
        CHECK(vanilla->GetClassName() == "hkbBehaviorGraphStringData");

        vanilla->MatchAndUpdate("testmod", *patch);

        auto serialized      = vanilla->Serialize();
        bool found_new_event = false;

        for (const auto& line : serialized)
        {
            if (line.find("CustomModEvent") != NOT_FOUND)
            {
                found_new_event = true;
                break;
            }
        }

        CHECK(found_new_event);

        // Mismatched original line must throw NObjectException
        const std::string bad_patch_xml
            = "\t\t<hkobject name=\"#0085\" class=\"hkbBehaviorGraphStringData\" signature=\"0xc713064e\">\n"
              "<!-- GOTO ^2^ -->\n"
              "<!-- MOD_CODE_OPEN ~testmod~ -->\n"
              "\t\t\t\t<hkcstring>newEvent</hkcstring>\n"
              "<!-- MOD_CODE_ORIGINAL -->\n"
              "\t\t\t\t<hkcstring>wrongOriginalLine</hkcstring>\n"
              "<!-- MOD_CODE_CLOSE -->\n"
              "<!-- GOTOEND -->\n";

        auto vanilla2  = ParseNode(vanilla_xml);
        auto bad_patch = ParseNode(bad_patch_xml);
        bool threw     = false;

        try
        {
            vanilla2->MatchAndUpdate("testmod", *bad_patch);
        }
        catch (const nemesis::NObjectException&)
        {
            threw = true;
        }

        CHECK(threw);
    }

    void TestJsonIpcAndEngineContext()
    {
        // Verify EngineContext default construction and safe Reset()
        {
            nemesis::EngineContext ctx;
            CHECK(ctx.GetObjectRepository() == nullptr);
            CHECK(ctx.GetModRepository() == nullptr);
            CHECK(ctx.GetCompilationManager() == nullptr);
            ctx.Reset();
        }

        // Verify Logger::EmitJson and Logger::Log produce valid NDJSON when IsJsonOutput() is true
        const bool prev_json = NemesisInfo::IsJsonOutput();
        NemesisInfo::IsJsonOutput(true);

        std::ostringstream captured;
        auto* prev_buf = std::cout.rdbuf(captured.rdbuf());

        Logger::EmitJson({{"type", "progress"}, {"step", 10}, {"max", 120}});
        Logger::EmitJson({{"type", "ready"}});
#ifdef _WIN32
        std::filesystem::path unicode_path(L"E:\\test environment \x30C6\x30FC\x30B9\x30C8\\\x4EEE" L"data");
        std::wstring logged_wide = LITERAL_PATH("Data Directory: ") + PATH_TO_STRING(unicode_path);
        std::string logged_utf8  = nemesis::transform_to(logged_wide);
        Logger::EmitJson({{"type", "log"}, {"message", logged_utf8}});
#endif

        std::cout.rdbuf(prev_buf);
        NemesisInfo::IsJsonOutput(prev_json);

        std::istringstream lines(captured.str());
        std::string line1, line2;
        CHECK(static_cast<bool>(std::getline(lines, line1)));
        CHECK(static_cast<bool>(std::getline(lines, line2)));

        auto j1 = nlohmann::json::parse(line1);
        auto j2 = nlohmann::json::parse(line2);
        CHECK(j1["type"] == "progress");
        CHECK(j1["step"] == 10);
        CHECK(j1["max"] == 120);
        CHECK(j2["type"] == "ready");
#ifdef _WIN32
        std::string line3;
        CHECK(static_cast<bool>(std::getline(lines, line3)));
        auto j3 = nlohmann::json::parse(line3);
        CHECK(j3["type"] == "log");
        CHECK(j3["message"] == std::string("Data Directory: E:\\test environment \xE3\x83\x86\xE3\x83\xBC\xE3\x82\xB9\xE3\x83\x88\\\xE4\xBB\xAE" "data"));
#endif
        // Verify Logger::LogKey emits structured key/args/message NDJSON
        const auto prev_log_path = Logger::LoggerPath;
        auto temp_log            = std::filesystem::temp_directory_path() / "nemesis_logkey_test.txt";
        Logger::SetPath(temp_log);
        NemesisInfo::IsJsonOutput(true);
        std::ostringstream key_captured;
        prev_buf = std::cout.rdbuf(key_captured.rdbuf());
        Logger::LogKey("engine.active_mod", "Active Mod 1: moda", {"1", "moda"});
        Logger::LogKey("engine.error_unknown", "[ERROR] Unknown exception captured");
        std::cout.rdbuf(prev_buf);
        NemesisInfo::IsJsonOutput(prev_json);
        Logger::LoggerPath = prev_log_path;
        std::error_code ec_log;
        std::filesystem::remove(temp_log, ec_log);

        std::istringstream key_lines(key_captured.str());
        std::string kline1, kline2;
        CHECK(static_cast<bool>(std::getline(key_lines, kline1)));
        CHECK(static_cast<bool>(std::getline(key_lines, kline2)));
        auto kj1 = nlohmann::json::parse(kline1);
        auto kj2 = nlohmann::json::parse(kline2);
        CHECK(kj1["type"] == "log");
        CHECK(kj1["key"] == "engine.active_mod");
        CHECK(kj1["args"].size() == 2);
        CHECK(kj1["args"][0] == "1");
        CHECK(kj1["args"][1] == "moda");
        CHECK(kj1["message"] == "Active Mod 1: moda");
        CHECK(kj2["type"] == "error");
        CHECK(kj2["key"] == "engine.error_unknown");
        CHECK(kj2["args"].empty());
    }

    void TestCacheManagerRoundTripAndSafety()
    {
        auto temp_dir   = std::filesystem::temp_directory_path() / "nemesis_cache_test";
        auto cache_file = temp_dir / "nemesis.cache";
        std::error_code ec;
        std::filesystem::remove_all(temp_dir, ec);

        nemesis::CacheManager::Clear();

        const std::string bin_payload("payload_1\0binary", 16);
        nemesis::CacheManager::AddEntry("key_alpha", bin_payload, false);
        auto first_ref = nemesis::CacheManager::GetEntry("key_alpha");
        CHECK(first_ref != nullptr);
        CHECK(first_ref->Data.size() == 16);
        CHECK(!first_ref->IsDefault);
        CHECK(first_ref->Crc32 != 0);

        // Overwriting the key must not mutate the previously returned immutable snapshot
        nemesis::CacheManager::AddEntry("key_alpha", "payload_2", false);
        auto second_ref = nemesis::CacheManager::GetEntry("key_alpha");
        CHECK(second_ref != nullptr && second_ref->Data == "payload_2");
        CHECK(first_ref->Data.size() == 16);

        // Default (unmodified) entry preserves IsDefault flag and precomputed CRC32
        nemesis::CacheManager::AddEntry("DEFAULT|vanilla_bhv", "default_hkx_bytes", true);
        auto default_ref = nemesis::CacheManager::GetEntry("DEFAULT|vanilla_bhv");
        CHECK(default_ref != nullptr && default_ref->IsDefault && default_ref->Crc32 != 0);

        nemesis::CacheManager::SaveFile(cache_file);
        CHECK(std::filesystem::exists(cache_file));

        nemesis::CacheManager::Clear();
        CHECK(nemesis::CacheManager::GetEntry("key_alpha") == nullptr);

        nemesis::CacheManager::LoadFile(cache_file);
        auto loaded_alpha   = nemesis::CacheManager::GetEntry("key_alpha");
        auto loaded_default = nemesis::CacheManager::GetEntry("DEFAULT|vanilla_bhv");
        CHECK(loaded_alpha != nullptr && loaded_alpha->Data == "payload_2" && !loaded_alpha->IsDefault);
        CHECK(loaded_default != nullptr && loaded_default->IsDefault
              && loaded_default->Data == "default_hkx_bytes"
              && loaded_default->Crc32 == default_ref->Crc32);

        // Corrupted cache file must not serve corrupted entries
        {
            std::ofstream corrupt(cache_file, std::ios::binary | std::ios::trunc);
            corrupt.write("BADMAGIC", 8);
        }
        nemesis::CacheManager::LoadFile(cache_file);
        CHECK(nemesis::CacheManager::GetEntry("DEFAULT|vanilla_bhv") == nullptr);

        nemesis::CacheManager::Clear();
        std::filesystem::remove_all(temp_dir, ec);
    }

    struct TestBundledHkxFile : public nemesis::HkxFile
    {
        Vec<UPtr<nemesis::HkxNode>> OwnedNodes;

        TestBundledHkxFile()
        {
            IsParsed = false;
        }

        void AddBaseNode(UPtr<nemesis::HkxNode> node)
        {
            NodeMap[node->GetNodeId()] = node.get();
            OwnedNodes.emplace_back(std::move(node));
        }

        void RunPatch(const VecStr& selected_mods)
        {
            EnsureParsedAndPatched(selected_mods);
        }

        bool HasNewNode(const std::string& id) const
        {
            return NewNodes.find(id) != NewNodes.end();
        }

        void CompileTo(DeqNstr&, nemesis::CompileState&) const override {}
        void SerializeTo(DeqNstr&) const override {}
        UPtr<nemesis::NObject> CloneNObject() const override { return nullptr; }
    };

    void TestBundledPatchAndNodeOverrides()
    {
        std::filesystem::path temp_dir = std::filesystem::temp_directory_path() / "nemesis_engine_bundled_test";
        std::error_code ec;
        std::filesystem::remove_all(temp_dir, ec);
        std::filesystem::create_directories(temp_dir / "0_master", ec);

        const std::string bundled_path_str = (temp_dir / "0_master.nemx").string();
        std::filesystem::path bundled_file = temp_dir / "0_master.nemx";
        std::filesystem::path override_085 = temp_dir / "0_master" / "#0085.nemx";
        std::filesystem::path suppress_086 = temp_dir / "0_master" / "#0086.nemx";

        // Bundled file with two delta nodes (#0085, #0086) and one new node (#testmod~1)
        {
            std::ofstream ofs(bundled_file);
            ofs << "\t\t<hkobject name=\"#0085\" class=\"hkbBehaviorGraphStringData\" signature=\"0xc713064e\">\n"
                   "<!-- GOTO ^4^ -->\n"
                   "<!-- MOD_CODE_OPEN ~testmod~ -->\n"
                   "\t\t\t\t<hkcstring>BundledEvent085</hkcstring>\n"
                   "<!-- MOD_CODE_CLOSE -->\n"
                   "<!-- GOTOEND -->\n\n"
                   "\t\t<hkobject name=\"#0086\" class=\"hkbBehaviorGraphStringData\" signature=\"0xc713064e\">\n"
                   "<!-- GOTO ^4^ -->\n"
                   "<!-- MOD_CODE_OPEN ~testmod~ -->\n"
                   "\t\t\t\t<hkcstring>BundledEvent086</hkcstring>\n"
                   "<!-- MOD_CODE_CLOSE -->\n"
                   "<!-- GOTOEND -->\n\n"
                   "\t\t<hkobject name=\"#testmod~1\" class=\"hkbManualSelectorGenerator\" signature=\"0xd932fab8\">\n"
                   "\t\t\t<hkparam name=\"name\">BundledNewNode</hkparam>\n"
                   "\t\t</hkobject>\n";
        }

        // Per-node MO2 override replacing #0085
        {
            std::ofstream ofs(override_085);
            ofs << "\t\t<hkobject name=\"#0085\" class=\"hkbBehaviorGraphStringData\" signature=\"0xc713064e\">\n"
                   "<!-- GOTO ^4^ -->\n"
                   "<!-- MOD_CODE_OPEN ~testmod~ -->\n"
                   "\t\t\t\t<hkcstring>OverrideEvent085</hkcstring>\n"
                   "<!-- MOD_CODE_CLOSE -->\n"
                   "<!-- GOTOEND -->\n";
        }

        // Empty per-node MO2 override suppressing #0086
        {
            std::ofstream ofs(suppress_086);
        }

        // 1. Verify DeserializeHkxNodesFromFile parses all 3 nodes from bundled file and 0 from empty file
        auto bundled_nodes = nemesis::HkxNode::DeserializeHkxNodesFromFile(bundled_file);
        CHECK(bundled_nodes.size() == 3);
        CHECK(bundled_nodes[0]->GetNodeId() == "#0085");
        CHECK(bundled_nodes[1]->GetNodeId() == "#0086");
        CHECK(bundled_nodes[2]->GetNodeId() == "#testmod~1");

        auto empty_nodes = nemesis::HkxNode::DeserializeHkxNodesFromFile(suppress_086);
        CHECK(empty_nodes.empty());

        // 2. Verify EnsureParsedAndPatched applies override for #0085, suppresses #0086, and keeps #testmod~1
        auto make_base_node = [](const std::string& id)
        {
            return ParseNode(
                "\t\t<hkobject name=\"" + id + "\" class=\"hkbBehaviorGraphStringData\" signature=\"0xc713064e\">\n"
                "\t\t\t<hkparam name=\"eventNames\" numelements=\"2\">\n"
                "\t\t\t\t<hkcstring>attackStart</hkcstring>\n"
                "\t\t\t\t<hkcstring>attackStop</hkcstring>\n"
                "\t\t\t</hkparam>\n"
                "\t\t</hkobject>\n");
        };

        TestBundledHkxFile hkx;
        hkx.AddBaseNode(make_base_node("#0085"));
        hkx.AddBaseNode(make_base_node("#0086"));
        hkx.AddPendingModBehaviorPatch("testmod", bundled_file);
        hkx.AddPendingModNodePatch("testmod", override_085);
        hkx.AddPendingModNodePatch("testmod", suppress_086);

        hkx.RunPatch({"testmod"});

        auto contains_text = [](const nemesis::HkxNode* node, const std::string& needle)
        {
            for (const auto& line : node->Serialize())
            {
                if (line.find(needle) != NOT_FOUND) return true;
            }

            return false;
        };

        CHECK(contains_text(hkx.GetNodeById("#0085"), "OverrideEvent085"));
        CHECK(!contains_text(hkx.GetNodeById("#0085"), "BundledEvent085"));
        CHECK(!contains_text(hkx.GetNodeById("#0086"), "BundledEvent086"));
        CHECK(hkx.HasNewNode("#testmod~1"));

        std::filesystem::remove_all(temp_dir, ec);
    }
}

int main()
{
    try
    {
        TestThreadPoolSuccessAndError();
        TestLineStreamTokens();
        TestHkxNodePatchAndMismatch();
        TestJsonIpcAndEngineContext();
        TestCacheManagerRoundTripAndSafety();
        TestBundledPatchAndNodeOverrides();
    }
    catch (const std::exception& ex)
    {
        std::cerr << "[FAIL] Unhandled exception: " << ex.what() << std::endl;
        return 1;
    }

    if (g_failures > 0)
    {
        std::cerr << g_failures << " test assertion(s) failed." << std::endl;
        return 1;
    }

    std::cout << "All Nemesis_Engine tests passed." << std::endl;
    return 0;
}
