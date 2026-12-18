#include <fstream>

#include "Core/Hkx/HkxBehavior.h"
#include "Core/Hkx/HkxNode.h"

#include "Core/AnimationRequestCollection.h"
#include "Core/CompilationManager.h"
#include "Core/CompileState.h"
#include "Core/IfObject.h"
#include "Core/Statement/Statement.h"

#include "Logger.h"
#include "NemesisInfo.h"

#include "Utilities/OnScopeEnds.h"
#include "Utilities/StringExtension.h"

namespace
{
    struct CompiledObjectBlock
    {
        std::string Id;
        size_t StartLine = 0;
        size_t EndLine   = 0;
        VecStr Refs;
    };

    bool IsNodeRefChar(unsigned char c) noexcept
    {
        return std::isalnum(c) != 0 || c == '_' || c == '$' || c == '~' || c == '-';
    }

    void ScanObjectLine(std::string_view line, int& depth, VecStr& refs)
    {
        size_t i = 0;

        while (i < line.size())
        {
            if (line.substr(i, 4) == "<!--")
            {
                size_t end_comment = line.find("-->", i + 4);

                if (end_comment == std::string_view::npos) break;

                i = end_comment + 3;
                continue;
            }

            if (line[i] == '<')
            {
                if (line.substr(i, 9) == "<hkobject"
                    && (i + 9 == line.size() || line[i + 9] == '>' || line[i + 9] == ' '
                        || line[i + 9] == '\t'))
                {
                    ++depth;
                    i += 9;
                    continue;
                }

                if (line.substr(i, 11) == "</hkobject>")
                {
                    --depth;
                    i += 11;
                    continue;
                }
            }
            else if (line[i] == '#')
            {
                size_t start = i++;

                while (i < line.size() && IsNodeRefChar(static_cast<unsigned char>(line[i])))
                {
                    ++i;
                }

                if (i - start > 1)
                {
                    refs.emplace_back(line.substr(start, i - start));
                }

                continue;
            }

            ++i;
        }
    }

    std::string ExtractModCodeFromPath(const std::filesystem::path& filepath)
    {
        std::string norm = nemesis::to_lower_copy(nemesis::to_utf8_string(filepath));
        std::replace(norm.begin(), norm.end(), '\\', '/');
        constexpr std::string_view marker = "/mods/";
        size_t pos                        = norm.rfind(marker);

        if (pos == NOT_FOUND) return "";

        size_t start = pos + marker.size();
        size_t end   = norm.find('/', start);

        if (end == NOT_FOUND || end <= start) return "";

        return norm.substr(start, end - start);
    }

    std::string ExtractModCodeFromNodeId(const std::string& node_id, const USetStr& selected_set)
    {
        if (node_id.size() < 3 || node_id[0] != '#') return "";

        size_t sep = node_id.find_first_of("~$", 1);

        if (sep == NOT_FOUND || sep <= 1) return "";

        std::string candidate = nemesis::to_lower_copy(node_id.substr(1, sep - 1));
        return (selected_set.find(candidate) != selected_set.end()) ? candidate : "";
    }

    bool PatchDeletesSymbol(const std::filesystem::path& patch_path,
                            const std::string& node_id,
                            bool is_bundled,
                            const std::string& symbol_name)
    {
        std::ifstream ifs(patch_path);

        if (!ifs.is_open()) return false;

        std::string target = nemesis::to_lower_copy("<hkcstring>" + symbol_name + "</hkcstring>");
        std::string line;
        bool in_target_node = !is_bundled;
        bool in_mod_open    = false;
        bool in_original    = false;
        bool mod_has        = false;
        bool orig_has       = false;

        while (std::getline(ifs, line))
        {
            if (is_bundled)
            {
                std::string_view cur_id;
                std::string_view cur_cls;

                if (nemesis::HkxNode::TryParseNodeHeader(line, cur_id, cur_cls))
                {
                    if (in_target_node) break;

                    in_target_node = nemesis::iequals(std::string(cur_id), node_id);
                    in_mod_open    = false;
                    in_original    = false;
                    mod_has        = false;
                    orig_has       = false;
                    continue;
                }

                if (!in_target_node) continue;
            }

            if (line.find("<!-- MOD_CODE_OPEN ") != NOT_FOUND
                || (line.find("<!-- MOD_CODE ~") != NOT_FOUND && line.find("OPEN -->") != NOT_FOUND))
            {
                in_mod_open = true;
                in_original = false;
                mod_has     = false;
                orig_has    = false;
                continue;
            }

            if (line.find("<!-- MOD_CODE_ORIGINAL -->") != NOT_FOUND
                || line.find("<!-- ORIGINAL -->") != NOT_FOUND)
            {
                in_mod_open = false;
                in_original = true;
                continue;
            }

            if (line.find("<!-- MOD_CODE_CLOSE -->") != NOT_FOUND
                || line.find("<!-- CLOSE -->") != NOT_FOUND)
            {
                if (orig_has && !mod_has) return true;

                in_mod_open = false;
                in_original = false;
                mod_has     = false;
                orig_has    = false;
                continue;
            }

            if (!in_mod_open && !in_original) continue;

            if (nemesis::to_lower_copy(line).find(target) == NOT_FOUND) continue;

            if (in_mod_open) mod_has = true;
            if (in_original) orig_has = true;
        }

        return false;
    }

    bool BundledPatchContainsNode(const std::filesystem::path& patch_path, const std::string& node_id)
    {
        std::ifstream ifs(patch_path);

        if (!ifs.is_open()) return false;

        std::string line;

        while (std::getline(ifs, line))
        {
            std::string_view cur_id;
            std::string_view cur_cls;

            if (!nemesis::HkxNode::TryParseNodeHeader(line, cur_id, cur_cls)) continue;

            if (nemesis::iequals(std::string(cur_id), node_id)) return true;
        }

        return false;
    }

    void LogSymbolConflict(const nemesis::CompileState::DeferredIdError& err,
                           const UMap<std::string, std::string>& bfs_parent,
                           const std::string& string_data_node_id,
                           const Vec<Pair<std::string, std::filesystem::path>>& pending_node_patches,
                           const Vec<Pair<std::string, std::filesystem::path>>& pending_behavior_patches,
                           const nemesis::CompileState& state)
    {
        const auto& selected_mods = state.GetSelectedMods();
        USetStr selected_set(selected_mods.begin(), selected_mods.end());

        // 1. Find which active mod deleted the symbol from hkbBehaviorGraphStringData (node patches first, then behavior patches)
        std::string deleter_mod;

        if (!string_data_node_id.empty())
        {
            USetStr seen_mods;

            for (const auto& [mod_code, patch_path] : pending_node_patches)
            {
                if (selected_set.find(mod_code) == selected_set.end()) continue;

                if (!nemesis::iequals(nemesis::to_utf8_string(patch_path.stem()), string_data_node_id))
                {
                    continue;
                }

                seen_mods.insert(mod_code);

                if (!PatchDeletesSymbol(patch_path, string_data_node_id, false, err.SymbolName)) continue;

                deleter_mod = mod_code;
                break;
            }

            if (deleter_mod.empty())
            {
                for (const auto& [mod_code, patch_path] : pending_behavior_patches)
                {
                    if (selected_set.find(mod_code) == selected_set.end()) continue;

                    if (seen_mods.find(mod_code) != seen_mods.end()) continue;

                    if (!PatchDeletesSymbol(patch_path, string_data_node_id, true, err.SymbolName)) continue;

                    deleter_mod = mod_code;
                    break;
                }
            }
        }

        // 2. Find which active mod requires the failing node (direct patch file or via BFS reachability path)
        std::string requirer_mod = ExtractModCodeFromPath(err.SourceFile);
        std::string via_node     = err.NodeId;

        if (!requirer_mod.empty() && selected_set.find(requirer_mod) == selected_set.end())
        {
            requirer_mod.clear();
        }

        if (requirer_mod.empty())
        {
            std::string cur = err.NodeId;
            USet<std::string> visited;

            while (!cur.empty() && visited.insert(cur).second)
            {
                std::string owner = ExtractModCodeFromNodeId(cur, selected_set);

                if (!owner.empty() && owner != deleter_mod)
                {
                    requirer_mod = std::move(owner);
                    via_node     = cur;
                    break;
                }

                USetStr seen_mods;

                for (const auto& [mod_code, patch_path] : pending_node_patches)
                {
                    if (mod_code == deleter_mod || selected_set.find(mod_code) == selected_set.end())
                    {
                        continue;
                    }

                    if (!nemesis::iequals(nemesis::to_utf8_string(patch_path.stem()), cur)) continue;

                    seen_mods.insert(mod_code);
                    requirer_mod = mod_code;
                    via_node     = cur;
                    break;
                }

                if (requirer_mod.empty())
                {
                    for (const auto& [mod_code, patch_path] : pending_behavior_patches)
                    {
                        if (mod_code == deleter_mod || selected_set.find(mod_code) == selected_set.end())
                        {
                            continue;
                        }

                        if (seen_mods.find(mod_code) != seen_mods.end()) continue;

                        if (!BundledPatchContainsNode(patch_path, cur)) continue;

                        requirer_mod = mod_code;
                        via_node     = cur;
                        break;
                    }
                }

                if (!requirer_mod.empty()) break;

                auto pit = bfs_parent.find(cur);

                if (pit == bfs_parent.end()) break;

                cur = pit->second;
            }
        }

        if (!deleter_mod.empty() && !requirer_mod.empty())
        {
            Logger::LogKey("engine.conflict_symbol_deleted",
                           "[CONFLICT] " + err.SymbolKind + " '" + err.SymbolName + "' was deleted by mod '"
                               + deleter_mod + "', but is still required by mod '" + requirer_mod
                               + "' (via node " + via_node + ")",
                           {err.SymbolKind, err.SymbolName, deleter_mod, requirer_mod, via_node});
            return;
        }

        if (!deleter_mod.empty())
        {
            Logger::LogKey("engine.conflict_symbol_deleted_vanilla",
                           "[CONFLICT] " + err.SymbolKind + " '" + err.SymbolName + "' was deleted by mod '"
                               + deleter_mod + "', but is still required by reachable node " + err.NodeId,
                           {err.SymbolKind, err.SymbolName, deleter_mod, err.NodeId});
            return;
        }

        if (!requirer_mod.empty())
        {
            Logger::LogKey("engine.conflict_symbol_missing_mod",
                           "[CONFLICT] " + err.SymbolKind + " '" + err.SymbolName + "' is referenced by mod '"
                               + requirer_mod + "' (node " + via_node
                               + "), but is not defined in behavior string data",
                           {err.SymbolKind, err.SymbolName, requirer_mod, via_node});
        }
    }

    void ValidateAndPruneDeferredIdErrors(
        DeqNstr& lines,
        const std::string& root_id,
        nemesis::CompileState& state,
        const std::string& string_data_node_id,
        const Vec<Pair<std::string, std::filesystem::path>>& pending_node_patches,
        const Vec<Pair<std::string, std::filesystem::path>>& pending_behavior_patches)
    {
        const auto& deferred = state.GetDeferredIdErrors();

        if (deferred.empty()) return;

        Vec<CompiledObjectBlock> blocks;
        UMap<std::string, size_t> id_to_block;

        bool in_object = false;
        int depth      = 0;
        CompiledObjectBlock current;

        for (size_t idx = 0; idx < lines.size(); ++idx)
        {
            std::string_view sv = lines[idx].ToString();

            if (!in_object)
            {
                std::string_view node_id;
                std::string_view class_name;

                if (!nemesis::HkxNode::TryParseNodeHeader(sv, node_id, class_name)) continue;

                in_object         = true;
                depth             = 1;
                current           = CompiledObjectBlock{};
                current.Id        = std::string(node_id);
                current.StartLine = idx;
                current.EndLine   = idx;

                if (sv.find("</hkobject>") == NOT_FOUND) continue;

                --depth;

                if (depth > 0) continue;

                id_to_block[current.Id] = blocks.size();
                blocks.emplace_back(std::move(current));
                in_object = false;
                continue;
            }

            ScanObjectLine(sv, depth, current.Refs);

            if (depth <= 0)
            {
                current.EndLine         = idx;
                id_to_block[current.Id] = blocks.size();
                blocks.emplace_back(std::move(current));
                in_object = false;
            }
        }

        if (id_to_block.find(root_id) == id_to_block.end())
        {
            throw nemesis::StatementException(deferred.front().ErrorMessage);
        }

        USet<std::string> reachable;
        UMap<std::string, std::string> bfs_parent;
        Deq<std::string> queue;
        reachable.insert(root_id);
        queue.push_back(root_id);

        while (!queue.empty())
        {
            std::string cur = std::move(queue.front());
            queue.pop_front();

            auto it = id_to_block.find(cur);

            if (it == id_to_block.end()) continue;

            for (const auto& ref : blocks[it->second].Refs)
            {
                if (id_to_block.find(ref) == id_to_block.end() || !reachable.insert(ref).second) continue;

                bfs_parent[ref] = cur;
                queue.push_back(ref);
            }
        }

        for (const auto& err : deferred)
        {
            if (reachable.find(err.NodeId) == reachable.end()) continue;

            LogSymbolConflict(err,
                              bfs_parent,
                              string_data_node_id,
                              pending_node_patches,
                              pending_behavior_patches,
                              state);
            throw nemesis::StatementException(err.ErrorMessage);
        }

        Vec<bool> keep(lines.size(), true);

        for (const auto& block : blocks)
        {
            if (reachable.find(block.Id) != reachable.end()) continue;

            for (size_t i = block.StartLine; i <= block.EndLine && i < keep.size(); ++i)
            {
                keep[i] = false;
            }
        }

        DeqNstr filtered;

        for (size_t i = 0; i < lines.size(); ++i)
        {
            if (!keep[i]) continue;

            filtered.emplace_back(std::move(lines[i]));
        }

        lines = std::move(filtered);
        state.ClearDeferredIdErrors();
    }
}

UPtr<nemesis::CollectionObject> nemesis::HkxBehavior::ParseDataNodes(nemesis::LineStream& stream,
                                                                     nemesis::SemanticManager& manager,
                                                                     nemesis::HkxBehavior& behavior)
{
    auto collection = std::make_unique<nemesis::CollectionObject>();

    while (!stream.IsEoF())
    {
        if (!nemesis::HkxNode::IsDataClass(stream)) break;

        nemesis::HkxNode* node_ptr;
        auto node                               = nemesis::HkxNode::ParseHkxNode(stream, manager, node_ptr);
        behavior.NodeMap[node_ptr->GetNodeId()] = node_ptr;
        node_ptr->SetHkxDocument(&behavior);
        collection->AddObject(std::move(node));
    }

    return collection;
}

UPtr<nemesis::CollectionObject> nemesis::HkxBehavior::ParseRegularNodes(nemesis::LineStream& stream,
                                                                        nemesis::SemanticManager& manager,
                                                                        nemesis::HkxBehavior& behavior)
{
    auto collection = std::make_unique<nemesis::CollectionObject>();

    while (!stream.IsEoF())
    {
        if ((*stream).find("</hksection>") != NOT_FOUND) return collection;

        nemesis::HkxNode* node_ptr;
        auto node                               = nemesis::HkxNode::ParseHkxNode(stream, manager, node_ptr);
        behavior.NodeMap[node_ptr->GetNodeId()] = node_ptr;
        node_ptr->SetHkxDocument(&behavior);
        collection->AddObject(std::move(node));
    }

    return collection;
}

void nemesis::HkxBehavior::PopulateContentsFromFile(nemesis::HkxBehavior& behavior)
{
    Logger::Log(LITERAL_PATH("Processing HkxBehavior: ") + PATH_TO_STRING(behavior.FilePath));

    VecNstr lines;
    GetFileLines(behavior.FilePath, lines, false);
    auto start_itr = lines.begin();

    while (!nemesis::HkxNode::IsNodeHeader((*start_itr).ToString()))
    {
        ++start_itr;
    }

    nemesis::SemanticManager manager;
    nemesis::LineStream stream(start_itr, lines.end());

    behavior.DataNodes    = ParseDataNodes(stream, manager, behavior);
    behavior.RegularNodes = ParseRegularNodes(stream, manager, behavior);

    {
        std::scoped_lock<std::mutex> lock(behavior.ModInUsedListMutex);
        auto& mod_list = manager.GetModInUsedList();
        behavior.ModInUsedList.insert(mod_list.begin(), mod_list.end());
    }

    for (auto& node_pair : behavior.NodeMap)
    {
        if (node_pair.second->GetClassName() != "hkRootLevelContainer") continue;

        behavior.RootNode = node_pair.second;
        break;
    }
}

void nemesis::HkxBehavior::CompileTo(DeqNstr& lines, nemesis::CompileState& state) const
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

    UPtr<int> obj_count_uptr = std::make_unique<int>(0);
    int* obj_count_ptr       = obj_count_uptr.get();

    UPtr<void*> uhandler_add = std::make_unique<void*>(nullptr);
    void** handler_add       = uhandler_add.get();

    auto var_info_add = std::make_shared<std::function<void(nemesis::Line&, const nemesis::NObject&)>>(
        [handler_add, &state, this, obj_count_ptr](nemesis::Line& line, const nemesis::NObject& obj)
        {
            if (line.find("<hkobject>") != NOT_FOUND)
            {
                (*obj_count_ptr)++;
                return;
            }

            if (line.find("</hkobject>") != NOT_FOUND)
            {
                (*obj_count_ptr)--;
                return;
            }

            if (line.find("</hkparam>") != NOT_FOUND && *obj_count_ptr == 0)
            {
                auto& alter_anim_repo = state.GetAlterAnimRepository();
                auto& repo            = state.GetExAnimationRepository();
                auto proj             = repo.GetProjectByBehavior(TargetPath);
                std::string new_lines;

                constexpr auto add_variable_info = [](std::string& new_lines,
                                                      const nemesis::NObject& obj,
                                                      const nemesis::CompileState& state)
                {
                    nemesis::Line new_line1("\t\t\t\t<hkobject>");
                    nemesis::Line new_line2("\t\t\t\t\t<hkparam name=\"role\">");
                    nemesis::Line new_line3("\t\t\t\t\t\t<hkobject>");
                    nemesis::Line new_line4("\t\t\t\t\t\t\t<hkparam name=\"role\">ROLE_DEFAULT</hkparam>");
                    nemesis::Line new_line5("\t\t\t\t\t\t\t<hkparam name=\"flags\">0</hkparam>");
                    nemesis::Line new_line6("\t\t\t\t\t\t</hkobject>");
                    nemesis::Line new_line7("\t\t\t\t\t</hkparam>");
                    nemesis::Line new_line8("\t\t\t\t\t<hkparam name=\"type\">VARIABLE_TYPE_INT32</hkparam>");
                    nemesis::Line new_line9("\t\t\t\t</hkobject>");

                    state.RaiseAddLineEvent(new_line1, obj);
                    state.RaiseAddLineEvent(new_line2, obj);
                    state.RaiseAddLineEvent(new_line3, obj);
                    state.RaiseAddLineEvent(new_line4, obj);
                    state.RaiseAddLineEvent(new_line5, obj);
                    state.RaiseAddLineEvent(new_line6, obj);
                    state.RaiseAddLineEvent(new_line7, obj);
                    state.RaiseAddLineEvent(new_line8, obj);
                    state.RaiseAddLineEvent(new_line9, obj);

                    new_lines.append(new_line1 + "\n");
                    new_lines.append(new_line2 + "\n");
                    new_lines.append(new_line3 + "\n");
                    new_lines.append(new_line4 + "\n");
                    new_lines.append(new_line5 + "\n");
                    new_lines.append(new_line6 + "\n");
                    new_lines.append(new_line7 + "\n");
                    new_lines.append(new_line8 + "\n");
                    new_lines.append(new_line9 + "\n");
                };

                if (proj)
                {
                    auto pack_list = proj->GetExAnimationPackList();

                    for (size_t i = 0; i < pack_list.size(); ++i)
                    {
                        add_variable_info(new_lines, obj, state);
                    }
                }

                if (alter_anim_repo.IsSupportedBehavior(TargetPath))
                {
                    for (size_t i = 0; i < alter_anim_repo.GetAlterAnimGroupList().size(); ++i)
                    {
                        add_variable_info(new_lines, obj, state);
                    }
                }

                if (nemesis::iequals(PATH_TO_STRING(TargetPath.filename()), LITERAL_PATH("build_info.hkx")))
                {
                    for (size_t i = 0; i < alter_anim_repo.GetAlterAnimGroupList().size(); ++i)
                    {
                        add_variable_info(new_lines, obj, state);
                    }

                    for (size_t i = 0; i < alter_anim_repo.GetPrefixList().size(); ++i)
                    {
                        add_variable_info(new_lines, obj, state);
                    }

                    auto& aa_group_list = alter_anim_repo.GetAlterAnimGroupList();

                    for (auto& group : aa_group_list)
                    {
                        auto& aa_list = group->GetAlterAnimationList();

                        if (aa_list.empty()) continue;

                        for (size_t i = 0; i < aa_list.front()->GetAnimationSetList().size(); ++i)
                        {
                            add_variable_info(new_lines, obj, state);
                        }
                    }

                    for (size_t i = 0; i < aa_group_list.size(); i++)
                    {
                        add_variable_info(new_lines, obj, state);
                    }
                }

                line
                    = nemesis::Line(new_lines + line.ToString(), line.GetLineNumber(), line.GetFilePathPtr());
                state.RemoveAddLineHandler(*handler_add);
                return;
            }
        });

    auto var_info_header_add = std::make_shared<std::function<void(nemesis::Line&)>>(
        [handler_add, &state, var_info_add](nemesis::Line& line)
        {
            if (line.find(R"(<hkparam name="variableInfos" numelements=)") == NOT_FOUND) return;

            auto address = *handler_add;
            *handler_add = state.InsertAddLineHandler(*var_info_add);
            state.RemoveAddLineHandler(address);
        });

    auto var_val_add = std::make_shared<std::function<void(nemesis::Line&, const nemesis::NObject&)>>(
        [handler_add, &state, this, var_info_header_add, obj_count_ptr](nemesis::Line& line,
                                                                        const nemesis::NObject& obj)
        {
            if (line.find("<hkobject>") != NOT_FOUND)
            {
                (*obj_count_ptr)++;
                return;
            }

            if (line.find("</hkobject>") != NOT_FOUND)
            {
                (*obj_count_ptr)--;
                return;
            }

            if (line.find("</hkparam>") != NOT_FOUND && *obj_count_ptr == 0)
            {
                auto& alter_anim_repo = state.GetAlterAnimRepository();
                auto& repo            = state.GetExAnimationRepository();
                auto proj             = repo.GetProjectByBehavior(TargetPath);
                std::string new_lines;

                constexpr auto add_variable_val = [](std::string& new_lines,
                                                     const std::string& val,
                                                     const nemesis::NObject& obj,
                                                     const nemesis::CompileState& state)
                {
                    nemesis::Line new_line1("\t\t\t\t<hkobject>");
                    nemesis::Line new_line2("\t\t\t\t\t<hkparam name=\"value\">" + val + "</hkparam>");
                    nemesis::Line new_line3("\t\t\t\t</hkobject>");

                    state.RaiseAddLineEvent(new_line1, obj);
                    state.RaiseAddLineEvent(new_line2, obj);
                    state.RaiseAddLineEvent(new_line3, obj);

                    new_lines.append(new_line1 + "\n");
                    new_lines.append(new_line2 + "\n");
                    new_lines.append(new_line3 + "\n");
                };

                if (proj)
                {
                    auto pack_list = proj->GetExAnimationPackList();

                    for (size_t i = 0; i < pack_list.size(); ++i)
                    {
                        add_variable_val(new_lines, "0", obj, state);
                    }
                }

                if (alter_anim_repo.IsSupportedBehavior(TargetPath))
                {
                    for (size_t i = 0; i < alter_anim_repo.GetAlterAnimGroupList().size(); ++i)
                    {
                        add_variable_val(new_lines, "0", obj, state);
                    }
                }

                if (nemesis::iequals(PATH_TO_STRING(TargetPath.filename()), LITERAL_PATH("build_info.hkx")))
                {
                    for (size_t i = 0; i < alter_anim_repo.GetAlterAnimGroupList().size(); ++i)
                    {
                        add_variable_val(new_lines, "0", obj, state);
                    }

                    for (auto& prefix : alter_anim_repo.GetPrefixList())
                    {
                        add_variable_val(new_lines, std::to_string(prefix.GetId()), obj, state);
                    }

                    auto& aa_group_list = alter_anim_repo.GetAlterAnimGroupList();

                    for (auto& group : aa_group_list)
                    {
                        auto& aa_list = group->GetAlterAnimationList();

                        if (aa_list.empty()) continue;

                        size_t slot_index = 1;

                        for (auto& aa_set : aa_list.front()->GetAnimationSetList())
                        {
                            add_variable_val(new_lines, std::to_string(slot_index), obj, state);
                            slot_index += aa_set->GetSize();
                        }
                    }

                    for (auto& group : aa_group_list)
                    {
                        add_variable_val(new_lines, std::to_string(group->GetId()), obj, state);
                    }
                }

                line
                    = nemesis::Line(new_lines + line.ToString(), line.GetLineNumber(), line.GetFilePathPtr());

                auto address = *handler_add;
                *handler_add = state.InsertAddLineHandler(*var_info_header_add);
                state.RemoveAddLineHandler(address);
                return;
            }
        });

    auto var_val_header_add = std::make_shared<std::function<void(nemesis::Line&)>>(
        [handler_add, &state, var_val_add](nemesis::Line& line)
        {
            if (line.find(R"(<hkparam name="wordVariableValues" numelements=)") == NOT_FOUND) return;

            auto address = *handler_add;
            *handler_add = state.InsertAddLineHandler(*var_val_add);
            state.RemoveAddLineHandler(address);
        });

    auto property_add = std::make_shared<std::function<void(nemesis::Line&)>>(
        [handler_add, &state, var_val_header_add](nemesis::Line& line)
        {
            if (line.find("</hkparam>") != NOT_FOUND)
            {
                auto address = *handler_add;
                *handler_add = state.InsertAddLineHandler(*var_val_header_add);
                state.RemoveAddLineHandler(address);
                return;
            }

            std::string str_value;

            if (!TryGetValueInHkcString(line, str_value)) return;

            state.AddPropertyName(str_value);
        });

    auto variable_add = std::make_shared<std::function<void(nemesis::Line&, const nemesis::NObject&)>>(
        [handler_add, &state, property_add, this](nemesis::Line& line, const nemesis::NObject& obj)
        {
            if (line.find("</hkparam>") != NOT_FOUND)
            {
                auto& alter_anim_repo = state.GetAlterAnimRepository();
                auto& repo            = state.GetExAnimationRepository();
                auto proj             = repo.GetProjectByBehavior(TargetPath);
                std::string new_lines;

                if (proj)
                {
                    auto pack_list = proj->GetExAnimationPackList();

                    for (auto& pack : pack_list)
                    {
                        nemesis::Line new_line("\t\t\t\t<hkcstring>" + pack->GetVariableName()
                                               + "</hkcstring>");
                        state.RaiseAddLineEvent(new_line, obj);
                        new_lines.append(new_line + "\n");
                    }
                }

                if (alter_anim_repo.IsSupportedBehavior(TargetPath))
                {
                    for (auto& group : alter_anim_repo.GetAlterAnimGroupList())
                    {
                        nemesis::Line new_line("\t\t\t\t<hkcstring>" + group->GetVariableName()
                                               + "</hkcstring>");
                        state.RaiseAddLineEvent(new_line, obj);
                        new_lines.append(new_line + "\n");
                    }
                }

                if (nemesis::iequals(PATH_TO_STRING(TargetPath.filename()), LITERAL_PATH("build_info.hkx")))
                {
                    auto checksum = std::to_string(state.GetManager().GetFullCheckSum());

                    for (auto& group : alter_anim_repo.GetAlterAnimGroupList())
                    {
                        nemesis::Line new_line("\t\t\t\t<hkcstring>FNISaa" + group->GetName()
                                               + "_crc</hkcstring>");
                        state.RaiseAddLineEvent(new_line, obj);
                        new_lines.append(new_line + "\n");
                    }

                    for (auto& prefix : alter_anim_repo.GetPrefixList())
                    {
                        nemesis::Line new_line("\t\t\t\t<hkcstring>Nemesis_AA_Mod_" + prefix.GetName() + "_"
                                               + checksum + "</hkcstring>");
                        state.RaiseAddLineEvent(new_line, obj);
                        new_lines.append(new_line + "\n");
                    }

                    auto& aa_group_list = alter_anim_repo.GetAlterAnimGroupList();

                    for (auto& group : aa_group_list)
                    {
                        auto& aa_list = group->GetAlterAnimationList();

                        if (aa_list.empty()) continue;

                        for (auto& aa_set : aa_list.front()->GetAnimationSetList())
                        {
                            nemesis::Line new_line(
                                "\t\t\t\t<hkcstring>Nemesis_AA_Group_" + std::to_string(group->GetId())
                                + "_Mod_"
                                + std::to_string(
                                    alter_anim_repo.GetPrefixByName(aa_set->GetPrefix())->GetId())
                                + "_" + checksum + "</hkcstring>");
                            state.RaiseAddLineEvent(new_line, obj);
                            new_lines.append(new_line + "\n");
                        }
                    }

                    for (auto& group : aa_group_list)
                    {
                        nemesis::Line new_line("\t\t\t\t<hkcstring>" + group->GetVariableName() + "_"
                                               + checksum + "</hkcstring>");
                        state.RaiseAddLineEvent(new_line, obj);
                        new_lines.append(new_line + "\n");
                    }
                }

                line
                    = nemesis::Line(new_lines + line.ToString(), line.GetLineNumber(), line.GetFilePathPtr());
                return;
            }
            else if (line.find(R"(<hkparam name="characterPropertyNames" numelements=)") != NOT_FOUND)
            {
                auto address = *handler_add;
                *handler_add = state.InsertAddLineHandler(*property_add);
                state.RemoveAddLineHandler(address);
                return;
            }

            std::string str_value;

            if (!TryGetValueInHkcString(line, str_value)) return;

            state.AddVariableName(str_value);
        });

    auto attribute_add = std::make_shared<std::function<void(nemesis::Line&)>>(
        [handler_add, &state, variable_add](nemesis::Line& line)
        {
            if (line.find(R"(<hkparam name="variableNames" numelements=)") != NOT_FOUND)
            {
                auto address = *handler_add;
                *handler_add = state.InsertAddLineHandler(*variable_add);
                state.RemoveAddLineHandler(address);
                return;
            }

            std::string str_value;

            if (!TryGetValueInHkcString(line, str_value)) return;

            state.AddAttributeName(str_value);
        });

    auto event_add = std::make_shared<std::function<void(nemesis::Line&)>>(
        [handler_add, &state, attribute_add](nemesis::Line& line)
        {
            if (line.find(R"(<hkparam name="attributeNames" numelements=)") != NOT_FOUND)
            {
                auto address = *handler_add;
                *handler_add = state.InsertAddLineHandler(*attribute_add);
                state.RemoveAddLineHandler(address);
                return;
            }

            std::string str_value;

            if (!TryGetValueInHkcString(line, str_value)) return;

            state.AddEventName(str_value);
        });

    (*handler_add) = state.InsertAddLineHandler(
        [handler_add, &state, event_add](nemesis::Line& line)
        {
            if (line.find(R"(<hkparam name="eventNames" numelements=)") == NOT_FOUND) return;

            auto address = *handler_add;
            *handler_add = state.InsertAddLineHandler(*event_add);
            state.RemoveAddLineHandler(address);
        });

    DeqNstr behavior_lines;

    {
        std::scoped_lock<std::mutex> lock(NodeMutex);
        DataNodes->CompileTo(lines, state);

        state.ClearDeferredIdErrors();
        state.SetDeferMissingIdErrors(true);
        nemesis::OnScopeEnds restore_defer([&state]() { state.SetDeferMissingIdErrors(false); });

        for (auto& node : NewNodes)
        {
            node.second->CompileTo(lines, state);
        }

        RegularNodes->CompileTo(behavior_lines, state);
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

    for (auto& line : behavior_lines)
    {
        lines.emplace_back(std::move(line));
    }

    std::string string_data_node_id;

    if (!state.GetDeferredIdErrors().empty())
    {
        for (const auto& [nid, nptr] : NodeMap)
        {
            if (nptr->GetClassName() != "hkbBehaviorGraphStringData") continue;

            string_data_node_id = nid;
            break;
        }
    }

    ValidateAndPruneDeferredIdErrors(lines,
                                     RootNode->GetNodeId(),
                                     state,
                                     string_data_node_id,
                                     PendingModNodePatches,
                                     PendingModBehaviorPatches);

    lines.emplace_back("	</hksection>", lines.size() + 1);
    lines.emplace_back("", lines.size() + 1);
    lines.emplace_back("</hkpackfile>", lines.size() + 1);
}

void nemesis::HkxBehavior::SerializeTo(DeqNstr& lines) const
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
        DataNodes->SerializeTo(lines);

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

UPtr<nemesis::NObject> nemesis::HkxBehavior::CloneNObject() const
{
    return Clone();
}

UPtr<nemesis::HkxBehavior> nemesis::HkxBehavior::Clone() const
{
    throw nemesis::NObjectException("nemesis::HkxBehavior cannot be cloned");
}

size_t nemesis::HkxBehavior::GetSize() const
{
    if (IsParsed) return DataNodes->Size() + NewNodes.size() + RegularNodes->Size();

    std::error_code ec;
    auto sz = std::filesystem::file_size(FilePath, ec);
    return ec ? 0 : static_cast<size_t>(sz);
}

void nemesis::HkxBehavior::PopulateFromDisk() const
{
    PopulateContentsFromFile(*const_cast<nemesis::HkxBehavior*>(this));
}

UPtr<nemesis::HkxBehavior> nemesis::HkxBehavior::CreateLazy(const std::filesystem::path& filepath)
{
    Logger::Log(LITERAL_PATH("HkxBehavior: ") + PATH_TO_STRING(filepath));

    UPtr<nemesis::HkxBehavior> hkxfile_uptr(new nemesis::HkxBehavior());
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

UPtr<nemesis::HkxBehavior> nemesis::HkxBehavior::ParseFromFile(const std::filesystem::path& filepath)
{
    Logger::Log(LITERAL_PATH("HkxBehavior: ") + PATH_TO_STRING(filepath));

    UPtr<nemesis::HkxBehavior> hkxfile_uptr(new nemesis::HkxBehavior());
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

UPtr<nemesis::HkxBehavior> nemesis::HkxBehavior::ParseFromFile(const std::filesystem::path& filepath,
                                                               nemesis::ThreadPool& thread_pool)
{
    Logger::Log(LITERAL_PATH("HkxBehavior: ") + PATH_TO_STRING(filepath));

    UPtr<nemesis::HkxBehavior> hkxfile_uptr(new nemesis::HkxBehavior());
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
