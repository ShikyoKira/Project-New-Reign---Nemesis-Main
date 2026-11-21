#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

#include "Serialize/DeltaSerializer.h"
#include "Serialize/XmlSerializer.h"

#include "Havok/hkDataSection.h"
#include "Havok/hkPackfile.h"
#include "Havok/hkRootLevelContainer.h"
#include "Havok/hkbBehaviorGraphData.h"
#include "Havok/hkbBehaviorGraphStringData.h"

#include "Utilities/Algorithm.h"
#include "Utilities/HistogramDiff.h"

namespace
{
    std::string FormatFloat(double val)
    {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(6) << val;
        return oss.str();
    }

    std::string FormatVec4(const nemesis::hkVector4& v, bool skip_last = false)
    {
        if (skip_last)
        {
            return "(" + FormatFloat(v.GetX()) + " " + FormatFloat(v.GetY()) + " " + FormatFloat(v.GetZ())
                   + ")";
        }

        return "(" + FormatFloat(v.GetX()) + " " + FormatFloat(v.GetY()) + " " + FormatFloat(v.GetZ()) + " "
               + FormatFloat(v.GetW()) + ")";
    }

    std::string FormatQuat(const nemesis::hkQuaternion& q)
    {
        return "(" + FormatFloat(q.GetX()) + " " + FormatFloat(q.GetY()) + " " + FormatFloat(q.GetZ()) + " "
               + FormatFloat(q.GetR()) + ")";
    }

    std::string FormatMat3(const nemesis::hkMatrix3& m)
    {
        return FormatVec4(m.GetCol0(), true) + FormatVec4(m.GetCol1(), true) + FormatVec4(m.GetCol2(), true);
    }

    std::string FormatMat4(const nemesis::hkMatrix4& m)
    {
        return FormatVec4(m.GetCol0()) + FormatVec4(m.GetCol1()) + FormatVec4(m.GetCol2())
               + FormatVec4(m.GetCol3());
    }

    std::string FormatTransform(const nemesis::hkTransform& t)
    {
        return FormatMat3(t.GetRotation()) + FormatVec4(t.GetTranslation(), true);
    }
}

// ============================================================================
// DeltaSerializer::IRSerializer
// ============================================================================

nemesis::DeltaSerializer::IRSerializer::IRSerializer(nemesis::HavokVersion version)
    : Header(nemesis::PlatformType::WIN32, version)
{
    ContentsVersion       = version;
    PointerSize           = Header.GetPointerSize();
    Endian                = Header.GetEndian();
    PaddingOption         = Header.GetPaddingOption();
    ContentsVersionString = Header.GetContentsVersionString();
}

uint64_t nemesis::DeltaSerializer::IRSerializer::HashString(const std::string& s) noexcept
{
    uint64_t h = 14695981039346656037ULL;

    for (unsigned char c : s)
    {
        h ^= c;
        h *= 1099511628211ULL;
    }

    return h;
}

uint64_t nemesis::DeltaSerializer::IRSerializer::HashCombine(uint64_t seed, uint64_t v) noexcept
{
    seed ^= v + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
    return seed;
}

std::string nemesis::DeltaSerializer::IRSerializer::MakeFieldKey(const std::string& name)
{
    std::string key;

    for (const auto& seg : ScopePath)
    {
        if (!key.empty()) key.push_back('.');
        key += seg;
    }

    if (name.empty() && !ArrayIndexStack.empty())
    {
        size_t idx = ArrayIndexStack.back()++;
        key += "[" + std::to_string(idx) + "]";
    }
    else if (!name.empty())
    {
        if (!key.empty()) key.push_back('.');
        key += name;
    }

    return key;
}

void nemesis::DeltaSerializer::IRSerializer::AddFeature(const std::string& name, const std::string& value)
{
    if (!CurrentNode) return;

    CurrentNode->Features.emplace_back(MakeFieldKey(name), value);
}

void nemesis::DeltaSerializer::IRSerializer::EnqueueChild(const nemesis::HavokObject* hkx_ptr)
{
    if (!hkx_ptr) return;

    if (CurrentNode)
    {
        CurrentNode->Children.push_back(hkx_ptr);
    }

    if (VisitedObjects.insert(hkx_ptr).second)
    {
        PendingNodes.emplace_back([hkx_ptr, this]() { VisitNode(hkx_ptr); });
    }
}

void nemesis::DeltaSerializer::IRSerializer::VisitNode(const nemesis::HavokObject* hkx_ptr)
{
    if (!hkx_ptr) return;

    if (auto* bhv_data = dynamic_cast<const nemesis::hkbBehaviorGraphData*>(hkx_ptr))
    {
        CurrentStringData = bhv_data->GetStringData();
    }

    auto* cls_ptr = hkx_ptr->GetClass(ContentsVersion);
    auto node     = std::make_unique<IRNode>();
    node->ObjectPtr = hkx_ptr;

    if (cls_ptr)
    {
        node->ClassName = cls_ptr->GetName();
        node->Signature = cls_ptr->GetSignature();
    }

    IRNode* node_ptr           = node.get();
    Graph.NodeMap[hkx_ptr]     = node_ptr;
    Graph.Nodes.push_back(std::move(node));

    IRNode* prev_node = CurrentNode;
    CurrentNode       = node_ptr;
    ScopePath.clear();
    ArrayIndexStack.clear();

    hkx_ptr->SerializeTo(*this);

    CurrentNode = prev_node;
}

uint64_t nemesis::DeltaSerializer::IRSerializer::ComputeStructuralHash(
    IRNode* node, USet<const nemesis::HavokObject*>& visiting)
{
    if (!node) return 0;

    if (node->StructuralHash != 0) return node->StructuralHash;

    if (!visiting.insert(node->ObjectPtr).second)
    {
        return HashCombine(HashString(node->ClassName), 0xCAFEBABE12345678ULL);
    }

    uint64_t h = node->LocalHash;

    for (const auto* child_ptr : node->Children)
    {
        auto it = Graph.NodeMap.find(child_ptr);

        if (it != Graph.NodeMap.end())
        {
            h = HashCombine(h, ComputeStructuralHash(it->second, visiting));
        }
    }

    visiting.erase(node->ObjectPtr);
    node->StructuralHash = (h == 0) ? 1 : h;
    return node->StructuralHash;
}

void nemesis::DeltaSerializer::IRSerializer::FinalizeGraph()
{
    // Build parent edges, identity keys, and local hashes
    for (auto& node_uptr : Graph.Nodes)
    {
        IRNode* node = node_uptr.get();

        for (const auto* child_ptr : node->Children)
        {
            auto it = Graph.NodeMap.find(child_ptr);

            if (it != Graph.NodeMap.end())
            {
                it->second->Parents.push_back(node->ObjectPtr);
            }
        }

        std::string name_val;
        std::string state_id_val;
        std::string anim_name_val;

        uint64_t local_h = HashString(node->ClassName);

        for (const auto& [k, v] : node->Features)
        {
            local_h = HashCombine(local_h, HashString(k));
            local_h = HashCombine(local_h, HashString(v));

            if (k == "name" && !v.empty() && v != "@null")
            {
                name_val = v;
            }
            else if (k == "stateId")
            {
                state_id_val = v;
            }
            else if (k == "animationName" && !v.empty() && v != "@null")
            {
                anim_name_val = v;
            }
        }

        node->LocalHash = (local_h == 0) ? 1 : local_h;

        if (node->ClassName == "hkbStateMachineStateInfo" && !state_id_val.empty())
        {
            node->IdentityKey = "stateId=" + state_id_val + "|name=" + name_val;
        }
        else if (node->ClassName == "hkbClipGenerator" && (!name_val.empty() || !anim_name_val.empty()))
        {
            node->IdentityKey = "name=" + name_val + "|anim=" + anim_name_val;
        }
        else if (!name_val.empty())
        {
            node->IdentityKey = "name=" + name_val;
        }
    }

    // Compute bottom-up Merkle structural hashes (cycle-safe)
    USet<const nemesis::HavokObject*> visiting;

    for (auto& node_uptr : Graph.Nodes)
    {
        ComputeStructuralHash(node_uptr.get(), visiting);
    }
}

nemesis::DeltaSerializer::IRGraph
nemesis::DeltaSerializer::IRSerializer::Extract(const nemesis::hkPackfile& packfile)
{
    Graph             = IRGraph{};
    CurrentNode       = nullptr;
    CurrentStringData = nullptr;
    ScopePath.clear();
    ArrayIndexStack.clear();
    VisitedObjects.clear();
    PendingNodes.clear();

    Serialize(packfile);
    FinalizeGraph();
    return std::move(Graph);
}

void nemesis::DeltaSerializer::IRSerializer::WriteFileHeader()
{
}

void nemesis::DeltaSerializer::IRSerializer::Serialize(const nemesis::hkPackfile& packfile)
{
    packfile.SerializeTo(*this);
}

void nemesis::DeltaSerializer::IRSerializer::Serialize(const nemesis::hkPackfileSection& section_data)
{
    const auto* data_section = dynamic_cast<const nemesis::hkDataSection*>(&section_data);

    if (!data_section) return;

    data_section->SerializeTo(*this);
}

void nemesis::DeltaSerializer::IRSerializer::Serialize(const nemesis::hkRootLevelContainer& root)
{
    Graph.Root = &root;
    VisitedObjects.insert(&root);
    VisitNode(&root);

    while (!PendingNodes.empty())
    {
        auto fn = std::move(PendingNodes.front());
        PendingNodes.pop_front();
        fn();
    }
}

void nemesis::DeltaSerializer::IRSerializer::Save(const std::filesystem::path&)
{
}

std::string nemesis::DeltaSerializer::IRSerializer::RawData() const
{
    return "";
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, bool val)
{
    AddFeature(name, val ? "true" : "false");
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, char val)
{
    AddFeature(name, std::to_string(static_cast<int>(val)));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, unsigned char val)
{
    AddFeature(name, std::to_string(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, short val)
{
    AddFeature(name, std::to_string(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, unsigned short val)
{
    AddFeature(name, std::to_string(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, int val)
{
    AddFeature(name, std::to_string(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, unsigned int val)
{
    AddFeature(name, std::to_string(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, long val)
{
    AddFeature(name, std::to_string(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, unsigned long val)
{
    AddFeature(name, std::to_string(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, long long val)
{
    AddFeature(name, std::to_string(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, unsigned long long val)
{
    AddFeature(name, std::to_string(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, Float16 val)
{
    AddFeature(name, FormatFloat(static_cast<float>(val)));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, float val)
{
    AddFeature(name, FormatFloat(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, double val)
{
    AddFeature(name, FormatFloat(val));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const std::string& val,
                                                        bool)
{
    AddFeature(name, val);
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const std::string& val,
                                                        std::size_t,
                                                        char)
{
    AddFeature(name, val);
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkEventId& event_id)
{
    int id = event_id;

    if (CurrentStringData && id >= 0 && id < static_cast<int>(CurrentStringData->GetEventNames().GetSize()))
    {
        AddFeature(name, "@event:" + CurrentStringData->GetEventNames()[id].GetValue());
        return;
    }

    AddFeature(name, "@event:" + std::to_string(id));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkAttributeId& attr_id)
{
    int id = attr_id;

    if (CurrentStringData && id >= 0
        && id < static_cast<int>(CurrentStringData->GetAttributeNames().GetSize()))
    {
        AddFeature(name, "@attr:" + CurrentStringData->GetAttributeNames()[id].GetValue());
        return;
    }

    AddFeature(name, "@attr:" + std::to_string(id));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkVariableId& var_id)
{
    int id = var_id;

    if (CurrentStringData && id >= 0
        && id < static_cast<int>(CurrentStringData->GetVariableNames().GetSize()))
    {
        AddFeature(name, "@var:" + CurrentStringData->GetVariableNames()[id].GetValue());
        return;
    }

    AddFeature(name, "@var:" + std::to_string(id));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkCharacterPropertyId& prop_id)
{
    int id = prop_id;

    if (CurrentStringData && id >= 0
        && id < static_cast<int>(CurrentStringData->GetCharacterPropertyNames().GetSize()))
    {
        AddFeature(name, "@prop:" + CurrentStringData->GetCharacterPropertyNames()[id].GetValue());
        return;
    }

    AddFeature(name, "@prop:" + std::to_string(id));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkCString& cstring)
{
    AddFeature(name, cstring.IsNull() ? "@null" : cstring.GetValue());
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkStringPtr& string_ptr)
{
    AddFeature(name, string_ptr.IsNull() ? "@null" : string_ptr.GetValue());
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkEnumBase& val)
{
    AddFeature(name, val.str());
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkVector4& vec4)
{
    AddFeature(name, FormatVec4(vec4));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkVector8& vec8)
{
    AddFeature(name, FormatVec4(vec8.GetLin()) + FormatVec4(vec8.GetAng()));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkQuaternion& quaternion)
{
    AddFeature(name, FormatQuat(quaternion));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkQsTransform& qs_transform)
{
    AddFeature(name,
               FormatVec4(qs_transform.GetTranslation(), true) + FormatQuat(qs_transform.GetRotation())
                   + FormatVec4(qs_transform.GetScale(), true));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkUFloat8& ufloat8)
{
    AddFeature(name, std::to_string(ufloat8.AsByte()));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkLong& _long)
{
    AddFeature(name, std::to_string(_long.AsInt64()));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkUlong& ulong)
{
    AddFeature(name, std::to_string(ulong.AsUint64()));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name, const nemesis::hkHalf& half)
{
    AddFeature(name, FormatFloat(half.AsFloat()));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkTransform& transform)
{
    AddFeature(name, FormatTransform(transform));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkMatrix3& matrix3)
{
    AddFeature(name, FormatMat3(matrix3));
}

void nemesis::DeltaSerializer::IRSerializer::WriteValue(const std::string& name,
                                                        const nemesis::hkMatrix4& matrix4)
{
    AddFeature(name, FormatMat4(matrix4));
}

void nemesis::DeltaSerializer::IRSerializer::WriteObject(const std::string& name,
                                                         const nemesis::hkSmallArrayBase& array)
{
    WriteArrayObjectImpl(name, array);
}

void nemesis::DeltaSerializer::IRSerializer::WriteObject(const std::string& name,
                                                         const nemesis::hkArrayBase& array)
{
    WriteArrayObjectImpl(name, array);
}

void nemesis::DeltaSerializer::IRSerializer::WriteObject(const std::string& name,
                                                         const nemesis::hkRefVariant& ref_obj)
{
    if (ref_obj.IsNull())
    {
        AddFeature(name, "@ref:null");
        return;
    }

    const auto& target = ref_obj.GetReference();
    auto* cls_ptr      = target.GetClass(ContentsVersion);
    AddFeature(name, std::string("@ref:") + (cls_ptr ? cls_ptr->GetName() : "?"));
    EnqueueChild(&target);
}

void nemesis::DeltaSerializer::IRSerializer::WriteObject(const std::string& name,
                                                         const nemesis::HavokObject& havok_obj)
{
    std::string seg = name;

    if (seg.empty() && !ArrayIndexStack.empty())
    {
        seg = "[" + std::to_string(ArrayIndexStack.back()++) + "]";
    }

    if (!seg.empty()) ScopePath.push_back(seg);
    havok_obj.SerializeTo(*this);
    if (!seg.empty()) ScopePath.pop_back();
}

void nemesis::DeltaSerializer::IRSerializer::WriteObject(const std::string& name,
                                                         const nemesis::HavokObject* const* ptr_obj_ptr)
{
    if (!ptr_obj_ptr || !(*ptr_obj_ptr))
    {
        AddFeature(name, "@ref:null");
        return;
    }

    const auto* target = *ptr_obj_ptr;
    auto* cls_ptr      = target->GetClass(ContentsVersion);
    AddFeature(name, std::string("@ref:") + (cls_ptr ? cls_ptr->GetName() : "?"));
    EnqueueChild(target);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const void* (&)[],
                                                             size_t size,
                                                             size_t)
{
    AddFeature(name, "@raw_array:" + std::to_string(size));
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const bool* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const char* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const unsigned char* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const short* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const unsigned short* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const int* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const unsigned int* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const long* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const unsigned long* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const long long* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const unsigned long long* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const Float16* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const float* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const double* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkCString* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkStringPtr* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkEnumBase* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkVector4* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkVector8* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkQuaternion* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkQsTransform* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkUFloat8* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkLong* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkUlong* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkHalf* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkTransform* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkMatrix3* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayValue(const std::string& name,
                                                             const nemesis::hkMatrix4* (&list)[],
                                                             size_t size)
{
    WriteArrayValuesImpl(name, list, size);
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayObject(const std::string& name,
                                                              const nemesis::HavokObject* (&list)[],
                                                              size_t size)
{
    if (!name.empty()) ScopePath.push_back(name);
    ArrayIndexStack.push_back(0);
    AddFeature("__size__", std::to_string(size));

    for (size_t i = 0; i < size; ++i)
    {
        if (list[i])
        {
            WriteObject("", *list[i]);
        }
    }

    ArrayIndexStack.pop_back();
    if (!name.empty()) ScopePath.pop_back();
}

void nemesis::DeltaSerializer::IRSerializer::WriteArrayRefObject(const std::string& name,
                                                                 const nemesis::hkRefVariant* (&list)[],
                                                                 size_t size)
{
    if (!name.empty()) ScopePath.push_back(name);
    ArrayIndexStack.push_back(0);
    AddFeature("__size__", std::to_string(size));

    for (size_t i = 0; i < size; ++i)
    {
        if (list[i])
        {
            WriteObject("", *list[i]);
        }
    }

    ArrayIndexStack.pop_back();
    if (!name.empty()) ScopePath.pop_back();
}

// ============================================================================
// DeltaSerializer: GumTree-style Two-Phase Graph Matching + Histogram Patching
// ============================================================================

nemesis::DeltaSerializer::DeltaSerializer(nemesis::HavokVersion version, std::string mod_code)
    : Version(version)
    , ModCode(std::move(mod_code))
{
}

double nemesis::DeltaSerializer::ComputeNodeSimilarity(
    const IRNode& orig_node,
    const IRNode& mod_node,
    const UMap<const nemesis::HavokObject*, const nemesis::HavokObject*>& mod_to_orig)
{
    if (orig_node.ClassName != mod_node.ClassName) return 0.0;

    // 1. Field-level Dice coefficient over (key, value) multiset
    double field_dice = 1.0;

    if (!orig_node.Features.empty() || !mod_node.Features.empty())
    {
        UMap<std::string, size_t> orig_counts;
        orig_counts.reserve(orig_node.Features.size());

        for (const auto& [k, v] : orig_node.Features)
        {
            ++orig_counts[k + "=" + v];
        }

        size_t common = 0;

        for (const auto& [k, v] : mod_node.Features)
        {
            auto it = orig_counts.find(k + "=" + v);

            if (it != orig_counts.end() && it->second > 0)
            {
                ++common;
                --it->second;
            }
        }

        field_dice = (2.0 * static_cast<double>(common))
                     / static_cast<double>(orig_node.Features.size() + mod_node.Features.size());
    }

    // 2. Matched neighbor (children + parents) Dice coefficient
    size_t orig_neighbors = orig_node.Children.size() + orig_node.Parents.size();
    size_t mod_neighbors  = mod_node.Children.size() + mod_node.Parents.size();

    if (orig_neighbors == 0 && mod_neighbors == 0)
    {
        return field_dice;
    }

    USet<const nemesis::HavokObject*> orig_neighbor_set;
    orig_neighbor_set.insert(orig_node.Children.begin(), orig_node.Children.end());
    orig_neighbor_set.insert(orig_node.Parents.begin(), orig_node.Parents.end());

    size_t matched_neighbors = 0;

    auto count_matched = [&](const Vec<const nemesis::HavokObject*>& list)
    {
        for (const auto* ptr : list)
        {
            auto it = mod_to_orig.find(ptr);

            if (it != mod_to_orig.end() && orig_neighbor_set.count(it->second) > 0)
            {
                ++matched_neighbors;
            }
        }
    };

    count_matched(mod_node.Children);
    count_matched(mod_node.Parents);

    double neighbor_dice = (2.0 * static_cast<double>(matched_neighbors))
                           / static_cast<double>(orig_neighbors + mod_neighbors);

    return 0.7 * field_dice + 0.3 * neighbor_dice;
}

UMap<const nemesis::HavokObject*, const nemesis::HavokObject*>
nemesis::DeltaSerializer::MatchGraphs(const IRGraph& orig_graph, const IRGraph& mod_graph)
{
    UMap<const nemesis::HavokObject*, const nemesis::HavokObject*> mod_to_orig;
    USet<const nemesis::HavokObject*> matched_orig;

    auto pair_nodes = [&](const nemesis::HavokObject* orig_ptr, const nemesis::HavokObject* mod_ptr) -> bool
    {
        if (!orig_ptr || !mod_ptr) return false;
        if (matched_orig.count(orig_ptr) || mod_to_orig.count(mod_ptr)) return false;

        matched_orig.insert(orig_ptr);
        mod_to_orig[mod_ptr] = orig_ptr;
        return true;
    };

    // Phase 1a: Anchor roots
    if (orig_graph.Root && mod_graph.Root)
    {
        pair_nodes(orig_graph.Root, mod_graph.Root);
    }

    // Phase 1b: Match singleton classes (appearing exactly once in both graphs)
    {
        UMap<std::string, Vec<const nemesis::HavokObject*>> orig_by_class;
        UMap<std::string, Vec<const nemesis::HavokObject*>> mod_by_class;

        for (const auto& n : orig_graph.Nodes) orig_by_class[n->ClassName].push_back(n->ObjectPtr);
        for (const auto& n : mod_graph.Nodes) mod_by_class[n->ClassName].push_back(n->ObjectPtr);

        for (const auto& [cls, orig_list] : orig_by_class)
        {
            if (orig_list.size() != 1) continue;

            auto mit = mod_by_class.find(cls);

            if (mit != mod_by_class.end() && mit->second.size() == 1)
            {
                pair_nodes(orig_list[0], mit->second[0]);
            }
        }
    }

    // Phase 1c: Match globally unique (ClassName, StructuralHash) subtrees
    {
        UMap<std::string, Vec<const nemesis::HavokObject*>> orig_by_hash;
        UMap<std::string, Vec<const nemesis::HavokObject*>> mod_by_hash;

        for (const auto& n : orig_graph.Nodes)
        {
            if (matched_orig.count(n->ObjectPtr)) continue;
            orig_by_hash[n->ClassName + "#" + std::to_string(n->StructuralHash)].push_back(n->ObjectPtr);
        }

        for (const auto& n : mod_graph.Nodes)
        {
            if (mod_to_orig.count(n->ObjectPtr)) continue;
            mod_by_hash[n->ClassName + "#" + std::to_string(n->StructuralHash)].push_back(n->ObjectPtr);
        }

        for (const auto& [key, orig_list] : orig_by_hash)
        {
            if (orig_list.size() != 1) continue;

            auto mit = mod_by_hash.find(key);

            if (mit != mod_by_hash.end() && mit->second.size() == 1)
            {
                pair_nodes(orig_list[0], mit->second[0]);
            }
        }
    }

    // Helper: Top-down propagation from matched parents to their unmatched children
    auto propagate_from_parents = [&]() -> bool
    {
        bool progress = false;

        Vec<Pair<const nemesis::HavokObject*, const nemesis::HavokObject*>> matched_pairs;
        matched_pairs.reserve(mod_to_orig.size());

        for (const auto& [m_ptr, o_ptr] : mod_to_orig)
        {
            matched_pairs.emplace_back(o_ptr, m_ptr);
        }

        for (const auto& [o_ptr, m_ptr] : matched_pairs)
        {
            const IRNode* o_node = orig_graph.NodeMap.at(o_ptr);
            const IRNode* m_node = mod_graph.NodeMap.at(m_ptr);

            // 1) Exact structural hash match among children
            for (const auto* mc : m_node->Children)
            {
                if (mod_to_orig.count(mc)) continue;
                const IRNode* mc_node = mod_graph.NodeMap.at(mc);

                for (const auto* oc : o_node->Children)
                {
                    if (matched_orig.count(oc)) continue;
                    const IRNode* oc_node = orig_graph.NodeMap.at(oc);

                    if (oc_node->ClassName == mc_node->ClassName
                        && oc_node->StructuralHash == mc_node->StructuralHash)
                    {
                        if (pair_nodes(oc, mc)) progress = true;
                        break;
                    }
                }
            }

            // 2) Identity key match among children
            for (const auto* mc : m_node->Children)
            {
                if (mod_to_orig.count(mc)) continue;
                const IRNode* mc_node = mod_graph.NodeMap.at(mc);

                if (mc_node->IdentityKey.empty()) continue;

                const nemesis::HavokObject* candidate = nullptr;
                size_t match_count                    = 0;

                for (const auto* oc : o_node->Children)
                {
                    if (matched_orig.count(oc)) continue;
                    const IRNode* oc_node = orig_graph.NodeMap.at(oc);

                    if (oc_node->ClassName == mc_node->ClassName
                        && oc_node->IdentityKey == mc_node->IdentityKey)
                    {
                        candidate = oc;
                        ++match_count;
                    }
                }

                if (match_count == 1 && pair_nodes(candidate, mc))
                {
                    progress = true;
                }
            }

            // 3) Same-position single unmatched child of same class
            if (o_node->Children.size() == m_node->Children.size())
            {
                for (size_t i = 0; i < o_node->Children.size(); ++i)
                {
                    const auto* oc = o_node->Children[i];
                    const auto* mc = m_node->Children[i];

                    if (matched_orig.count(oc) || mod_to_orig.count(mc)) continue;

                    const IRNode* oc_node = orig_graph.NodeMap.at(oc);
                    const IRNode* mc_node = mod_graph.NodeMap.at(mc);

                    if (oc_node->ClassName == mc_node->ClassName
                        && ComputeNodeSimilarity(*oc_node, *mc_node, mod_to_orig) >= 0.5)
                    {
                        if (pair_nodes(oc, mc)) progress = true;
                    }
                }
            }
        }

        return progress;
    };

    while (propagate_from_parents()) {}

    // Phase 1d: Globally unique (ClassName, IdentityKey) matching
    {
        UMap<std::string, Vec<const nemesis::HavokObject*>> orig_by_id;
        UMap<std::string, Vec<const nemesis::HavokObject*>> mod_by_id;

        for (const auto& n : orig_graph.Nodes)
        {
            if (matched_orig.count(n->ObjectPtr) || n->IdentityKey.empty()) continue;
            orig_by_id[n->ClassName + "|" + n->IdentityKey].push_back(n->ObjectPtr);
        }

        for (const auto& n : mod_graph.Nodes)
        {
            if (mod_to_orig.count(n->ObjectPtr) || n->IdentityKey.empty()) continue;
            mod_by_id[n->ClassName + "|" + n->IdentityKey].push_back(n->ObjectPtr);
        }

        for (const auto& [key, orig_list] : orig_by_id)
        {
            if (orig_list.size() != 1) continue;

            auto mit = mod_by_id.find(key);

            if (mit != mod_by_id.end() && mit->second.size() == 1)
            {
                pair_nodes(orig_list[0], mit->second[0]);
            }
        }
    }

    while (propagate_from_parents()) {}

    // Phase 2: Fallback field/neighbor Dice similarity among remaining unmatched nodes of same ClassName
    {
        UMap<std::string, Vec<const IRNode*>> orig_unmatched;
        UMap<std::string, Vec<const IRNode*>> mod_unmatched;

        for (const auto& n : orig_graph.Nodes)
        {
            if (!matched_orig.count(n->ObjectPtr))
            {
                orig_unmatched[n->ClassName].push_back(n.get());
            }
        }

        for (const auto& n : mod_graph.Nodes)
        {
            if (!mod_to_orig.count(n->ObjectPtr))
            {
                mod_unmatched[n->ClassName].push_back(n.get());
            }
        }

        constexpr double SIMILARITY_THRESHOLD = 0.5;

        for (const auto& [cls, mod_list] : mod_unmatched)
        {
            auto oit = orig_unmatched.find(cls);

            if (oit == orig_unmatched.end() || oit->second.empty()) continue;

            const auto& orig_list = oit->second;

            struct ScoredPair
            {
                double Score;
                const nemesis::HavokObject* OrigPtr;
                const nemesis::HavokObject* ModPtr;
            };

            Vec<ScoredPair> candidates;

            for (const IRNode* mn : mod_list)
            {
                for (const IRNode* on : orig_list)
                {
                    double score = ComputeNodeSimilarity(*on, *mn, mod_to_orig);

                    if (score >= SIMILARITY_THRESHOLD)
                    {
                        candidates.push_back({score, on->ObjectPtr, mn->ObjectPtr});
                    }
                }
            }

            std::sort(candidates.begin(),
                      candidates.end(),
                      [](const ScoredPair& a, const ScoredPair& b) { return a.Score > b.Score; });

            for (const auto& c : candidates)
            {
                pair_nodes(c.OrigPtr, c.ModPtr);
            }
        }
    }

    while (propagate_from_parents()) {}

    return mod_to_orig;
}

VecStr nemesis::DeltaSerializer::SplitXmlLines(const std::string& xml)
{
    VecStr lines;
    std::istringstream iss(xml);
    std::string line;

    while (std::getline(iss, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }

        if (line.find(" SERIALIZE_IGNORED ") != std::string::npos)
        {
            continue;
        }

        lines.push_back(std::move(line));
    }

    while (!lines.empty() && lines.back().empty())
    {
        lines.pop_back();
    }

    return lines;
}

std::string nemesis::DeltaSerializer::BuildNodePatch(const VecStr& orig_lines, const VecStr& mod_lines) const
{
    auto hunks = nemesis::HistogramDiff::ComputeHunks(orig_lines, mod_lines);

    if (hunks.empty()) return "";

    std::ostringstream oss;

    // Line 1 must be the <hkobject ...> header so HkxNode::Deserialize identifies the node
    if (!orig_lines.empty())
    {
        oss << orig_lines[0] << "\n";
    }

    for (const auto& hunk : hunks)
    {
        // GoToLine(N) positions BaseIndex after 1-based line N (i.e. before 0-based index N)
        oss << "<!-- GOTO ^" << hunk.OrigStart << "^ -->\n";
        oss << "<!-- MOD_CODE_OPEN ~" << ModCode << "~ -->\n";

        if (hunk.OrigCount == 0)
        {
            // Pure insertion
            for (const auto& line : hunk.ModItems)
            {
                oss << line << "\n";
            }

            oss << "<!-- MOD_CODE_CLOSE -->\n";
        }
        else
        {
            // Modification and/or deletion
            for (const auto& line : hunk.ModItems)
            {
                oss << line << "\n";
            }

            if (hunk.ModItems.size() < hunk.OrigCount)
            {
                size_t deleted_count = hunk.OrigCount - hunk.ModItems.size();

                for (size_t i = 0; i < deleted_count; ++i)
                {
                    oss << "//* delete this line *//\n";
                }
            }

            oss << "<!-- MOD_CODE_ORIGINAL -->\n";

            for (size_t i = 0; i < hunk.OrigCount; ++i)
            {
                oss << orig_lines[hunk.OrigStart + i] << "\n";
            }

            oss << "<!-- MOD_CODE_CLOSE -->\n";
        }
    }

    oss << "<!-- GOTOEND -->\n";
    return oss.str();
}

void nemesis::DeltaSerializer::Serialize(const nemesis::hkPackfile& original,
                                         const nemesis::hkPackfile& modified)
{
    Patches.clear();

    // 1. Extract semantic IR graphs for both packfiles
    IRSerializer orig_ir_ser(Version);
    IRGraph orig_graph = orig_ir_ser.Extract(original);

    IRSerializer mod_ir_ser(Version);
    IRGraph mod_graph = mod_ir_ser.Extract(modified);

    // 2. Match nodes using GumTree-style two-phase graph matching
    auto mod_to_orig = MatchGraphs(orig_graph, mod_graph);

    // 3. Serialize original packfile via XmlSerializer to get canonical vanilla IDs & per-node XML
    nemesis::XmlSerializer orig_xml_ser(Version);
    auto orig_xml_nodes = orig_xml_ser.SerializeToNodeMap(original);
    const auto& orig_id_map = orig_xml_ser.GetObjectIdMap();

    UMap<const nemesis::HavokObject*, std::string> orig_xml_map;
    orig_xml_map.reserve(orig_xml_nodes.size());

    for (auto& [ptr, xml] : orig_xml_nodes)
    {
        orig_xml_map.emplace(ptr, std::move(xml));
    }

    // 4. Build target ID map for modified nodes:
    //    matched -> vanilla #xxxx ID
    //    unmatched (new) -> #<mod_code>$<counter>
    UMap<const nemesis::HavokObject*, std::string> mod_target_ids;
    mod_target_ids.reserve(mod_graph.Nodes.size());
    size_t new_node_counter = 0;

    for (const auto& node_uptr : mod_graph.Nodes)
    {
        const auto* mod_ptr = node_uptr->ObjectPtr;
        auto mit            = mod_to_orig.find(mod_ptr);

        if (mit != mod_to_orig.end())
        {
            auto id_it = orig_id_map.find(mit->second);

            if (id_it != orig_id_map.end())
            {
                mod_target_ids[mod_ptr] = id_it->second;
                continue;
            }
        }

        mod_target_ids[mod_ptr] = "#" + ModCode + "$" + std::to_string(new_node_counter++);
    }

    // 5. Serialize modified packfile via XmlSerializer using mapped target IDs
    nemesis::XmlSerializer mod_xml_ser(Version);
    auto mod_xml_nodes = mod_xml_ser.SerializeToNodeMap(
        modified,
        [&mod_target_ids](const nemesis::HavokObject* ptr) -> std::string
        {
            auto it = mod_target_ids.find(ptr);
            return (it != mod_target_ids.end()) ? it->second : "";
        });

    // 6. Diff matched nodes with HistogramDiff & collect brand-new nodes
    for (const auto& [mod_ptr, mod_xml] : mod_xml_nodes)
    {
        const std::string& target_id = mod_target_ids[mod_ptr];
        VecStr mod_lines             = SplitXmlLines(mod_xml);

        auto mit = mod_to_orig.find(mod_ptr);

        if (mit == mod_to_orig.end())
        {
            // Brand-new node added by the mod
            std::ostringstream oss;

            for (const auto& line : mod_lines)
            {
                oss << line << "\n";
            }

            Patches.push_back({target_id, oss.str(), true});
            continue;
        }

        auto orig_xml_it = orig_xml_map.find(mit->second);

        if (orig_xml_it == orig_xml_map.end()) continue;

        VecStr orig_lines = SplitXmlLines(orig_xml_it->second);
        std::string patch = BuildNodePatch(orig_lines, mod_lines);

        if (!patch.empty())
        {
            Patches.push_back({target_id, std::move(patch), false});
        }
    }
}

void nemesis::DeltaSerializer::Save(const std::filesystem::path& output_dir) const
{
    std::filesystem::create_directories(output_dir);

    size_t modified_count = 0;
    size_t new_count      = 0;

    for (const auto& patch : Patches)
    {
        std::filesystem::path file_path = output_dir / (patch.NodeId + ".txt");
        std::ofstream out(file_path, std::ios::binary);

        if (!out)
        {
            std::error_code ec(errno, std::system_category());
            throw std::runtime_error("Failed to open file: \"" + nemesis::to_utf8_string(file_path)
                                     + "\"\nMessage: " + ec.message());
        }

        out << patch.Content;
        out.close();

        if (patch.IsNewNode)
            ++new_count;
        else
            ++modified_count;
    }

    std::cout << "Generated " << Patches.size() << " patch file(s) (" << modified_count << " modified, "
              << new_count << " new) in \"" << nemesis::to_utf8_string(output_dir) << "\"" << std::endl;
}

const Vec<nemesis::DeltaSerializer::PatchFile>& nemesis::DeltaSerializer::GetPatches() const noexcept
{
    return Patches;
}

nemesis::HavokVersion nemesis::DeltaSerializer::GetContentsVersion() const noexcept
{
    return Version;
}
