#include "Core/Hkx/HkxFile.h"
#include "Core/Hkx/HkxNode.h"

#include <chrono>

#include "Core/CoreObject.h"
#include "Core/Template/TemplateClass.h"

#include "Utilities/Algorithm.h"
#include "Utilities/Crc32.h"
#include "Utilities/File.h"
#include "Utilities/LimitedConcurrency.h"
#include "Utilities/OnScopeEnds.h"
#include "Utilities/Sha256.h"

#include "Logger.h"
#include "NemesisInfo.h"

extern std::atomic_bool StopProcessFlag;

#include "Serialize/NemxDeserializer.h"
#include "Serialize/PackfileSerializer.h"
#include "Serialize/XmlSerializer.h"

#include "Havok/hkPackfile.h"

DeqNstr nemesis::HkxFile::CompileAllTemplates(nemesis::CompileState& state) const
{
    DeqNstr template_lines;
    std::scoped_lock<std::mutex> lock(TemplateMutex);

    for (auto& templt_obj : TemplateMap)
    {
        auto& requests = state.GetRequests(templt_obj.first);

        if (requests.empty()) continue;

        size_t index = templt_obj.second->GetIndex();

        if (index == 0)
        {
            state.SetBaseRequest(nullptr);
            templt_obj.second->CompileTo(template_lines, state);
            continue;
        }

        for (auto& request : requests)
        {
            state.SetBaseRequest(request);
            templt_obj.second->CompileTo(template_lines, state);
        }
    }

    state.SetBaseRequest(nullptr);

    if (template_lines.empty()) return template_lines;

    return template_lines;
}

DeqNstr nemesis::HkxFile::CompileAllSubTemplates(nemesis::CompileState& state) const
{
    DeqNstr lines;
    auto subrequests = state.GetSubTemplateRequestList();

    if (subrequests.empty()) return lines;

    state.SetBaseRequest(nullptr);
    Vec<UPtr<nemesis::CompileState>> state_list;
    USetStr checker;

    for (auto& request : subrequests)
    {
        auto new_state = state.Clone();
        new_state->SetCurrentSubTemplateRequest(*request);
        auto template_name   = request->GetArgument(1);
        auto sub_templt_list = state.GetManager().GetTemplateRepository().GetSubTemplateList();
        const nemesis::SubTemplateObject* st_obj = nullptr;

        for (auto& each : sub_templt_list)
        {
            if (!nemesis::iequals(each->GetName(), template_name)) continue;

            st_obj = each;
            break;
        }

        if (!st_obj)
        {
            throw nemesis::NObjectException("SubTemplate cannot be found (\"" + template_name + "\")");
        }

        checker.insert(request->GetArgument(0));
        st_obj->CompileTo(lines, *new_state);
        lines.emplace_back("");

        if (new_state->GetSubTemplateRequestList().empty()) continue;

        state_list.emplace_back(std::move(new_state));
    }

    for (size_t i = 0; i < state_list.size(); ++i)
    {
        auto cur_state = state_list[i].get();

        for (auto& request : cur_state->GetSubTemplateRequestList())
        {
            auto& id = request->GetArgument(0);

            if (checker.find(id) != checker.end()) continue;

            auto new_state = state.Clone();
            new_state->SetCurrentSubTemplateRequest(*request);

            auto template_name   = request->GetArgument(1);
            auto sub_templt_list = state.GetManager().GetTemplateRepository().GetSubTemplateList();
            const nemesis::SubTemplateObject* st_obj = nullptr;

            for (auto& each : sub_templt_list)
            {
                if (!nemesis::iequals(each->GetName(), template_name)) continue;

                st_obj = each;
                break;
            }

            if (!st_obj)
            {
                throw nemesis::NObjectException("SubTemplate cannot be found (\"" + template_name + "\")");
            }

            checker.insert(id);
            st_obj->CompileTo(lines, *new_state);
            lines.emplace_back("");

            if (new_state->GetSubTemplateRequestList().empty()) continue;

            state_list.emplace_back(std::move(new_state));
        }
    }

    return lines;
}

void nemesis::HkxFile::CompileToHkxSync(const std::string& hash,
                                        const std::filesystem::path& hkx_path,
                                        std::string&& contents,
                                        nemesis::CompileState& state,
                                        nemesis::PlatformType platform,
                                        nemesis::HavokVersion version,
                                        bool include_xml,
                                        const DeqNstr* source_lines,
                                        std::function<void()> callback,
                                        bool is_default_cache,
                                        VecStr animation_order) const
{
    if (StopProcessFlag) return;

    if (hkx_path.has_parent_path())
    {
        std::error_code ec;
        std::filesystem::create_directories(hkx_path.parent_path(), ec);
    }

    std::filesystem::path debug_xml_path = hkx_path;
    debug_xml_path.replace_extension(".debug.xml");

    std::error_code rm_ec;
    std::filesystem::remove(debug_xml_path, rm_ec);

    bool output_xml = NemesisInfo::IsXmlOutput();

    if (include_xml && !output_xml)
    {
        std::ofstream file(debug_xml_path);

        if (!file.is_open())
        {
            std::error_code ec(errno, std::system_category());
            throw nemesis::NObjectException("Failed to open file: \""
                                            + nemesis::to_utf8_string(debug_xml_path)
                                            + "\"\nMessage: " + ec.message());
        }

        file << contents;
        file.close();
    }

    nemesis::PackfileSerializer ser(platform, version);
    std::string data;

    try
    {
        nemesis::NemxDeserializer des;
        des.LoadXml(std::move(contents));
        auto packfile = des.Deserialize();

        if (include_xml && output_xml)
        {
            nemesis::XmlSerializer xml_ser(version);
            xml_ser.Serialize(packfile);
            xml_ser.Save(debug_xml_path);
        }

        ser.Serialize(packfile);
        data = ser.RawData();
    }
    catch (const std::exception& ex)
    {
        std::filesystem::remove(hkx_path, rm_ec);
        std::regex rgx(R"(([,\s\(]Line\:)\s([0-9]+))");
        std::smatch match;
        std::string msg(ex.what());

        if (source_lines && std::regex_search(msg, match, rgx))
        {
            if (const nemesis::Line* src = FindSourceLine(*source_lines, std::stoul(match[2])))
            {
                msg = std::regex_replace(msg,
                                         rgx,
                                         "$1 " + std::to_string(src->GetLineNumber())
                                             + ", File: " + nemesis::to_utf8_string(src->GetFilePath()));
            }
        }

        throw nemesis::NObjectException(msg + "\nFailed to output hkx file (File: "
                                        + nemesis::to_utf8_string(hkx_path) + ")");
    }

    uint64_t checksum = 0;

    if (!hash.empty())
    {
        auto new_entry
            = nemesis::CacheManager::AddEntry(hash, data, is_default_cache, std::move(animation_order));
        checksum = new_entry->Crc32;
    }
    else
    {
        static nemesis::CRC32 crc32;
        checksum = static_cast<uint64_t>(crc32.FullCRC(data));
    }

    try
    {
        WriteFileIfChanged(hkx_path, data.data(), data.size(), checksum);
    }
    catch (const std::exception& ex)
    {
        throw nemesis::NObjectException(ex.what());
    }

    if (std::filesystem::exists(hkx_path))
    {
        if (!nemesis::iequals(PATH_TO_STRING(hkx_path.filename()), LITERAL_PATH("build_info.hkx")))
        {
            state.AddCheckSum(hkx_path, std::to_string(checksum));
        }

        if (callback) callback();
        return;
    }

    throw nemesis::NObjectException("Failed to output hkx file (File: " + nemesis::to_utf8_string(hkx_path)
                                    + ")");
}

void nemesis::HkxFile::CopyFromCacheSync(const SPtr<const nemesis::CacheEntry>& entry,
                                         const std::filesystem::path& output_path,
                                         std::function<void()> callback) const
{
    if (StopProcessFlag) return;

    std::filesystem::path debug_xml_path = output_path;
    debug_xml_path.replace_extension(".debug.xml");
    std::error_code rm_ec;
    std::filesystem::remove(debug_xml_path, rm_ec);

    try
    {
        WriteFileIfChanged(output_path, entry->Data.data(), entry->Data.size(), entry->Crc32);
    }
    catch (const std::exception& ex)
    {
        throw nemesis::NObjectException(ex.what());
    }

    if (callback) callback();
}

bool nemesis::HkxFile::IsUnmodified(nemesis::CompileState& state) const
{
    if (nemesis::iequals(PATH_TO_STRING(TargetPath.filename()), LITERAL_PATH("build_info.hkx"))) return false;

    const auto& selected_mods = state.GetSelectedMods();
    USetStr selected_set(selected_mods.begin(), selected_mods.end());

    for (const auto& mod : selected_mods)
    {
        if (ModInUsedList.find(mod) == ModInUsedList.end()) continue;

        return false;
    }

    for (const auto& [node_id, mod_obj] : NewNodes)
    {
        if (selected_set.find(mod_obj->GetStatement().GetExpression()) == selected_set.end()) continue;

        return false;
    }

    for (const auto& templt_list : TemplateMap)
    {
        if (state.GetRequests(templt_list.first).empty()) continue;

        return false;
    }

    for (const auto& [templt_path, templt_class] : PendingTemplateNodes)
    {
        if (!templt_class || state.GetRequests(templt_class->GetName()).empty()) continue;

        return false;
    }

    auto& ex_repo = state.GetExAnimationRepository();

    if (auto* ex_proj = ex_repo.GetProjectByBehavior(TargetPath))
    {
        if (!ex_proj->GetExAnimationPackList().empty()) return false;
    }

    if (ex_repo.GetProjectByCharacter(TargetPath) && !ex_repo.GetExAnimationList(TargetPath).empty())
    {
        return false;
    }

    auto& aa_repo = state.GetAlterAnimRepository();

    if (aa_repo.IsSupportedBehavior(TargetPath) || aa_repo.IsSupportedCharacter(TargetPath))
    {
        if (!aa_repo.GetPrefixList().empty() || !aa_repo.GetAlterAnimationList().empty()) return false;
    }

    return true;
}

std::string nemesis::HkxFile::GetFileFingerprint(const std::filesystem::path& filepath)
{
    std::error_code ec;
    uint64_t fsize = std::filesystem::file_size(filepath, ec);

    if (ec) fsize = 0;

    ec.clear();
    auto ftime    = std::filesystem::last_write_time(filepath, ec);
    int64_t mtime = ec ? 0 : static_cast<int64_t>(ftime.time_since_epoch().count());

    return nemesis::to_utf8_string(filepath) + "|" + std::to_string(fsize) + "|" + std::to_string(mtime);
}

std::string nemesis::HkxFile::FlattenCompiledLines(const DeqNstr& lines)
{
    size_t total_size = 0;

    for (const auto& line : lines)
    {
        total_size += line.length() + 1;
    }

    std::string content;
    content.reserve(total_size);

    for (const auto& line : lines)
    {
        content.append(line.ToString());
        content.push_back('\n');
    }

    return content;
}

const nemesis::Line* nemesis::HkxFile::FindSourceLine(const DeqNstr& lines, size_t target_line) noexcept
{
    size_t line_counter = 0;

    for (const auto& line : lines)
    {
        line_counter += std::count(line.begin(), line.end(), '\n') + 1;

        if (line_counter == target_line)
        {
            return line.GetFilePathPtr() ? &line : nullptr;
        }
    }

    return nullptr;
}

std::string nemesis::HkxFile::GetDefaultCacheKey(nemesis::PlatformType platform,
                                                 nemesis::HavokVersion version) const
{
    std::error_code ec;
    uint64_t fsize = std::filesystem::file_size(FilePath, ec);

    if (ec)
    {
        fsize = 0;
    }

    ec.clear();
    auto ftime    = std::filesystem::last_write_time(FilePath, ec);
    int64_t mtime = ec ? 0 : static_cast<int64_t>(ftime.time_since_epoch().count());

    return "DEFAULT|" + NemesisInfo::GetVersion() + "|" + nemesis::to_utf8_string(RelativePath) + "|"
           + std::to_string(fsize) + "|" + std::to_string(mtime) + "|"
           + std::to_string(static_cast<int>(platform)) + "|" + std::to_string(static_cast<int>(version));
}

std::filesystem::path nemesis::HkxFile::CompileFile(nemesis::CompileState& state,
                                                    nemesis::PlatformType platform,
                                                    nemesis::HavokVersion version,
                                                    bool include_xml) const
{
    std::filesystem::path target_path = NemesisInfo::PatchOutputPath(TargetPath);
    CompileFileAsHkx(target_path, state, platform, version, include_xml);
    return target_path;
}

void nemesis::HkxFile::CompileFileAsXml(const std::filesystem::path& filepath,
                                        nemesis::CompileState& state) const
{
    Logger::Log(LITERAL_PATH("Compiling Target File: ") + PATH_TO_STRING(filepath));

    EnsureParsedAndPatched(state.GetSelectedMods());
    DeqNstr lines = Compile(state);
    std::ostringstream stream;

    for (auto& line : lines)
    {
        stream << line + "\n";
    }

    std::ofstream file(filepath);

    if (!file.is_open())
    {
        std::error_code ec(errno, std::system_category());
        throw nemesis::NObjectException("Failed to open file: \"" + nemesis::to_utf8_string(filepath)
                                        + "\"\nMessage: " + ec.message());
    }

    file << stream.str();
    file.close();

    Logger::Log(LITERAL_PATH("Compiled Target File: ") + PATH_TO_STRING(filepath));
}

void nemesis::HkxFile::CompileFileAsHkx(const std::filesystem::path& filepath,
                                        nemesis::CompileState& state,
                                        nemesis::PlatformType platform,
                                        nemesis::HavokVersion version,
                                        bool include_xml) const
{
    Logger::Log(LITERAL_PATH("Compiling Target File: ") + PATH_TO_STRING(filepath));

    const bool is_build_info
        = nemesis::iequals(PATH_TO_STRING(filepath.filename()), LITERAL_PATH("build_info.hkx"));
    const bool skip_cache = NemesisInfo::IsNoCache();
    const bool is_default = !skip_cache && !is_build_info && IsUnmodified(state);
    std::string hash;

    if (!skip_cache)
    {
        if (is_build_info)
        {
            hash = "BUILD_INFO|" + std::to_string(state.GetManager().GetFullCheckSum()) + "|"
                   + std::to_string(static_cast<int>(platform)) + "|"
                   + std::to_string(static_cast<int>(version));
        }
        else
        {
            hash = is_default
                       ? GetDefaultCacheKey(platform, version)
                       : (GetHash(state) + static_cast<char>(platform) + static_cast<char>(version));
        }
    }

    auto entry
        = (skip_cache || NemesisInfo::IsRebuildCache()) ? nullptr : nemesis::CacheManager::GetEntry(hash);

    if (entry)
    {
        CopyFromCacheSync(entry, filepath);

        if (!is_build_info)
        {
            state.AddCheckSum(filepath, std::to_string(entry->Crc32));
        }
    }
    else
    {
        EnsureParsedAndPatched(state.GetSelectedMods());
        DeqNstr lines       = Compile(state);
        std::string content = FlattenCompiledLines(lines);

        CompileToHkxSync(
            hash, filepath, std::move(content), state, platform, version, include_xml, &lines, nullptr, is_default);
    }

    Logger::Log(LITERAL_PATH("Compiled Target File: ") + PATH_TO_STRING(filepath));
}

std::filesystem::path nemesis::HkxFile::ScheduleCompileFile(nemesis::CompileState& state,
                                                            nemesis::PlatformType platform,
                                                            nemesis::HavokVersion version,
                                                            bool include_xml) const
{
    std::filesystem::path target_path = NemesisInfo::PatchOutputPath(TargetPath);
    Logger::Log(LITERAL_PATH("Compiling Target File: ") + PATH_TO_STRING(target_path));

    ScheduleCompileFileAs(
        target_path,
        state,
        platform,
        version,
        include_xml,
        [target_path] { Logger::Log(LITERAL_PATH("Compiled Target File: ") + PATH_TO_STRING(target_path)); });
    return target_path;
}

void nemesis::HkxFile::ScheduleCompileFileAs(const std::filesystem::path& filepath,
                                             nemesis::CompileState& state,
                                             nemesis::PlatformType platform,
                                             nemesis::HavokVersion version,
                                             bool include_xml,
                                             std::function<void()> callback) const
{
    const bool is_build_info
        = nemesis::iequals(PATH_TO_STRING(filepath.filename()), LITERAL_PATH("build_info.hkx"));
    const bool skip_cache = NemesisInfo::IsNoCache();
    const bool is_default = !skip_cache && !is_build_info && IsUnmodified(state);
    std::string hash;

    if (!skip_cache)
    {
        if (is_build_info)
        {
            hash = "BUILD_INFO|" + std::to_string(state.GetManager().GetFullCheckSum()) + "|"
                   + std::to_string(static_cast<int>(platform)) + "|"
                   + std::to_string(static_cast<int>(version));
        }
        else
        {
            hash = is_default
                       ? GetDefaultCacheKey(platform, version)
                       : (GetHash(state) + static_cast<char>(platform) + static_cast<char>(version));
        }
    }

    auto entry
        = (skip_cache || NemesisInfo::IsRebuildCache()) ? nullptr : nemesis::CacheManager::GetEntry(hash);

    if (entry)
    {
        CopyFromCacheSync(entry, filepath, std::move(callback));

        if (!is_build_info)
        {
            state.AddCheckSum(filepath, std::to_string(entry->Crc32));
        }
    }
    else
    {
        EnsureParsedAndPatched(state.GetSelectedMods());
        DeqNstr lines;
        CompileTo(lines, state);

        std::string content = FlattenCompiledLines(lines);

        CompileToHkxSync(hash,
                         filepath,
                         std::move(content),
                         state,
                         platform,
                         version,
                         include_xml,
                         &lines,
                         std::move(callback),
                         is_default);
    }
}

void nemesis::HkxFile::ScheduleCompileFileAs(const std::filesystem::path& filepath,
                                             nemesis::CompileState& state,
                                             nemesis::PlatformType platform,
                                             nemesis::HavokVersion version,
                                             bool include_xml) const
{
    ScheduleCompileFileAs(filepath, state, platform, version, include_xml, [] {});
}

void nemesis::HkxFile::WaitForCompleteCompilation() const
{
    std::scoped_lock<std::mutex> lock(CompileFutureMutex);

    for (auto& future : CompileFuture)
    {
        future.get();
    }

    CompileFuture.clear();
}

void nemesis::HkxFile::AddTemplate(const SPtr<nemesis::TemplateObject>& templt_obj)
{
    std::scoped_lock<std::mutex> lock(TemplateMutex);
    TemplateMap[templt_obj->GetClassName()] = templt_obj;
}

void nemesis::HkxFile::AddPendingTemplateNode(const std::filesystem::path& templt_path,
                                              const nemesis::TemplateClass* templt_class)
{
    std::scoped_lock<std::mutex> lock(ParseMutex);
    PendingTemplateNodes.emplace_back(templt_path, templt_class);
}

void nemesis::HkxFile::AddPendingModNodePatch(const std::string& modcode,
                                              const std::filesystem::path& patch_path)
{
    {
        std::scoped_lock<std::mutex> lock(ParseMutex);
        PendingModNodePatches.emplace_back(modcode, patch_path);
        PendingModPatchMap[modcode].emplace_back(patch_path);
    }

    std::scoped_lock<std::mutex> lock(ModInUsedListMutex);
    ModInUsedList.insert(modcode);
}

void nemesis::HkxFile::AddPendingModBehaviorPatch(const std::string& modcode,
                                                  const std::filesystem::path& patch_path)
{
    {
        std::scoped_lock<std::mutex> lock(ParseMutex);
        PendingModBehaviorPatches.emplace_back(modcode, patch_path);
        PendingModPatchMap[modcode].emplace_back(patch_path);
    }

    std::scoped_lock<std::mutex> lock(ModInUsedListMutex);
    ModInUsedList.insert(modcode);
}

void nemesis::HkxFile::PopulateFromDisk() const
{
}

void nemesis::HkxFile::EnsureParsedAndPatched(const VecStr& selected_mods) const
{
    std::scoped_lock<std::mutex> lock(ParseMutex);

    if (IsParsed) return;

    auto* self = const_cast<nemesis::HkxFile*>(this);
    PopulateFromDisk();

    for (const auto& [templt_path, templt_class] : PendingTemplateNodes)
    {
        auto filename = nemesis::to_utf8_string(templt_path.stem());
        auto* node    = self->GetNodeById(filename);

        if (!node)
        {
            throw nemesis::Exception("Node id does not exist in behavior (Behavior: "
                                     + nemesis::to_utf8_string(templt_path) + ", Node Id: " + filename + ")");
        }

        auto m_node = nemesis::HkxNode::DeserializeFromFile(templt_path, templt_class);
        node->MatchAndUpdate(*m_node);
    }

    USetStr selected_set(selected_mods.begin(), selected_mods.end());
    UMap<std::string, USetStr> seen_nodes_by_mod;

    auto apply_node = [self](const std::string& mod_code, UPtr<nemesis::HkxNode>&& m_node)
    {
        auto* o_node = self->GetNodeById(m_node->GetNodeId());

        if (o_node)
        {
            o_node->MatchAndUpdate(mod_code, *m_node);
            return;
        }

        self->AddModNode(mod_code, std::move(m_node));
    };

    for (const auto& [mod_code, patch_path] : PendingModNodePatches)
    {
        if (selected_set.find(mod_code) == selected_set.end()) continue;

        seen_nodes_by_mod[mod_code].insert(nemesis::to_lower_copy(nemesis::to_utf8_string(patch_path.stem())));

        for (auto& m_node : nemesis::HkxNode::DeserializeListFromFile(patch_path))
        {
            apply_node(mod_code, std::move(m_node));
        }
    }

    for (const auto& [mod_code, patch_path] : PendingModBehaviorPatches)
    {
        if (selected_set.find(mod_code) == selected_set.end()) continue;

        auto seen_itr       = seen_nodes_by_mod.find(mod_code);
        const USetStr* seen = (seen_itr != seen_nodes_by_mod.end()) ? &seen_itr->second : nullptr;

        for (auto& m_node : nemesis::HkxNode::DeserializeListFromFile(patch_path, seen))
        {
            apply_node(mod_code, std::move(m_node));
        }
    }

    IsParsed = true;
}

void nemesis::HkxFile::AddModNode(const std::string& modcode, const std::filesystem::path& patch_path)
{
    std::scoped_lock<std::mutex> lock(ModInUsedListMutex);
    ModInUsedList.insert(modcode);

    if (!patch_path.empty())
    {
        ModPatchFiles[modcode].insert(GetFileFingerprint(patch_path));
    }
}

nemesis::HkxNode* nemesis::HkxFile::AddModNode(const std::string& modcode, UPtr<nemesis::HkxNode>&& node)
{
    nemesis::SemanticManager manager;
    auto* node_ptr       = node.get();
    auto patch_path      = node->GetFilePath();
    auto mod_obj
        = std::make_unique<nemesis::ModObject>(modcode, 0, patch_path, manager, std::move(node));

    {
        std::scoped_lock<std::mutex> lock(NodeMutex);
        NewNodes[node_ptr->GetNodeId()] = std::move(mod_obj);
    }

    auto& mod_list = manager.GetModInUsedList();

    {
        std::scoped_lock<std::mutex> lock(ModInUsedListMutex);
        ModInUsedList.insert(mod_list.begin(), mod_list.end());

        if (!patch_path.empty())
        {
            ModPatchFiles[modcode].insert(GetFileFingerprint(patch_path));
        }
    }

    return node_ptr;
}

nemesis::HkxNode* nemesis::HkxFile::GetNodeById(const std::string& node_id)
{
    auto itr = NodeMap.find(node_id);

    if (itr == NodeMap.end()) return nullptr;

    return itr->second;
}

const nemesis::HkxNode* nemesis::HkxFile::GetNodeById(const std::string& node_id) const
{
    auto itr = NodeMap.find(node_id);

    if (itr == NodeMap.end()) return nullptr;

    return itr->second;
}

const std::filesystem::path& nemesis::HkxFile::GetFilePath() const noexcept
{
    return FilePath;
}

const std::filesystem::path& nemesis::HkxFile::GetTargetPath() const noexcept
{
    return TargetPath;
}

const std::filesystem::path& nemesis::HkxFile::GetCachedFilePath() const noexcept
{
    return CachedFilePath;
}

const std::filesystem::path& nemesis::HkxFile::GetRelativePath() const noexcept
{
    return RelativePath;
}

bool nemesis::HkxFile::IsSameAsCached(nemesis::CompileState& state) const
{
    if (!std::filesystem::exists(CachedFilePath)) return false;

    auto mods = state.GetSelectedMods();

    for (auto& mod : mods)
    {
        if (ModInUsedList.find(mod) != ModInUsedList.end()) return false;
    }

    for (auto& templt_list : TemplateMap)
    {
        auto& requests = state.GetRequests(templt_list.first);

        if (!requests.empty()) return false;
    }

    return true;
}

size_t nemesis::HkxFile::GetSize() const
{
    if (!IsParsed)
    {
        std::error_code ec;
        auto sz = std::filesystem::file_size(FilePath, ec);
        return ec ? 0 : static_cast<size_t>(sz);
    }

    return NodeMap.size() + RegularNodes->Size();
}

std::string nemesis::HkxFile::GetHash(nemesis::CompileState& state) const
{
    std::ostringstream oss;
    oss << "HkxFile:" << NemesisInfo::GetVersion() << "|" << GetFileFingerprint(FilePath) << "\n";

    {
        std::scoped_lock<std::mutex> lock(ModInUsedListMutex);

        for (auto& mod : state.GetSelectedMods())
        {
            if (ModInUsedList.find(mod) == ModInUsedList.end()) continue;

            oss << "Mod:" << mod << "\n";

            SetStr fps;
            auto patch_itr = ModPatchFiles.find(mod);

            if (patch_itr != ModPatchFiles.end())
            {
                fps.insert(patch_itr->second.begin(), patch_itr->second.end());
            }

            auto pend_itr = PendingModPatchMap.find(mod);

            if (pend_itr != PendingModPatchMap.end())
            {
                for (const auto& p : pend_itr->second)
                {
                    fps.insert(GetFileFingerprint(p));
                }
            }

            for (const auto& fp : fps)
            {
                oss << "Patch:" << fp << "\n";
            }
        }
    }

    SetStr hash_set;

    for (auto& templt_obj : TemplateMap)
    {
        auto& requests = state.GetRequests(templt_obj.first);

        if (requests.empty()) continue;

        hash_set.insert(requests.get_hash());
        hash_set.insert(templt_obj.first + ":" + templt_obj.second->GetHash());
    }

    for (const auto& [templt_path, templt_class] : PendingTemplateNodes)
    {
        if (!templt_class) continue;

        auto& requests = state.GetRequests(templt_class->GetName());

        if (requests.empty()) continue;

        hash_set.insert(requests.get_hash());
        hash_set.insert("TmpltNode:" + GetFileFingerprint(templt_path));
    }

    for (auto& sub_templt_obj : state.GetManager().GetTemplateRepository().GetSubTemplateList())
    {
        hash_set.insert(sub_templt_obj->GetHash());
    }

    // Include ExAnimation inputs that affect this behavior/character file
    auto& ex_repo = state.GetExAnimationRepository();

    if (auto* ex_proj = ex_repo.GetProjectByBehavior(TargetPath))
    {
        auto packs = ex_proj->GetExAnimationPackList();
        oss << "ExAnimBehavior:" << packs.size() << "\n";

        for (auto* pack : packs)
        {
            oss << "ExPack:" << pack->GetName() << ":" << pack->GetOrder() << ":"
                << pack->GetRequestList().size() << "\n";
        }

        for (auto* anim_path : ex_proj->GetExAnimationList())
        {
            oss << "ExBhvAnim:" << nemesis::to_utf8_string(*anim_path) << "\n";
        }
    }

    if (auto* ex_proj = ex_repo.GetProjectByCharacter(TargetPath))
    {
        auto packs = ex_proj->GetExAnimationPackList();
        oss << "ExAnimCharacter:" << packs.size() << "\n";

        for (auto* anim_path : ex_repo.GetExAnimationList(TargetPath))
        {
            oss << "ExAnim:" << nemesis::to_utf8_string(*anim_path) << "\n";
        }
    }

    // Include Alternate Animation inputs if this file participates in AA
    auto& aa_repo = state.GetAlterAnimRepository();

    if (aa_repo.IsSupportedBehavior(TargetPath) || aa_repo.IsSupportedCharacter(TargetPath))
    {
        for (const auto& prefix : aa_repo.GetPrefixList())
        {
            oss << "AAPrefix:" << prefix.GetId() << ":" << prefix.GetName() << "\n";
        }

        for (const auto& anim_path : aa_repo.GetAlterAnimationList())
        {
            oss << "AAAnim:" << nemesis::to_utf8_string(anim_path) << "\n";
        }
    }

    for (auto& hash : hash_set)
    {
        oss << hash << "\n";
    }

    return nemesis::SHA256::hex(oss.str());
}

bool nemesis::HkxFile::TryGetValueInHkcString(const std::string& line, std::string& value)
{
    size_t pos = line.find("<hkcstring>");

    if (pos == NOT_FOUND) return false;

    size_t cpos = line.find("</hkcstring>", pos);

    if (cpos == NOT_FOUND) return false;

    value = line.substr(pos + 11, cpos - pos - 11);
    return true;
}
