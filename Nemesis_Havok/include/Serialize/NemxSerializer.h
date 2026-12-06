#pragma once

#include <string_view>

#include "Serialize/XmlSerializer.h"

namespace nemesis
{
    struct NemxSerializer : nemesis::XmlSerializer
    {
    private:
        enum BindingType
        {
            NONE,
            VARRIABLE,
            CHARACTER_PROPERTY
        };

        bool EmitMacros                = true;
        BindingType CurrentBindingType = nemesis::NemxSerializer::NONE;

        const nemesis::hkbBehaviorGraphStringData* CachedStringData = nullptr;

        UMap<std::string, size_t> EventNameCounts;
        UMap<std::string, size_t> AttributeNameCounts;
        UMap<std::string, size_t> VariableNameCounts;
        UMap<std::string, size_t> PropertyNameCounts;

        static void PopulateNameCounts(const nemesis::hkArray<nemesis::hkCString>& names,
                                       UMap<std::string, size_t>& counts);

        void ClearNameCountCache();
        void EnsureNameCountCache();
        void WriteMacroOrId(const std::string& name,
                            int id,
                            const nemesis::hkArray<nemesis::hkCString>& names,
                            const UMap<std::string, size_t>& counts,
                            std::string_view prefix,
                            const char* type_label);

    public:
        using nemesis::XmlSerializer::Serialize;
        using nemesis::XmlSerializer::WriteValue;

        explicit NemxSerializer(nemesis::HavokVersion version, bool emit_macros = true);

        void SetEmitMacros(bool emit_macros) noexcept;
        bool IsEmitMacros() const noexcept;

        void Serialize(const nemesis::hkPackfile& packfile) override;

        void WriteValue(const std::string& name, const nemesis::hkEventId& event_id) override;
        void WriteValue(const std::string& name, const nemesis::hkAttributeId& attr_id) override;
        void WriteValue(const std::string& name, const nemesis::hkVariableId& var_id) override;
        void WriteValue(const std::string& name, const nemesis::hkCharacterPropertyId& prop_id) override;

        void WriteObject(const std::string& name, const nemesis::HavokObject& hk_obj) override;
    };
}
