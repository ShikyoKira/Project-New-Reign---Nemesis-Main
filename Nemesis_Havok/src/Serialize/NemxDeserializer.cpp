#include "Serialize/NemxDeserializer.h"

#include <charconv>
#include <stdexcept>
#include <string>
#include <utility>

#include "Havok/hkPackfile.h"
#include "Havok/hkbVariableBindingSetBinding.h"


void nemesis::NemxDeserializer::PopulateNameLookup(const nemesis::hkArray<nemesis::hkCString>& names,
                                                   UMap<std::string, int>& out_map)
{
    unsigned int count = names.GetSize();
    out_map.reserve(count);

    for (unsigned int i = 0; i < count; ++i)
    {
        out_map.try_emplace(names[i].GetValue(), static_cast<int>(i));
    }
}

void nemesis::NemxDeserializer::ClearLookupCache()
{
    CachedStringData = nullptr;
    EventNameToId.clear();
    AttributeNameToId.clear();
    VariableNameToId.clear();
    PropertyNameToId.clear();
}

void nemesis::NemxDeserializer::EnsureLookupCache(const nemesis::hkbBehaviorGraphStringData& string_data)
{
    if (CachedStringData == &string_data) return;

    ClearLookupCache();
    CachedStringData = &string_data;

    PopulateNameLookup(string_data.GetEventNames(), EventNameToId);
    PopulateNameLookup(string_data.GetAttributeNames(), AttributeNameToId);
    PopulateNameLookup(string_data.GetVariableNames(), VariableNameToId);
    PopulateNameLookup(string_data.GetCharacterPropertyNames(), PropertyNameToId);
}

bool nemesis::NemxDeserializer::TryReadRawToken(const std::string& name, std::string& out_token)
{
    if (name.empty())
    {
        if (!CurrentBlock) return false;

        out_token = TrimXmlString(ReadString(*CurrentBlock));
        return true;
    }

    std::string raw;

    if (!TryReadHkxParam(name, raw, true)) return false;

    out_token = TrimXmlString(raw);
    return true;
}

bool nemesis::NemxDeserializer::TryExtractMacro(const std::string& token,
                                                std::string_view prefix,
                                                std::string& out_name)
{
    if (token.size() < prefix.size() + 2) return false;

    if (token.compare(0, prefix.size(), prefix) != 0) return false;

    if (token.compare(token.size() - 2, 2, "]$") != 0) return false;

    out_name = token.substr(prefix.size(), token.size() - prefix.size() - 2);
    return true;
}

int nemesis::NemxDeserializer::ParseStrictInt(const std::string& token, size_t line)
{
    if (token.empty())
    {
        throw std::runtime_error("Invalid input type (Value: " + token + ", Line: " + std::to_string(line)
                                 + ")");
    }

    int val         = 0;
    const char* beg = token.data();
    const char* end = token.data() + token.size();
    auto [ptr, ec]  = std::from_chars(beg, end, val);

    if (ec != std::errc{} || ptr != end)
    {
        throw std::runtime_error("Invalid input type (Value: " + token + ", Line: " + std::to_string(line)
                                 + ")");
    }

    return val;
}

template <typename IdType>
IdType& nemesis::NemxDeserializer::ReadMacroOrId(
    const std::string& name,
    IdType& id_ref,
    std::string_view prefix,
    const char* type_label,
    const char* lower_label,
    const nemesis::hkArray<nemesis::hkCString>& (nemesis::hkbBehaviorGraphStringData::*names_getter)() const,
    UMap<std::string, int> NemxDeserializer::*lookup_member)
{
    std::string token;

    if (!TryReadRawToken(name, token)) return id_ref = 0;

    size_t line = CurrentLine;
    std::string macro_name;

    if (TryExtractMacro(token, prefix, macro_name))
    {
        ++UnresolvedMacroCount;
        LocalValidation->emplace_back(
            [&id_ref, macro_name = std::move(macro_name), line, prefix, lower_label, lookup_member, this](
                const nemesis::hkbBehaviorGraphStringData& string_data)
            {
                EnsureLookupCache(string_data);
                const auto& lookup = this->*lookup_member;
                auto it            = lookup.find(macro_name);

                if (it == lookup.end())
                {
                    throw std::runtime_error("Unknown " + std::string(lower_label) + " macro: "
                                             + std::string(prefix) + macro_name + "]$ (Line: "
                                             + std::to_string(line) + ")");
                }

                id_ref = it->second;
                --UnresolvedMacroCount;
            });
        return id_ref = -1;
    }

    if (token.rfind("$@", 0) == 0)
    {
        throw std::runtime_error("Invalid " + std::string(lower_label) + " macro (Value: " + token
                                 + ", Line: " + std::to_string(line) + ")");
    }

    int parsed = ParseStrictInt(token, line);
    LocalValidation->emplace_back(
        [parsed, line, type_label, names_getter](const nemesis::hkbBehaviorGraphStringData& string_data)
        {
            int size = static_cast<int>((string_data.*names_getter)().GetSize());

            if (-1 <= parsed && parsed < size) return;

            throw std::runtime_error(std::string(type_label) + " id out of bounds (" + std::to_string(parsed)
                                     + ", Line: " + std::to_string(line) + ")");
        });
    return id_ref = parsed;
}

void nemesis::NemxDeserializer::ValidateStringData()
{
    XmlDeserializer::ValidateStringData();

    if (UnresolvedMacroCount > 0 && !HasReachableStringData())
    {
        throw std::runtime_error("Unresolved macro(s) remaining (" + std::to_string(UnresolvedMacroCount)
                                 + "): no reachable hkbBehaviorGraphStringData");
    }
}

nemesis::hkPackfile nemesis::NemxDeserializer::Deserialize()
{
    UnresolvedMacroCount = 0;
    PendingBindingMacros.clear();
    ClearLookupCache();
    return XmlDeserializer::Deserialize();
}

int& nemesis::NemxDeserializer::ReadValue(const std::string& name, int& val)
{
    if (!ReadingVariableBinding || (name != "rootVariableIndex" && name != "variableIndex"))
    {
        return XmlDeserializer::ReadValue(name, val);
    }

    std::string token;

    if (!TryReadRawToken(name, token)) return val = -1;

    size_t line = CurrentLine;
    std::string macro_name;

    if (TryExtractMacro(token, "$@VariableID[", macro_name))
    {
        PendingBindingMacros.push_back({&val, std::move(macro_name), false, line});
        return val = -1;
    }

    if (TryExtractMacro(token, "$@PropertyID[", macro_name))
    {
        PendingBindingMacros.push_back({&val, std::move(macro_name), true, line});
        return val = -1;
    }

    if (token.rfind("$@", 0) == 0)
    {
        throw std::runtime_error("Invalid variable/property binding macro (Value: " + token
                                 + ", Line: " + std::to_string(line) + ")");
    }

    return val = ParseStrictInt(token, line);
}

nemesis::hkEventId& nemesis::NemxDeserializer::ReadValue(const std::string& name, nemesis::hkEventId& event_id)
{
    return ReadMacroOrId(name,
                         event_id,
                         "$@EventID[",
                         "Event",
                         "event",
                         &nemesis::hkbBehaviorGraphStringData::GetEventNames,
                         &NemxDeserializer::EventNameToId);
}

nemesis::hkAttributeId& nemesis::NemxDeserializer::ReadValue(const std::string& name,
                                                             nemesis::hkAttributeId& attr_id)
{
    return ReadMacroOrId(name,
                         attr_id,
                         "$@AttributeID[",
                         "Attribute",
                         "attribute",
                         &nemesis::hkbBehaviorGraphStringData::GetAttributeNames,
                         &NemxDeserializer::AttributeNameToId);
}

nemesis::hkVariableId& nemesis::NemxDeserializer::ReadValue(const std::string& name,
                                                            nemesis::hkVariableId& var_id)
{
    return ReadMacroOrId(name,
                         var_id,
                         "$@VariableID[",
                         "Variable",
                         "variable",
                         &nemesis::hkbBehaviorGraphStringData::GetVariableNames,
                         &NemxDeserializer::VariableNameToId);
}

nemesis::hkCharacterPropertyId& nemesis::NemxDeserializer::ReadValue(const std::string& name,
                                                                     nemesis::hkCharacterPropertyId& prop_id)
{
    return ReadMacroOrId(name,
                         prop_id,
                         "$@PropertyID[",
                         "Character property",
                         "character property",
                         &nemesis::hkbBehaviorGraphStringData::GetCharacterPropertyNames,
                         &NemxDeserializer::PropertyNameToId);
}

nemesis::HavokObject& nemesis::NemxDeserializer::ReadObject(const std::string& name,
                                                            nemesis::HavokObject& hk_obj)
{
    auto* var_bsb = dynamic_cast<nemesis::hkbVariableBindingSetBinding*>(&hk_obj);

    if (!var_bsb) return XmlDeserializer::ReadObject(name, hk_obj);

    PendingBindingMacros.clear();
    nemesis::OnScopeEnds clear_pending([this]() { PendingBindingMacros.clear(); });

    XmlDeserializer::ReadObject(name, hk_obj);

    bool is_prop_binding = (var_bsb->GetBindingType() == 1);

    for (auto& pending : PendingBindingMacros)
    {
        if (pending.IsProperty != is_prop_binding)
        {
            if (pending.IsProperty)
            {
                throw std::runtime_error("Macro type mismatch: $@PropertyID[" + pending.MacroName
                                         + "]$ used with BINDING_TYPE_VARIABLE (Line: "
                                         + std::to_string(pending.Line) + ")");
            }

            throw std::runtime_error("Macro type mismatch: $@VariableID[" + pending.MacroName
                                     + "]$ used with BINDING_TYPE_CHARACTER_PROPERTY (Line: "
                                     + std::to_string(pending.Line) + ")");
        }

        ++UnresolvedMacroCount;

        int* target_ptr     = pending.TargetPtr;
        bool is_property    = pending.IsProperty;
        size_t line         = pending.Line;

        LocalValidation->emplace_back(
            [target_ptr, is_property, line, macro_name = std::move(pending.MacroName), this](
                const nemesis::hkbBehaviorGraphStringData& string_data)
            {
                EnsureLookupCache(string_data);
                const auto& lookup = is_property ? PropertyNameToId : VariableNameToId;
                auto it            = lookup.find(macro_name);

                if (it == lookup.end())
                {
                    if (is_property)
                    {
                        throw std::runtime_error("Unknown character property macro: $@PropertyID["
                                                 + macro_name + "]$ (Line: " + std::to_string(line) + ")");
                    }

                    throw std::runtime_error("Unknown variable macro: $@VariableID[" + macro_name
                                             + "]$ (Line: " + std::to_string(line) + ")");
                }

                *target_ptr = it->second;
                --UnresolvedMacroCount;
            });
    }

    return hk_obj;
}
