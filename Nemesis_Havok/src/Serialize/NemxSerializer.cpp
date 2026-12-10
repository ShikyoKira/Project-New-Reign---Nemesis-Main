#include "Serialize/NemxSerializer.h"

#include <stdexcept>
#include <string>

#include "Havok/hkbBehaviorGraphStringData.h"
#include "Havok/hkbVariableBindingSetBinding.h"

void nemesis::NemxSerializer::PopulateNameCounts(const nemesis::hkArray<nemesis::hkCString>& names, UMap<std::string, size_t>& counts)
{
    unsigned int count = names.GetSize();
    counts.reserve(count);

    for (unsigned int i = 0; i < count; ++i)
    {
        ++counts[names[i].GetValue()];
    }
}

nemesis::NemxSerializer::NemxSerializer(nemesis::HavokVersion version, bool emit_macros)
    : XmlSerializer(version)
    , EmitMacros(emit_macros)
{
    EmitSerializeIgnored = false;
}

void nemesis::NemxSerializer::SetEmitMacros(bool emit_macros) noexcept
{
    EmitMacros = emit_macros;
}

bool nemesis::NemxSerializer::IsEmitMacros() const noexcept
{
    return EmitMacros;
}

void nemesis::NemxSerializer::ClearNameCountCache()
{
    CachedStringData = nullptr;
    EventNameCounts.clear();
    AttributeNameCounts.clear();
    VariableNameCounts.clear();
    PropertyNameCounts.clear();
}

void nemesis::NemxSerializer::EnsureNameCountCache()
{
    if (CachedStringData == CurrentStringData) return;

    ClearNameCountCache();
    CachedStringData = CurrentStringData;

    if (!CurrentStringData) return;

    PopulateNameCounts(CurrentStringData->GetEventNames(), EventNameCounts);
    PopulateNameCounts(CurrentStringData->GetAttributeNames(), AttributeNameCounts);
    PopulateNameCounts(CurrentStringData->GetVariableNames(), VariableNameCounts);
    PopulateNameCounts(CurrentStringData->GetCharacterPropertyNames(), PropertyNameCounts);
}

void nemesis::NemxSerializer::WriteMacroOrId(const std::string& name,
                                             int id,
                                             const nemesis::hkArray<nemesis::hkCString>& names,
                                             const UMap<std::string, size_t>& counts,
                                             std::string_view prefix,
                                             const char* type_label)
{
    if (!CurrentStringData)
    {
        WriteValue(name, id);
        return;
    }

    int size = static_cast<int>(names.GetSize());

    if (id < -1 || size <= id)
    {
        throw std::runtime_error(std::string(type_label) + " id out of bounds (" + std::to_string(id) + ")");
    }

    if (EmitMacros && id >= 0)
    {
        EnsureNameCountCache();
        const std::string& entry_name = names[id].GetValue();

        if (!entry_name.empty() && entry_name.find("]$") == std::string::npos)
        {
            auto it = counts.find(entry_name);

            if (it != counts.end() && it->second == 1)
            {
                WriteHkxParam(name, std::string(prefix) + entry_name + "]$", true);
                return;
            }
        }
    }

    WriteValue(name, id);
}

void nemesis::NemxSerializer::Serialize(const nemesis::hkPackfile& packfile)
{
    ClearNameCountCache();
    XmlSerializer::Serialize(packfile);
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkEventId& event_id)
{
    if (!CurrentStringData)
    {
        WriteValue(name, static_cast<int>(event_id));
        return;
    }

    EnsureNameCountCache();
    WriteMacroOrId(name,
                   static_cast<int>(event_id),
                   CurrentStringData->GetEventNames(),
                   EventNameCounts,
                   "$@EventID[",
                   "Event");
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkAttributeId& attr_id)
{
    if (!CurrentStringData)
    {
        WriteValue(name, static_cast<int>(attr_id));
        return;
    }

    EnsureNameCountCache();
    WriteMacroOrId(name,
                   static_cast<int>(attr_id),
                   CurrentStringData->GetAttributeNames(),
                   AttributeNameCounts,
                   "$@AttributeID[",
                   "Attribute");
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkVariableId& var_id)
{
    if (!CurrentStringData)
    {
        WriteValue(name, static_cast<int>(var_id));
        return;
    }

    EnsureNameCountCache();
    WriteMacroOrId(name,
                   static_cast<int>(var_id),
                   CurrentStringData->GetVariableNames(),
                   VariableNameCounts,
                   "$@VariableID[",
                   "Variable");
}

void nemesis::NemxSerializer::WriteValue(const std::string& name,
                                         const nemesis::hkCharacterPropertyId& prop_id)
{
    if (!CurrentStringData)
    {
        WriteValue(name, static_cast<int>(prop_id));
        return;
    }

    EnsureNameCountCache();
    WriteMacroOrId(name,
                   static_cast<int>(prop_id),
                   CurrentStringData->GetCharacterPropertyNames(),
                   PropertyNameCounts,
                   "$@PropertyID[",
                   "Character property");
}

void nemesis::NemxSerializer::WriteMultilineFloats(const std::string& name,
                                                   std::initializer_list<float> values)
{
    OpenXmlTag("hkparam", std::array<Pair<std::string, std::string>, 1>{std::make_pair("name", name)});

    for (float val : values)
    {
        WriteHkxParam("", ToString(val, 6), false);
    }

    CloseXmlTag("hkparam");
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkVector4& vec4)
{
    if (name.empty())
    {
        XmlSerializer::WriteValue(name, vec4);
        return;
    }

    WriteMultilineFloats(name, {vec4.GetX(), vec4.GetY(), vec4.GetZ(), vec4.GetW()});
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkVector8& vec8)
{
    if (name.empty())
    {
        XmlSerializer::WriteValue(name, vec8);
        return;
    }

    const auto& lin = vec8.GetLin();
    const auto& ang = vec8.GetAng();
    WriteMultilineFloats(
        name, {lin.GetX(), lin.GetY(), lin.GetZ(), lin.GetW(), ang.GetX(), ang.GetY(), ang.GetZ(), ang.GetW()});
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkQuaternion& quaternion)
{
    if (name.empty())
    {
        XmlSerializer::WriteValue(name, quaternion);
        return;
    }

    WriteMultilineFloats(name, {quaternion.GetX(), quaternion.GetY(), quaternion.GetZ(), quaternion.GetR()});
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkQsTransform& qs_transform)
{
    if (name.empty())
    {
        XmlSerializer::WriteValue(name, qs_transform);
        return;
    }

    const auto& t = qs_transform.GetTranslation();
    const auto& r = qs_transform.GetRotation();
    const auto& s = qs_transform.GetScale();
    WriteMultilineFloats(
        name, {t.GetX(), t.GetY(), t.GetZ(), r.GetX(), r.GetY(), r.GetZ(), r.GetR(), s.GetX(), s.GetY(), s.GetZ()});
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkTransform& transform)
{
    if (name.empty())
    {
        XmlSerializer::WriteValue(name, transform);
        return;
    }

    const auto& rot = transform.GetRotation();
    const auto& c0  = rot.GetCol0();
    const auto& c1  = rot.GetCol1();
    const auto& c2  = rot.GetCol2();
    const auto& t   = transform.GetTranslation();
    WriteMultilineFloats(name,
                         {c0.GetX(),
                          c0.GetY(),
                          c0.GetZ(),
                          c1.GetX(),
                          c1.GetY(),
                          c1.GetZ(),
                          c2.GetX(),
                          c2.GetY(),
                          c2.GetZ(),
                          t.GetX(),
                          t.GetY(),
                          t.GetZ()});
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkMatrix3& matrix3)
{
    if (name.empty())
    {
        XmlSerializer::WriteValue(name, matrix3);
        return;
    }

    const auto& c0 = matrix3.GetCol0();
    const auto& c1 = matrix3.GetCol1();
    const auto& c2 = matrix3.GetCol2();
    WriteMultilineFloats(
        name, {c0.GetX(), c0.GetY(), c0.GetZ(), c1.GetX(), c1.GetY(), c1.GetZ(), c2.GetX(), c2.GetY(), c2.GetZ()});
}

void nemesis::NemxSerializer::WriteValue(const std::string& name, const nemesis::hkMatrix4& matrix4)
{
    if (name.empty())
    {
        XmlSerializer::WriteValue(name, matrix4);
        return;
    }

    const auto& c0 = matrix4.GetCol0();
    const auto& c1 = matrix4.GetCol1();
    const auto& c2 = matrix4.GetCol2();
    const auto& c3 = matrix4.GetCol3();
    WriteMultilineFloats(name,
                         {c0.GetX(),
                          c0.GetY(),
                          c0.GetZ(),
                          c0.GetW(),
                          c1.GetX(),
                          c1.GetY(),
                          c1.GetZ(),
                          c1.GetW(),
                          c2.GetX(),
                          c2.GetY(),
                          c2.GetZ(),
                          c2.GetW(),
                          c3.GetX(),
                          c3.GetY(),
                          c3.GetZ(),
                          c3.GetW()});
}
