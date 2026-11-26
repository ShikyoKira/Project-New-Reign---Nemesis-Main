#include <atomic>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

#include "Core/Hkx/HkxNode.h"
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
}

int main()
{
    try
    {
        TestThreadPoolSuccessAndError();
        TestLineStreamTokens();
        TestHkxNodePatchAndMismatch();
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
