#pragma once

#include <string_view>

#include "Havok/hkbBehaviorGraphStringData.h"

#include "Serialize/XmlDeserializer.h"

namespace nemesis
{
    struct NemxDeserializer : nemesis::XmlDeserializer
    {
    private:
        struct PendingBindingMacro
        {
            int* TargetPtr = nullptr;
            std::string MacroName;
            bool IsProperty = false;
            size_t Line     = 0;
        };

        size_t UnresolvedMacroCount                                 = 0;
        const nemesis::hkbBehaviorGraphStringData* CachedStringData = nullptr;
        UMap<std::string, int> EventNameToId;
        UMap<std::string, int> AttributeNameToId;
        UMap<std::string, int> VariableNameToId;
        UMap<std::string, int> PropertyNameToId;
        Vec<PendingBindingMacro> PendingBindingMacros;

        static void PopulateNameLookup(const nemesis::hkArray<nemesis::hkCString>& names,
                                       UMap<std::string, int>& out_map);

        void ClearLookupCache();
        void EnsureLookupCache(const nemesis::hkbBehaviorGraphStringData& string_data);
        bool TryReadRawToken(const std::string& name, std::string& out_token);

        static bool TryExtractMacro(const std::string& token, std::string_view prefix, std::string& out_name);
        static int ParseStrictInt(const std::string& token, size_t line);

        template <typename IdType>
        IdType& ReadMacroOrId(const std::string& name,
                              IdType& id_ref,
                              std::string_view prefix,
                              const char* type_label,
                              const char* lower_label,
                              const nemesis::hkArray<nemesis::hkCString>& (
                                  nemesis::hkbBehaviorGraphStringData::*names_getter)() const,
                              UMap<std::string, int> NemxDeserializer::*lookup_member);

    protected:
        void ValidateStringData() override;

    public:
        using nemesis::XmlDeserializer::Deserialize;
        using nemesis::XmlDeserializer::ReadObject;
        using nemesis::XmlDeserializer::ReadValue;

        nemesis::hkPackfile Deserialize() override;

        int& ReadValue(const std::string& name, int& val) override;
        nemesis::hkEventId& ReadValue(const std::string& name, nemesis::hkEventId& event_id) override;
        nemesis::hkAttributeId& ReadValue(const std::string& name, nemesis::hkAttributeId& attr_id) override;
        nemesis::hkVariableId& ReadValue(const std::string& name, nemesis::hkVariableId& var_id) override;
        nemesis::hkCharacterPropertyId& ReadValue(const std::string& name,
                                                  nemesis::hkCharacterPropertyId& prop_id) override;

        nemesis::HavokObject& ReadObject(const std::string& name, nemesis::HavokObject& hk_obj) override;
    };
}
