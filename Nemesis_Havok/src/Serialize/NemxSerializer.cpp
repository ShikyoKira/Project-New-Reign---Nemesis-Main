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
