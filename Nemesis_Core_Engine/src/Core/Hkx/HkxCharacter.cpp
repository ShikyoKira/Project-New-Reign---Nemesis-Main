#include "Core/Hkx/HkxCharacter.h"
#include "Core/Hkx/HkxNode.h"

#include "Core/CompileState.h"

#include "Logger.h"
#include "NemesisInfo.h"

#include "Utilities/Crc32.h"
#include "Utilities/StringExtension.h"

void nemesis::HkxCharacter::PopulateContentsFromFile(nemesis::HkxCharacter& character)
{
    VecNstr lines;
    GetFileLines(character.FilePath, lines, false);
    auto start_itr = lines.begin();

    while (!nemesis::HkxNode::IsNodeHeader((*start_itr).ToString()))
    {
        ++start_itr;
    }

    nemesis::SemanticManager manager;
    nemesis::LineStream stream(start_itr, lines.end());

    character.RegularNodes = std::make_unique<nemesis::CollectionObject>();

    while (!stream.IsEoF())
    {
        if ((*stream).find("</hksection>") != NOT_FOUND) break;

        nemesis::HkxNode* node_ptr;
        auto node = nemesis::HkxNode::ParseHkxNode(stream, manager, node_ptr);
        node_ptr->SetHkxDocument(&character);

        character.NodeMap[node_ptr->GetNodeId()] = node_ptr;
        character.RegularNodes->AddObject(std::move(node));
    }

    {
        std::scoped_lock<std::mutex> lock(character.ModInUsedListMutex);
        auto& mod_list = manager.GetModInUsedList();
        character.ModInUsedList.insert(mod_list.begin(), mod_list.end());
    }

    for (auto& node_pair : character.NodeMap)
    {
        if (node_pair.second->GetClassName() != "hkRootLevelContainer") continue;

        character.RootNode = node_pair.second;
        break;
    }
}

void nemesis::HkxCharacter::CompileFileAsHkx(const std::filesystem::path& filepath,
                                             nemesis::CompileState& state,
                                             nemesis::PlatformType platform,
                                             nemesis::HavokVersion version,
                                             bool include_xml) const
{
    Logger::Log(LITERAL_PATH("Compiling Target File: ") + PATH_TO_STRING(filepath));

    const bool is_build_info
        = nemesis::iequals(PATH_TO_STRING(filepath.filename()), LITERAL_PATH("build_info.hkx"));
    const bool skip_cache = is_build_info || NemesisInfo::IsNoCache();
    const bool is_default = !skip_cache && IsUnmodified(state);
    std::string hash;

    if (!skip_cache)
    {
        hash = is_default
                   ? GetDefaultCacheKey(platform, version)
                   : (GetHash(state) + static_cast<char>(platform) + static_cast<char>(version));
    }

    auto entry
        = (skip_cache || NemesisInfo::IsRebuildCache()) ? nullptr : nemesis::CacheManager::GetEntry(hash);

    if (entry)
    {
        CopyFromCacheSync(entry, filepath);

        if (!entry->AnimationOrder.empty())
        {
            for (const auto& anim : entry->AnimationOrder)
            {
                state.AddAnimationToOrder(anim);
            }
        }
        else
        {
            EnsureParsedAndPatched(state.GetSelectedMods());
            PopulateAnimationOrder(state);
        }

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

        CompileToHkxSync(hash,
                         filepath,
                         std::move(content),
                         state,
                         platform,
                         version,
                         include_xml,
                         &lines,
                         nullptr,
                         is_default,
                         state.GetAnimationOrderList());
    }

    Logger::Log(LITERAL_PATH("Compiled Target File: ") + PATH_TO_STRING(filepath));
}

void nemesis::HkxCharacter::ScheduleCompileFileAs(const std::filesystem::path& filepath,
                                                  nemesis::CompileState& state,
                                                  nemesis::PlatformType platform,
                                                  nemesis::HavokVersion version,
                                                  bool include_xml,
                                                  std::function<void()> callback) const
{
    const bool is_build_info
        = nemesis::iequals(PATH_TO_STRING(filepath.filename()), LITERAL_PATH("build_info.hkx"));
    const bool skip_cache = is_build_info || NemesisInfo::IsNoCache();
    const bool is_default = !skip_cache && IsUnmodified(state);
    std::string hash;

    if (!skip_cache)
    {
        hash = is_default
                   ? GetDefaultCacheKey(platform, version)
                   : (GetHash(state) + static_cast<char>(platform) + static_cast<char>(version));
    }

    auto entry
        = (skip_cache || NemesisInfo::IsRebuildCache()) ? nullptr : nemesis::CacheManager::GetEntry(hash);

    if (entry)
    {
        CopyFromCacheSync(entry, filepath, std::move(callback));

        if (!entry->AnimationOrder.empty())
        {
            for (const auto& anim : entry->AnimationOrder)
            {
                state.AddAnimationToOrder(anim);
            }
        }
        else
        {
            EnsureParsedAndPatched(state.GetSelectedMods());
            PopulateAnimationOrder(state);
        }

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
                         is_default,
                         state.GetAnimationOrderList());
    }
}

void nemesis::HkxCharacter::PopulateAnimationOrder(nemesis::CompileState& state) const
{
    auto uhandler_add = std::make_unique<void*>(nullptr);
    auto handler_add  = uhandler_add.get();

    auto animation_add = std::make_shared<std::function<void(nemesis::Line&, const nemesis::NObject&)>>(
        [handler_add, &state, this](nemesis::Line& line, const nemesis::NObject&)
        {
            if (line.find("</hkparam>") != NOT_FOUND)
            {
                state.RemoveAddLineHandler(*handler_add);
                auto& alter_anim_repo = state.GetAlterAnimRepository();
                auto alter_anim_list  = alter_anim_repo.GetAlterAnimationList();

                auto& ex_anim_repo = state.GetExAnimationRepository();
                auto anim_list     = ex_anim_repo.GetExAnimationList(TargetPath);

                for (auto& anim : anim_list)
                {
                    state.AddAnimationToOrder(anim->string());
                }

                if (alter_anim_repo.IsSupportedCharacter(TargetPath))
                {
                    for (auto& alter_anim : alter_anim_list)
                    {
                        state.AddAnimationToOrder(nemesis::to_utf8_string(alter_anim));
                    }
                }

                return;
            }

            std::string str_value;

            if (!TryGetValueInHkcString(line, str_value)) return;

            state.AddAnimationToOrder(str_value);
        });

    (*handler_add) = state.InsertAddLineHandler(
        [handler_add, &state, animation_add](nemesis::Line& line)
        {
            if (line.find(R"(<hkparam name="animationNames" numelements=)") == NOT_FOUND) return;

            auto address = *handler_add;
            *handler_add = state.InsertAddLineHandler(*animation_add);
            state.RemoveAddLineHandler(address);
        });

    DeqNstr scratch;

    {
        std::scoped_lock<std::mutex> lock(NodeMutex);

        for (const auto& [id, node_ptr] : NodeMap)
        {
            if (node_ptr->GetClassName() != "hkbCharacterStringData") continue;

            node_ptr->CompileTo(scratch, state);
            break;
        }
    }
}

void nemesis::HkxCharacter::CompileTo(DeqNstr& lines, nemesis::CompileState& state) const
{
    const auto out_ver = NemesisInfo::OutputVersion();
    lines.emplace_back(R"(<?xml version="1.0" encoding="ascii"?>)", 1);
    lines.emplace_back(R"(<hkpackfile classversion=")" + std::to_string(nemesis::GetFileVersion(out_ver))
                           + R"(" contentsversion=")" + nemesis::GetStringVersion(out_ver)
                           + R"(" toplevelobject=")" + RootNode->GetNodeId() + R"(">)",
                       2);
    lines.emplace_back("", 3);
    lines.emplace_back(R"(	<hksection name="__data__">)", 4);
    lines.emplace_back("", 5);

    auto uhandler_add    = std::make_unique<void*>(nullptr);
    auto handler_add     = uhandler_add.get();
    auto animation_count = std::make_shared<size_t>(0);

    auto animation_add = std::make_shared<std::function<void(nemesis::Line&, const nemesis::NObject&)>>(
        [handler_add, &state, this](nemesis::Line& line, const nemesis::NObject& obj)
        {
            if (line.find("</hkparam>") != NOT_FOUND)
            {
                state.RemoveAddLineHandler(*handler_add);
                auto& alter_anim_repo = state.GetAlterAnimRepository();
                auto alter_anim_list  = alter_anim_repo.GetAlterAnimationList();

                auto& ex_anim_repo = state.GetExAnimationRepository();
                auto anim_list     = ex_anim_repo.GetExAnimationList(TargetPath);
                std::string new_ex_lines;

                for (auto& anim : anim_list)
                {
                    nemesis::Line new_line("\t\t\t\t<hkcstring>" + XmlStringEncode(anim->string())
                                           + "</hkcstring>\n");
                    state.RaiseAddLineEvent(new_line, obj);
                    new_ex_lines.append(new_line);
                    state.AddAnimationToOrder(anim->string());
                }

                if (alter_anim_repo.IsSupportedCharacter(TargetPath))
                {
                    for (auto& alter_anim : alter_anim_list)
                    {
                        nemesis::Line new_line("\t\t\t\t<hkcstring>"
                                               + XmlStringEncode(nemesis::to_utf8_string(alter_anim))
                                               + "</hkcstring>\n");
                        state.RaiseAddLineEvent(new_line, obj);
                        new_ex_lines.append(new_line);
                        state.AddAnimationToOrder(nemesis::to_utf8_string(alter_anim));
                    }
                }

                line = nemesis::Line(
                    new_ex_lines + line.ToString(), line.GetLineNumber(), line.GetFilePathPtr());
                return;
            }

            std::string str_value;

            if (!TryGetValueInHkcString(line, str_value)) return;

            state.AddAnimationToOrder(str_value);
        });

    (*handler_add) = state.InsertAddLineHandler(
        [handler_add, &state, animation_add](nemesis::Line& line)
        {
            if (line.find(R"(<hkparam name="animationNames" numelements=)") == NOT_FOUND) return;

            auto address = *handler_add;
            *handler_add = state.InsertAddLineHandler(*animation_add);
            state.RemoveAddLineHandler(address);
        });

    DeqNstr character_lines;

    {
        std::scoped_lock<std::mutex> lock(NodeMutex);

        for (auto& node : NewNodes)
        {
            node.second->CompileTo(character_lines, state);
        }

        RegularNodes->CompileTo(character_lines, state);
    }

    DeqNstr template_lines    = CompileAllTemplates(state);
    DeqNstr subtemplate_lines = CompileAllSubTemplates(state);

    for (auto& line : subtemplate_lines)
    {
        lines.emplace_back(std::move(line));
    }

    for (auto& line : template_lines)
    {
        lines.emplace_back(std::move(line));
    }

    for (auto& line : character_lines)
    {
        lines.emplace_back(std::move(line));
    }

    lines.emplace_back("	</hksection>", lines.size() + 1);
    lines.emplace_back("", lines.size() + 1);
    lines.emplace_back("</hkpackfile>", lines.size() + 1);
}

void nemesis::HkxCharacter::SerializeTo(DeqNstr& lines) const
{
    const auto out_ver = NemesisInfo::OutputVersion();
    lines.emplace_back(R"(<?xml version="1.0" encoding="ascii"?>)", 1);
    lines.emplace_back(R"(<hkpackfile classversion=")" + std::to_string(nemesis::GetFileVersion(out_ver))
                           + R"(" contentsversion=")" + nemesis::GetStringVersion(out_ver)
                           + R"(" toplevelobject=")" + RootNode->GetNodeId() + R"(">)",
                       2);
    lines.emplace_back("", 3);
    lines.emplace_back(R"(	<hksection name="__data__">)", 4);
    lines.emplace_back("", 5);

    {
        std::scoped_lock<std::mutex> lock(NodeMutex);

        for (auto& node : NewNodes)
        {
            node.second->SerializeTo(lines);
        }

        RegularNodes->SerializeTo(lines);
    }

    lines.emplace_back("	</hksection>", lines.size() + 1);
    lines.emplace_back("", lines.size() + 1);
    lines.emplace_back("</hkpackfile>", lines.size() + 1);
}

UPtr<nemesis::NObject> nemesis::HkxCharacter::CloneNObject() const
{
    return Clone();
}

UPtr<nemesis::HkxCharacter> nemesis::HkxCharacter::Clone() const
{
    throw nemesis::NObjectException("nemesis::HkxCharacter cannot be cloned");
}

void nemesis::HkxCharacter::PopulateFromDisk() const
{
    PopulateContentsFromFile(*const_cast<nemesis::HkxCharacter*>(this));
}

UPtr<nemesis::HkxCharacter> nemesis::HkxCharacter::CreateLazy(const std::filesystem::path& filepath)
{
    Logger::Log(LITERAL_PATH("HkxCharacter: ") + PATH_TO_STRING(filepath));

    UPtr<nemesis::HkxCharacter> hkxfile_uptr(new nemesis::HkxCharacter());
    auto filename            = PATH_TO_STRING(filepath.filename());
    hkxfile_uptr->FilePath   = filepath;
    hkxfile_uptr->TargetPath = filepath.parent_path()
                               / ((nemesis::istarts_with(filename, LITERAL_PATH("nemesis_"))
                                       ? PATH_TO_STRING(filepath.stem()).substr(8)
                                       : PATH_TO_STRING(filepath.stem()))
                                  + LITERAL_PATH(".hkx"));
    hkxfile_uptr->RelativePath = PATH_TO_STRING(hkxfile_uptr->TargetPath)
                                     .substr(PATH_TO_STRING(NemesisInfo::DataPath()).length() + 1);
    hkxfile_uptr->IsParsed = false;

    auto cache_path = filepath;
    cache_path.replace_extension(LITERAL_PATH(".cache"));

    if (!std::filesystem::exists(cache_path)) return hkxfile_uptr;

    hkxfile_uptr->CachedFilePath = cache_path;
    return hkxfile_uptr;
}

UPtr<nemesis::HkxCharacter> nemesis::HkxCharacter::ParseFromFile(const std::filesystem::path& filepath)
{
    Logger::Log(LITERAL_PATH("HkxCharacter: ") + PATH_TO_STRING(filepath));

    UPtr<nemesis::HkxCharacter> hkxfile_uptr(new nemesis::HkxCharacter());
    auto filename            = PATH_TO_STRING(filepath.filename());
    hkxfile_uptr->FilePath   = filepath;
    hkxfile_uptr->TargetPath = filepath.parent_path()
                               / ((nemesis::istarts_with(filename, LITERAL_PATH("nemesis_"))
                                       ? PATH_TO_STRING(filepath.stem()).substr(8)
                                       : PATH_TO_STRING(filepath.stem()))
                                  + LITERAL_PATH(".hkx"));
    hkxfile_uptr->RelativePath = PATH_TO_STRING(hkxfile_uptr->TargetPath)
                                     .substr(PATH_TO_STRING(NemesisInfo::DataPath()).length() + 1);

    auto cache_path = filepath;
    cache_path.replace_extension(LITERAL_PATH(".cache"));

    if (std::filesystem::exists(cache_path))
    {
        hkxfile_uptr->CachedFilePath = cache_path;
    }

    PopulateContentsFromFile(*hkxfile_uptr);
    return hkxfile_uptr;
}

UPtr<nemesis::HkxCharacter> nemesis::HkxCharacter::ParseFromFile(const std::filesystem::path& filepath,
                                                                 nemesis::ThreadPool& thread_pool)
{
    Logger::Log(LITERAL_PATH("HkxCharacter: ") + PATH_TO_STRING(filepath));

    UPtr<nemesis::HkxCharacter> hkxfile_uptr(new nemesis::HkxCharacter());
    auto filename            = PATH_TO_STRING(filepath.filename());
    hkxfile_uptr->FilePath   = filepath;
    hkxfile_uptr->TargetPath = filepath.parent_path()
                               / ((nemesis::istarts_with(filename, LITERAL_PATH("nemesis_"))
                                       ? PATH_TO_STRING(filepath.stem()).substr(8)
                                       : PATH_TO_STRING(filepath.stem()))
                                  + LITERAL_PATH(".hkx"));
    hkxfile_uptr->RelativePath = PATH_TO_STRING(hkxfile_uptr->TargetPath)
                                     .substr(PATH_TO_STRING(NemesisInfo::DataPath()).length() + 1);

    auto cache_path = filepath;
    cache_path.replace_extension(LITERAL_PATH(".cache"));

    if (std::filesystem::exists(cache_path))
    {
        hkxfile_uptr->CachedFilePath = cache_path;
    }

    thread_pool.enqueue([hkxfile_ptr = hkxfile_uptr.get()] { PopulateContentsFromFile(*hkxfile_ptr); });
    return hkxfile_uptr;
}
