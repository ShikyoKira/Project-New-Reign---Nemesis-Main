#include <array>
#include <sstream>

#include "Core/Hkx/HkxFile.h"
#include "Core/Hkx/HkxNode.h"

#include "Utilities/Algorithm.h"
#include "Utilities/ConditionSyntax.h"
#include "Utilities/File.h"
#include "Utilities/OnScopeEnds.h"
#include "Utilities/Sha256.h"
#include "Utilities/StringExtension.h"
#include "Utilities/ThreadPool.h"

#include "Core/CompileState.h"
#include "Core/ModClass.h"
#include "Core/ModLine.h"

#include "AlternateAnimation/AlterAnim.h"

namespace ns = nemesis::syntax;

const std::regex nemesis::HkxNode::NodeIdRgx(
    "^\\s*\\<hkobject name\\=\"(.+?)\" class\\=\"(.+?)\" signature\\=\"(.+?)\"\\>.*$");

bool nemesis::HkxNode::TryParseNodeHeader(std::string_view line,
                                          std::string_view& node_id,
                                          std::string_view& class_name) noexcept
{
    size_t i = 0;

    while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r' || line[i] == '\n'))
    {
        ++i;
    }

    constexpr std::string_view kPrefix = "<hkobject name=\"";
    constexpr std::string_view kClass  = "\" class=\"";
    constexpr std::string_view kSig    = "\" signature=\"";
    constexpr std::string_view kEnd    = "\">";

    if (line.compare(i, kPrefix.size(), kPrefix) != 0) return false;

    size_t id_start = i + kPrefix.size();
    size_t id_end   = line.find(kClass, id_start);

    if (id_end == NOT_FOUND || id_end == id_start) return false;

    size_t cls_start = id_end + kClass.size();
    size_t cls_end   = line.find(kSig, cls_start);

    if (cls_end == NOT_FOUND || cls_end == cls_start) return false;

    size_t sig_start = cls_end + kSig.size();
    size_t sig_end   = line.find(kEnd, sig_start);

    if (sig_end == NOT_FOUND || sig_end == sig_start) return false;

    node_id    = line.substr(id_start, id_end - id_start);
    class_name = line.substr(cls_start, cls_end - cls_start);
    return true;
}

bool nemesis::HkxNode::IsNodeHeader(std::string_view line) noexcept
{
    std::string_view node_id;
    std::string_view class_name;
    return TryParseNodeHeader(line, node_id, class_name);
}

bool nemesis::HkxNode::ClassHasVecf(const std::string& class_name)
{
    static USet<std::string> coordinate_class_list = {"hkbPoseMatchingGenerator",
                                                      "hkbCharacterData",
                                                      "hkbFootIkDriverInfo",
                                                      "hkbHandIkDriverInfo",
                                                      "hkbMirroredSkeletonInfo",
                                                      "BSComputeAddBoneAnimModifier",
                                                      "BSDecomposeVectorModifier",
                                                      "BSDirectAtModifier",
                                                      "BSDistTriggerModifier",
                                                      "BSLookAtModifier",
                                                      "BSPassByTargetTriggerModifier",
                                                      "BSTweenerModifier",
                                                      "hkbCombineTransformsModifier",
                                                      "hkbComputeDirectionModifier",
                                                      "hkbComputeRotationFromAxisAngleModifier",
                                                      "hkbComputeRotationToTargetModifier",
                                                      "hkbDampingModifier",
                                                      "hkbEvaluateHandleModifier",
                                                      "hkbFootIkControlsModifier",
                                                      "hkbFootIkModifier",
                                                      "hkbGetUpModifier",
                                                      "hkbGetWorldFromModelModifier",
                                                      "hkbHandIkControlsModifier",
                                                      "hkbKeyframeBonesModifier",
                                                      "hkbLookAtModifier",
                                                      "hkbMoveCharacterModifier",
                                                      "hkbProxyModifier",
                                                      "hkbRotateCharacterModifier",
                                                      "hkbSenseHandleModifier",
                                                      "hkbTransformVectorModifier",
                                                      "hkbTwistModifier"};
    return coordinate_class_list.find(class_name) != coordinate_class_list.end();
}

bool nemesis::HkxNode::IsNodeEnd(nemesis::LineStream& stream, bool& start)
{
    if (stream.IsEoF()) return true;

    int pos         = stream.GetPosition();
    auto& token     = stream.GetToken();
    auto& token_val = token.Value;

    if (token_val.find("</hksection>") != NOT_FOUND) return true;

    if (token.Type != nemesis::LineStream::TokenType::NONE)
    {
        auto ctoken = token;

        do
        {
            if (ctoken.Type == nemesis::LineStream::TokenType::CLOSE
                || ctoken.Type == nemesis::LineStream::TokenType::MOD_CLOSE
                || ctoken.Type == nemesis::LineStream::TokenType::END_IF)
            {
                stream -= (stream.GetPosition() - pos);
                return false;
            }

            ++stream;

            if (stream.IsEoF())
            {
                stream -= (stream.GetPosition() - pos);
                return false;
            }

            ctoken = stream.GetToken();
        } while (ctoken.Type != nemesis::LineStream::TokenType::NONE);
    }

    size_t fpos = 0;
    constexpr std::array<std::string_view, 3> hkxheader_checkers
        = {R"(<hkobject name=")", R"(" class=")", R"(" signature=")"};

    for (auto& checker : hkxheader_checkers)
    {
        fpos = token_val.find(checker, fpos);

        if (fpos != NOT_FOUND) continue;

        stream -= (stream.GetPosition() - pos);

        return false;
    }

    stream -= (stream.GetPosition() - pos);

    if (start)
    {
        start = false;
        return false;
    }

    return true;
}

bool nemesis::HkxNode::TryInjectEventNames(DeqNstr& lines,
                                           size_t start_pos,
                                           nemesis::CompileState& state) const
{
    static USet<std::string> classes_with_events = {
        "hkbEventDrivenModifier",
        "hkbSequence",
        "hkbStateMachine"
        "hkbStateMachineTimeInterval",
        "hkbStateMachineTransitionInfoArray",
    };

    static USet<std::string> event_classes = {"BSCyclicBlendTransitionGenerator",
                                              "BSDistTriggerModifier",
                                              "BSEventEveryNEventsModifier",
                                              "BSEventOnDeactivateModifier",
                                              "BSEventOnFalseToTrueModifier",
                                              "BSLookAtModifier",
                                              "BSPassByTargetTriggerModifier",
                                              "BSRagdollContactListenerModifier",
                                              "BSTimerModifier",
                                              "hkbAttachmentModifier",
                                              "hkbClipTriggerArray",
                                              "hkbDetectCloseToGroundModifier",
                                              "hkbEventRangeDataArray",
                                              "hkbEventSequencedData",
                                              "hkbFootIkControlsModifier",
                                              "hkbFootIkModifier",
                                              "hkbStateMachine",
                                              "hkbSenseHandleModifier",
                                              "hkbStateMachineEventPropertyArray",
                                              "hkbStateMachineStateInfo",
                                              "hkbTimerModifier"};

    const std::regex* rgx = nullptr;

    if (classes_with_events.find(ClassName) != classes_with_events.end())
    {
        static const std::regex event_param_rgx("^.*<hkparam name=\"\\w+[eE]ventId\">([^<]+)</hkparam>.*$");
        rgx = &event_param_rgx;
    }
    else if (event_classes.find(ClassName) != event_classes.end())
    {
        static const std::regex event_param_rgx("^.*<hkparam name=\"id\">([^<]+)</hkparam>.*$");
        rgx = &event_param_rgx;
    }
    else
    {
        return false;
    }

    for (size_t i = start_pos; i < lines.size(); ++i)
    {
        auto& line = lines[i];
        std::smatch match;
        size_t pos = line.find("<hkparam name=\"");

        if (pos == NOT_FOUND || line.find("</hkparam>", pos + 1) == NOT_FOUND) continue;

        if (!std::regex_match(line.ToString(), match, *rgx)) continue;

        std::string id = match.str(1);

        if (id == "-1" || id.starts_with("$@EventID")) continue;

        std::string name;

        if (!state.TryGetEventName(id, name))
        {
            throw nemesis::NObjectException("Invalid Value: Event name not found (Id: " + id
                                            + ", Line: " + std::to_string(line.GetLineNumber()) + ", File: "
                                            + nemesis::to_utf8_string(line.GetFilePath()) + ") ");
        }

        line += "\t\t\t<!-- " + name + " -->";
    }

    return true;
}

bool nemesis::HkxNode::TryInjectVariableNames(DeqNstr& lines,
                                              size_t start_pos,
                                              nemesis::CompileState& state) const
{
    if (ClassName != "hkbVariableBindingSet") return false;

    static const std::regex var_param_rgx("^.*<hkparam name=\"variableIndex\">([^<]+)</hkparam>.*$");
    static const std::regex binding_type_rgx("^.*<hkparam name=\"bindingType\">([^<]+)</hkparam>.*$");

    for (size_t i = start_pos; i < lines.size(); ++i)
    {
        auto& line = lines[i];
        std::smatch match;
        size_t pos = line.find("<hkparam name=\"");

        if (pos == NOT_FOUND || line.find("</hkparam>", pos + 1) == NOT_FOUND) continue;

        if (!std::regex_match(line.ToString(), match, var_param_rgx)) continue;

        std::string id = match.str(1);

        if (id == "-1") continue;

        bool is_property_binding = false;

        for (size_t j = i + 1; j < lines.size(); ++j)
        {
            auto& next_line = lines[j];

            if (next_line.find("</hkobject>") != NOT_FOUND) break;

            if (next_line.find("<hkparam name=\"bindingType\">") == NOT_FOUND) continue;

            std::smatch type_match;

            if (std::regex_match(next_line.ToString(), type_match, binding_type_rgx))
            {
                is_property_binding = (type_match.str(1) == "BINDING_TYPE_CHARACTER_PROPERTY");
            }

            break;
        }

        std::string name;

        if (is_property_binding)
        {
            if (id.starts_with("$@PropertyID")) break;

            if (!state.TryGetPropertyName(id, name))
            {
                throw nemesis::NObjectException("Invalid Value: Property name not found (Id: " + id
                                                + ", Line: " + std::to_string(line.GetLineNumber())
                                                + ", File: " + nemesis::to_utf8_string(line.GetFilePath())
                                                + ") ");
            }
        }
        else
        {
            if (id.starts_with("$@VariableID")) break;

            if (!state.TryGetVariableName(id, name))
            {
                throw nemesis::NObjectException("Invalid Value: Variable name not found (Id: " + id
                                                + ", Line: " + std::to_string(line.GetLineNumber())
                                                + ", File: " + nemesis::to_utf8_string(line.GetFilePath())
                                                + ") ");
            }
        }

        line += "\t\t\t<!-- " + name + " -->";
    }

    return true;
}

void nemesis::HkxNode::CompileTo(DeqNstr& lines, nemesis::CompileState& state) const
{
    std::string prev_node_id = state.GetCurrentNodeId();
    state.SetCurrentNodeId(NodeId);
    nemesis::OnScopeEnds restore_node_id([&state, &prev_node_id]() { state.SetCurrentNodeId(prev_node_id); });

    size_t size = lines.size();
    Data->CompileTo(lines, state);

    if (size >= lines.size()) return;

    TryInjectEventNames(lines, size, state);
    TryInjectVariableNames(lines, size, state);

    if (ClassName != "hkbClipGenerator" || !HkxDocument) return;

    auto& target          = HkxDocument->GetTargetPath();
    auto& alter_anim_repo = state.GetAlterAnimRepository();
    const bool supports_aa
        = !alter_anim_repo.GetPrefixList().empty() && alter_anim_repo.IsSupportedBehavior(target);
    auto proj = state.GetExAnimationRepository().GetProjectByBehavior(target);

    if (!supports_aa && !proj) return;

    constexpr std::string_view anim_open_tag  = "<hkparam name=\"animationName\">";
    constexpr std::string_view anim_close_tag = "</hkparam>";
    size_t anim_pos;
    VecStr temp_lines;
    UPtr<nemesis::LinkedExAnimList> linked_ex_anim;
    const nemesis::AlterAnim* alternate = nullptr;

    for (size_t i = size; i < lines.size(); i++)
    {
        const std::string& line_str = lines[i].ToString();
        temp_lines.emplace_back(line_str);

        size_t open_pos = line_str.find(anim_open_tag);

        if (open_pos == NOT_FOUND) continue;

        size_t val_start = open_pos + anim_open_tag.size();
        size_t close_pos = line_str.find(anim_close_tag, val_start);

        if (close_pos == NOT_FOUND || close_pos == val_start) continue;

        std::string anim_path = line_str.substr(val_start, close_pos - val_start);

        if (proj)
        {
            linked_ex_anim = proj->GetLinkedExAnim(anim_path);
        }

        if (supports_aa)
        {
            auto aa_group = alter_anim_repo.GetAlterAnimGroupByAnimation(anim_path);

            if (aa_group)
            {
                alternate = aa_group->GetAlternateSet(anim_path);
            }
        }

        if (!linked_ex_anim && !alternate) return;

        anim_pos = i - size;

        for (i++; i < lines.size(); i++)
        {
            temp_lines.emplace_back(lines[i].ToString());
        }
    }

    const std::function<void(VecStr&, const std::string&, const std::filesystem::path&)> add_clip_func
        = [&temp_lines,
           anim_pos](VecStr& lines, const std::string& clip_node_id, const std::filesystem::path& anim_path)
    {
        lines.emplace_back("\t\t<hkobject name=\"" + clip_node_id
                           + "\" class=\"hkbClipGenerator\" signature=\"0x333b85b9\">");

        for (size_t i = 1; i < temp_lines.size(); i++)
        {
            if (anim_pos == i)
            {
                lines.emplace_back("\t\t\t<hkparam name=\"animationName\">"
                                   + XmlStringEncode(nemesis::to_utf8_string(anim_path)) + "</hkparam>");
                continue;
            }

            lines.emplace_back(temp_lines[i]);
        }
    };

    std::string node_id = NodeId;
    VecStr alter_anim_lines;
    VecStr ex_anim_lines;

    if (alternate)
    {
        alter_anim_lines = alternate->CompileAsXml(node_id, state, add_clip_func);
    }

    if (linked_ex_anim)
    {
        ex_anim_lines = linked_ex_anim->CompileAsXml(node_id, state, add_clip_func);
    }

    lines[size]
        = "\t\t<hkobject name=\"" + node_id + "\" class=\"hkbClipGenerator\" signature=\"0x333b85b9\">";
    lines.insert(lines.end(), ex_anim_lines.begin(), ex_anim_lines.end());
    lines.insert(lines.end(), alter_anim_lines.begin(), alter_anim_lines.end());
}

void nemesis::HkxNode::SerializeTo(DeqNstr& lines) const
{
    Data->SerializeTo(lines);
}

UPtr<nemesis::NObject> nemesis::HkxNode::CloneNObject() const
{
    return Clone();
}

UPtr<nemesis::HkxNode> nemesis::HkxNode::Clone() const
{
    auto hkxnode       = std::make_unique<nemesis::HkxNode>();
    hkxnode->NodeId    = NodeId;
    hkxnode->ClassName = ClassName;
    hkxnode->Data      = !Data ? nullptr : Data->Clone();
    return hkxnode;
}

const std::string& nemesis::HkxNode::GetNodeId() const noexcept
{
    return NodeId;
}

const std::string& nemesis::HkxNode::GetClassName() const noexcept
{
    return ClassName;
}

const std::filesystem::path& nemesis::HkxNode::GetFilePath() const noexcept
{
    return FilePath;
}

const nemesis::HkxFile* nemesis::HkxNode::GetHkxDocument() const noexcept
{
    return HkxDocument;
}

void nemesis::HkxNode::SetHkxDocument(const nemesis::HkxFile* hkx_document) noexcept
{
    HkxDocument = hkx_document;
}

void nemesis::HkxNode::MatchAndUpdate(const nemesis::HkxNode& hkxnode)
{
    std::scoped_lock<std::mutex> lock(UpdaterMutex);
    Data->MatchAndUpdate(*hkxnode.Data);
    HashCache.clear();
}

void nemesis::HkxNode::MatchAndUpdate(const std::string& mod_code, const nemesis::HkxNode& hkxnode)
{
    std::scoped_lock<std::mutex> lock(UpdaterMutex);
    Data->MatchAndUpdate(mod_code, *hkxnode.Data);
    HashCache.clear();
}

std::string nemesis::HkxNode::GetHash() const
{
    if (!HashCache.empty()) return HashCache;

    auto lines = Serialize();
    std::ostringstream oss;
    oss << "HkxNode:" << NodeId << "\n";

    for (auto& line : lines)
    {
        oss << line.ToString() << "\n";
    }

    return HashCache = nemesis::SHA256::hex(oss.str());
}

bool nemesis::HkxNode::IsDataClass(nemesis::LineStream& stream)
{
    static const USetStr DataClasses = {
        "hkbBehaviorGraphStringData", "hkbVariableValueSet", "hkbBehaviorGraphData", "hkRootLevelContainer"};

    auto* start = &*stream;

    while (!stream.IsEoF())
    {
        std::string_view node_id;
        std::string_view class_name;

        if (TryParseNodeHeader((*stream).ToString(), node_id, class_name))
        {
            while (start != &*stream)
            {
                --stream;
            }

            return DataClasses.find(std::string(class_name)) != DataClasses.end();
        }

        ++stream;
    }

    return false;
}

UPtr<nemesis::NObject> nemesis::HkxNode::ParseHkxNode(nemesis::LineStream& stream,
                                                      nemesis::SemanticManager& manager)
{
    nemesis::HkxNode* node;
    return ParseHkxNode(stream, manager, node);
}

UPtr<nemesis::NObject> nemesis::HkxNode::ParseHkxNode(nemesis::LineStream& stream,
                                                      nemesis::SemanticManager& manager,
                                                      nemesis::HkxNode*& node)
{
    auto& token        = stream.GetToken();
    auto& token_value  = token.Value;
    auto hkx_node      = std::make_unique<nemesis::HkxNode>();
    hkx_node->FilePath = token_value.GetFilePath();
    node               = hkx_node.get();
    bool start         = true;

    auto collection = std::make_unique<nemesis::CollectionObject>();
    auto col_ptr    = collection.get();

    switch (token.Type)
    {
        case nemesis::LineStream::TokenType::IF:
        {
            ++stream;
            std::string_view node_id;
            std::string_view class_name;

            if (!TryParseNodeHeader((*stream).ToString(), node_id, class_name))
            {
                throw nemesis::NObjectException("Behavior Format Error: Node Id not found (Line: "
                                                + std::to_string(token_value.GetLineNumber()) + ", File: "
                                                + nemesis::to_utf8_string(token_value.GetFilePath()) + ")");
            }

            hkx_node->NodeId    = std::string(node_id);
            hkx_node->ClassName = std::string(class_name);

            for (; !IsNodeEnd(stream, start); ++stream)
            {
                auto& ntoken = stream.GetToken();

                if (ntoken.Value.find(" SERIALIZE_IGNORED ") != NOT_FOUND) continue;

                if (ntoken.Type == nemesis::LineStream::TokenType::MOD_OPEN)
                {
                    auto objects = nemesis::NObject::ParseHkxModObjects(stream, manager);

                    for (auto& object : objects)
                    {
                        col_ptr->AddObject(std::move(object));
                    }
                }
                else if (ntoken.Type == nemesis::LineStream::TokenType::END_IF)
                {
                    ++stream;

                    if (IsNodeEnd(stream, start))
                    {
                        hkx_node->Data = std::move(collection);
                        auto if_obj    = std::make_unique<nemesis::IfObject>(token_value,
                                                                          token_value.GetLineNumber(),
                                                                          token_value.GetFilePath(),
                                                                          manager,
                                                                          std::move(hkx_node));
                        return if_obj;
                    }

                    hkx_node->Data = std::make_unique<CollectionObject>();
                    col_ptr        = hkx_node->Data.get();
                    col_ptr->AddObject(std::make_unique<nemesis::IfObject>(token_value,
                                                                           token_value.GetLineNumber(),
                                                                           token_value.GetFilePath(),
                                                                           manager,
                                                                           std::move(collection)));

                    for (; !IsNodeEnd(stream, start); ++stream)
                    {
                        auto& ntoken = stream.GetToken();

                        if (ntoken.Value.find(" SERIALIZE_IGNORED ") != NOT_FOUND) continue;

                        Vec<UPtr<nemesis::NObject>> objects
                            = ntoken.Type != nemesis::LineStream::TokenType::MOD_OPEN
                                  ? nemesis::NObject::ParseHkxObjects(stream, manager)
                                  : nemesis::NObject::ParseHkxModObjects(stream, manager);

                        for (auto& object : objects)
                        {
                            col_ptr->AddObject(std::move(object));
                        }
                    }

                    return hkx_node;
                }
                else
                {
                    Vec<UPtr<nemesis::NObject>> objects
                        = ntoken.Type != nemesis::LineStream::TokenType::MOD_OPEN
                              ? nemesis::NObject::ParseHkxObjects(stream, manager)
                              : nemesis::NObject::ParseHkxModObjects(stream, manager);

                    for (auto& object : objects)
                    {
                        col_ptr->AddObject(std::move(object));
                    }
                }
            }

            throw nemesis::NObjectException(
                "Syntax Error: Unclosed If Statement (Line: " + std::to_string(token_value.GetLineNumber())
                + ", File: " + nemesis::to_utf8_string(token_value.GetFilePath()) + ")");
        }
        case nemesis::LineStream::TokenType::NONE:
        {
            Deserialize(*hkx_node, stream, manager);
            return hkx_node;
        }
        default:
        {
            throw nemesis::NObjectException(
                "Syntax Error: Unsupported syntax (Line: " + std::to_string(token_value.GetLineNumber())
                + ", File: " + nemesis::to_utf8_string(token_value.GetFilePath()) + ")");
        }
    }
}

void nemesis::HkxNode::Deserialize(nemesis::HkxNode& hkx_node,
                                   nemesis::LineStream& stream,
                                   nemesis::SemanticManager& manager)
{
    auto token        = stream.GetToken();
    auto& token_value = token.Value;

    std::string_view node_id;
    std::string_view class_name;

    if (!TryParseNodeHeader(token_value.ToString(), node_id, class_name))
    {
        throw nemesis::NObjectException(
            "Behavior Format Error: Node Id not found (Line: " + std::to_string(token_value.GetLineNumber())
            + ", File: " + nemesis::to_utf8_string(token_value.GetFilePath()) + ")");
    }

    auto collection = std::make_unique<nemesis::CollectionObject>();
    auto col_ptr    = collection.get();

    hkx_node.NodeId    = std::string(node_id);
    hkx_node.ClassName = std::string(class_name);
    hkx_node.Data      = std::move(collection);
    bool start         = true;

    auto add_line = [col_ptr, &stream, &manager](const nemesis::LineStream::Token& token)
    {
        Vec<UPtr<nemesis::NObject>> objects = token.Type != nemesis::LineStream::TokenType::MOD_OPEN
                                                  ? nemesis::NObject::ParseHkxObjects(stream, manager)
                                                  : nemesis::NObject::ParseHkxModObjects(stream, manager);

        for (auto& object : objects)
        {
            col_ptr->AddObject(std::move(object));
        }
    };

    if (hkx_node.ClassName == "hkbVariableValueSet")
    {
        for (; !IsNodeEnd(stream, start); ++stream)
        {
            auto& ntoken = stream.GetToken();

            if (ntoken.Value.find(" SERIALIZE_IGNORED ") != NOT_FOUND) continue;

            static std::regex vec4_rgx("^([\\t]+)\\((-?\\d+\\.\\d+) (-?\\d+\\.\\d+) "
                                       "(-?\\d+\\.\\d+) (-?\\d+\\.\\d+)\\).*$");
            std::smatch vec4_match;

            if (!std::regex_match(ntoken.Value.ToString(), vec4_match, vec4_rgx))
            {
                add_line(ntoken);
                continue;
            }

            std::string spaces = vec4_match[1];

            for (size_t i = 2; i < 6; i++)
            {
                std::string val = vec4_match.str(i);
                col_ptr->AddObject(std::make_unique<nemesis::NLine>(
                    spaces + val, ntoken.Value.GetLineNumber(), ntoken.Value.GetFilePath(), manager));
            }
        }

        return;
    }
    else if (!ClassHasVecf(hkx_node.ClassName))
    {
        for (; !IsNodeEnd(stream, start); ++stream)
        {
            auto& ntoken = stream.GetToken();

            if (ntoken.Value.find(" SERIALIZE_IGNORED ") != NOT_FOUND) continue;

            add_line(ntoken);
        }

        return;
    }

    for (; !IsNodeEnd(stream, start); ++stream)
    {
        auto& ntoken = stream.GetToken();

        if (ntoken.Value.find(" SERIALIZE_IGNORED ") != NOT_FOUND) continue;

        static std::regex vec_rgx("^([\\t]+)<hkparam "
                                  "name\\=\"([^\"]+)\">(\\((?:-?\\d+\\.\\d+)(?:"
                                  "(?:\\s+|\\)\\()-?\\d+\\.\\d+)*\\))(<\\/hkparam>.*)$");
        std::smatch vec_match;

        if (!std::regex_match(ntoken.Value.ToString(), vec_match, vec_rgx))
        {
            add_line(ntoken);
            continue;
        }

        std::string spaces     = vec_match[1];
        std::string param_name = vec_match[2];

        col_ptr->AddObject(std::make_unique<nemesis::NLine>(spaces + "<hkparam name=\"" + param_name + "\">",
                                                            ntoken.Value.GetLineNumber(),
                                                            ntoken.Value.GetFilePath(),
                                                            manager));

        std::string vec_str = vec_match[3];

        for (auto& ch : vec_str)
        {
            switch (ch)
            {
                case '(':
                case ')':
                    ch = ' ';
                    break;
            }
        }

        std::istringstream oss(vec_str);
        std::string val;

        while (oss >> val)
        {
            col_ptr->AddObject(std::make_unique<nemesis::NLine>(
                spaces + "\t" + val, ntoken.Value.GetLineNumber(), ntoken.Value.GetFilePath(), manager));
        }

        col_ptr->AddObject(std::make_unique<nemesis::NLine>(
            spaces + vec_match.str(4), ntoken.Value.GetLineNumber(), ntoken.Value.GetFilePath(), manager));
    }
}

UPtr<nemesis::HkxNode> nemesis::HkxNode::DeserializeFromFile(const std::filesystem::path& filepath)
{
    nemesis::SemanticManager manager;
    return DeserializeFromFile(filepath, manager);
}

UPtr<nemesis::HkxNode> nemesis::HkxNode::DeserializeFromFile(const std::filesystem::path& filepath,
                                                             const nemesis::TemplateClass* template_class)
{
    nemesis::SemanticManager manager;
    manager.SetCurrentTemplateClass(template_class);
    return DeserializeFromFile(filepath, manager);
}

UPtr<nemesis::HkxNode> nemesis::HkxNode::DeserializeFromFile(const std::filesystem::path& filepath,
                                                             nemesis::SemanticManager& manager)
{
    auto hkx_node      = std::make_unique<nemesis::HkxNode>();
    hkx_node->FilePath = filepath;

    VecNstr lines;
    GetFileLines(filepath, lines);
    nemesis::LineStream stream(lines.begin(), lines.end());
    Deserialize(*hkx_node, stream, manager);
    return hkx_node;
}

UPtr<nemesis::HkxNode> nemesis::HkxNode::DeserializeFromFile(const std::filesystem::path& filepath,
                                                             nemesis::ThreadPool& threadpool)
{
    auto hkx_node      = std::make_unique<nemesis::HkxNode>();
    hkx_node->FilePath = filepath;
    auto node_ptr      = hkx_node.get();

    threadpool.enqueue(
        [filepath, node_ptr]()
        {
            VecNstr lines;
            GetFileLines(filepath, lines);
            nemesis::LineStream stream(lines.begin(), lines.end());
            SemanticManager manager;
            Deserialize(*node_ptr, stream, manager);
        });
    return hkx_node;
}

UPtr<nemesis::HkxNode> nemesis::HkxNode::DeserializeFromFile(const std::filesystem::path& filepath,
                                                             const nemesis::TemplateClass* template_class,
                                                             nemesis::ThreadPool& threadpool)
{
    auto hkx_node      = std::make_unique<nemesis::HkxNode>();
    hkx_node->FilePath = filepath;
    auto node_ptr      = hkx_node.get();

    threadpool.enqueue(
        [filepath, template_class, node_ptr]()
        {
            VecNstr lines;
            GetFileLines(filepath, lines);
            nemesis::LineStream stream(lines.begin(), lines.end());
            SemanticManager manager;
            manager.SetCurrentTemplateClass(template_class);
            Deserialize(*node_ptr, stream, manager);
        });
    return hkx_node;
}

Vec<UPtr<nemesis::HkxNode>> nemesis::HkxNode::DeserializeListFromFile(const std::filesystem::path& filepath,
                                                                          const USetStr* skip_nodes)
{
    Vec<UPtr<nemesis::HkxNode>> nodes;
    VecNstr lines;
    GetFileLines(filepath, lines);

    if (lines.empty()) return nodes;

    nemesis::LineStream stream(lines.begin(), lines.end());

    while (!stream.IsEoF())
    {
        std::string_view node_id;
        std::string_view class_name;

        if (!TryParseNodeHeader(stream.GetToken().Value.ToString(), node_id, class_name))
        {
            ++stream;
            continue;
        }

        if (skip_nodes && skip_nodes->find(nemesis::to_lower_copy(std::string(node_id))) != skip_nodes->end())
        {
            ++stream;

            while (!stream.IsEoF() && !IsNodeHeader(stream.GetToken().Value.ToString()))
            {
                ++stream;
            }

            continue;
        }

        nemesis::SemanticManager manager;
        auto hkx_node      = std::make_unique<nemesis::HkxNode>();
        hkx_node->FilePath = filepath;
        Deserialize(*hkx_node, stream, manager);
        nodes.emplace_back(std::move(hkx_node));
    }

    return nodes;
}
