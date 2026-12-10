#pragma once

#include <string_view>

#include "Serialize/XmlSerializer.h"

namespace nemesis
{
    struct NemxSerializer : nemesis::XmlSerializer
    {
    private:
        bool EmitMacros                                             = true;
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
        void WriteMultilineFloats(const std::string& name, std::initializer_list<float> values);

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

        void WriteValue(const std::string& name, const nemesis::hkVector4& vec4) override;
        void WriteValue(const std::string& name, const nemesis::hkVector8& vec8) override;
        void WriteValue(const std::string& name, const nemesis::hkQuaternion& quaternion) override;
        void WriteValue(const std::string& name, const nemesis::hkQsTransform& qs_transform) override;
        void WriteValue(const std::string& name, const nemesis::hkTransform& transform) override;
        void WriteValue(const std::string& name, const nemesis::hkMatrix3& matrix3) override;
        void WriteValue(const std::string& name, const nemesis::hkMatrix4& matrix4) override;
    };
}
