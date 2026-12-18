#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "Enums/HavokVersion.h"
#include "Havok/hkPackfileHeader.h"
#include "Serialize/Serializer.h"
#include "Utilities/OnScopeEnds.h"
#include "Utilities/Types.h"

namespace nemesis
{
    struct hkPackfile;
    struct hkbBehaviorGraphStringData;

    struct DeltaSerializer
    {
    public:
        struct PatchFile
        {
            std::string NodeId;
            std::string Content;
            bool IsNewNode = false;
        };

    private:
        struct IRNode
        {
            const nemesis::HavokObject* ObjectPtr = nullptr;
            std::string ClassName;
            unsigned int Signature = 0;
            std::string NodeName;
            std::string IdentityKey;
            Vec<Pair<std::string, std::string>> Features;
            Vec<const nemesis::HavokObject*> Children;
            UMap<std::string, const nemesis::HavokObject*> NamedChildren;
            Vec<const nemesis::HavokObject*> Parents;
            uint64_t LocalHash      = 0;
            uint64_t StructuralHash = 0;
        };

        struct IRGraph
        {
            const nemesis::HavokObject* Root                           = nullptr;
            const nemesis::hkbBehaviorGraphStringData* StringData      = nullptr;
            Vec<UPtr<IRNode>> Nodes;
            UMap<const nemesis::HavokObject*, IRNode*> NodeMap;
        };

        struct IRSerializer : nemesis::Serializer
        {
        private:
            nemesis::hkPackfileHeader Header;
            const nemesis::hkbBehaviorGraphStringData* CurrentStringData = nullptr;

            IRGraph Graph;
            IRNode* CurrentNode = nullptr;
            VecStr ScopePath;
            Vec<size_t> ArrayIndexStack;
            USet<const nemesis::HavokObject*> VisitedObjects;
            UPtr<Deq<const nemesis::HavokObject*>> LocalQueue
                = std::make_unique<Deq<const nemesis::HavokObject*>>();

            template <typename Container, typename Func>
            static void RunScopedContainer(UPtr<Container>& container, Func func)
            {
                Container* old_cont = container.release();
                nemesis::OnScopeEnds on_ends([old_cont, &container]() { container.reset(old_cont); });
                container = std::make_unique<Container>();
                func();
            }

            void RunLocalQueue();

            std::string MakeFieldKey(const std::string& name);
            void AddFeature(const std::string& name, const std::string& value);
            void EnqueueChild(const std::string& field_key, const nemesis::HavokObject* hkx_ptr);
            void VisitNode(const nemesis::HavokObject* hkx_ptr);
            void FinalizeGraph();

            static uint64_t HashString(const std::string& s) noexcept;
            static uint64_t HashCombine(uint64_t seed, uint64_t v) noexcept;
            uint64_t ComputeStructuralHash(IRNode* node, USet<const nemesis::HavokObject*>& visiting);

            template <typename T>
            void WriteArrayObjectImpl(const std::string& name, const T& array)
            {
                if (!name.empty()) ScopePath.push_back(name);
                ArrayIndexStack.push_back(0);
                AddFeature("__size__", std::to_string(array.GetSize()));
                array.SerializeTo(*this);
                ArrayIndexStack.pop_back();
                if (!name.empty()) ScopePath.pop_back();
            }

            template <typename T>
            void WriteArrayValuesImpl(const std::string& name, const T* (&list)[], size_t size)
            {
                if (!name.empty()) ScopePath.push_back(name);
                ArrayIndexStack.push_back(0);
                AddFeature("__size__", std::to_string(size));

                for (size_t i = 0; i < size; ++i)
                {
                    WriteValue("", *list[i]);
                }

                ArrayIndexStack.pop_back();
                if (!name.empty()) ScopePath.pop_back();
            }

        public:
            explicit IRSerializer(nemesis::HavokVersion version);

            IRGraph Extract(const nemesis::hkPackfile& packfile);

            void WriteFileHeader() override;
            void Serialize(const nemesis::hkPackfile& packfile) override;
            void Serialize(const nemesis::hkPackfileSection& section_data) override;
            void Serialize(const nemesis::hkRootLevelContainer& root) override;
            void Save(const std::filesystem::path& filepath) override;
            std::string RawData() const override;

            void WriteValue(const std::string& name, bool val) override;
            void WriteValue(const std::string& name, char val) override;
            void WriteValue(const std::string& name, unsigned char val) override;
            void WriteValue(const std::string& name, short val) override;
            void WriteValue(const std::string& name, unsigned short val) override;
            void WriteValue(const std::string& name, int val) override;
            void WriteValue(const std::string& name, unsigned int val) override;
            void WriteValue(const std::string& name, long val) override;
            void WriteValue(const std::string& name, unsigned long val) override;
            void WriteValue(const std::string& name, long long val) override;
            void WriteValue(const std::string& name, unsigned long long val) override;
            void WriteValue(const std::string& name, Float16 val) override;
            void WriteValue(const std::string& name, float val) override;
            void WriteValue(const std::string& name, double val) override;

            void WriteValue(const std::string& name, const std::string& val, bool terminate = false) override;
            void WriteValue(const std::string& name,
                            const std::string& val,
                            std::size_t size,
                            char padding = '\0') override;

            void WriteValue(const std::string& name, const nemesis::hkEventId& event_id) override;
            void WriteValue(const std::string& name, const nemesis::hkAttributeId& attr_id) override;
            void WriteValue(const std::string& name, const nemesis::hkVariableId& var_id) override;
            void WriteValue(const std::string& name, const nemesis::hkCharacterPropertyId& prop_id) override;

            void WriteValue(const std::string& name, const nemesis::hkCString& cstring) override;
            void WriteValue(const std::string& name, const nemesis::hkStringPtr& string_ptr) override;
            void WriteValue(const std::string& name, const nemesis::hkEnumBase& val) override;
            void WriteValue(const std::string& name, const nemesis::hkVector4& vec4) override;
            void WriteValue(const std::string& name, const nemesis::hkVector8& vec8) override;
            void WriteValue(const std::string& name, const nemesis::hkQuaternion& quaternion) override;
            void WriteValue(const std::string& name, const nemesis::hkQsTransform& qs_transform) override;
            void WriteValue(const std::string& name, const nemesis::hkUFloat8& ufloat8) override;
            void WriteValue(const std::string& name, const nemesis::hkLong& _long) override;
            void WriteValue(const std::string& name, const nemesis::hkUlong& ulong) override;
            void WriteValue(const std::string& name, const nemesis::hkHalf& half) override;
            void WriteValue(const std::string& name, const nemesis::hkTransform& transform) override;
            void WriteValue(const std::string& name, const nemesis::hkMatrix3& matrix3) override;
            void WriteValue(const std::string& name, const nemesis::hkMatrix4& matrix4) override;

            void WriteObject(const std::string& name, const nemesis::hkSmallArrayBase& array) override;
            void WriteObject(const std::string& name, const nemesis::hkArrayBase& array) override;
            void WriteObject(const std::string& name, const nemesis::hkRefVariant& ref_obj) override;
            void WriteObject(const std::string& name, const nemesis::HavokObject& havok_obj) override;
            void WriteObject(const std::string& name,
                             const nemesis::HavokObject* const* ptr_obj_ptr) override;

        protected:
            void WriteArrayValue(const std::string& name,
                                 const void* (&list)[],
                                 size_t size,
                                 size_t type_size) override;
            void WriteArrayValue(const std::string& name, const bool* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name, const char* (&list)[], size_t size) override;
            void
            WriteArrayValue(const std::string& name, const unsigned char* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name, const short* (&list)[], size_t size) override;
            void
            WriteArrayValue(const std::string& name, const unsigned short* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name, const int* (&list)[], size_t size) override;
            void
            WriteArrayValue(const std::string& name, const unsigned int* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name, const long* (&list)[], size_t size) override;
            void
            WriteArrayValue(const std::string& name, const unsigned long* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name, const long long* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const unsigned long long* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name, const Float16* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name, const float* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name, const double* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkCString* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkStringPtr* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkEnumBase* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkVector4* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkVector8* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkQuaternion* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkQsTransform* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkUFloat8* (&list)[],
                                 size_t size) override;
            void
            WriteArrayValue(const std::string& name, const nemesis::hkLong* (&list)[], size_t size) override;
            void
            WriteArrayValue(const std::string& name, const nemesis::hkUlong* (&list)[], size_t size) override;
            void
            WriteArrayValue(const std::string& name, const nemesis::hkHalf* (&list)[], size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkTransform* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkMatrix3* (&list)[],
                                 size_t size) override;
            void WriteArrayValue(const std::string& name,
                                 const nemesis::hkMatrix4* (&list)[],
                                 size_t size) override;

            void WriteArrayObject(const std::string& name,
                                  const nemesis::HavokObject* (&list)[],
                                  size_t size) override;
            void WriteArrayRefObject(const std::string& name,
                                     const nemesis::hkRefVariant* (&list)[],
                                     size_t size) override;
        };

        nemesis::HavokVersion Version;
        std::string ModCode;
        Vec<PatchFile> Patches;

        static UMap<const nemesis::HavokObject*, const nemesis::HavokObject*>
        MatchGraphs(const IRGraph& orig_graph, const IRGraph& mod_graph);

        static double ComputeNodeSimilarity(
            const IRNode& orig_node,
            const IRNode& mod_node,
            const UMap<const nemesis::HavokObject*, const nemesis::HavokObject*>& mod_to_orig);

        static VecStr SplitXmlLines(const std::string& xml);
        static bool IsNumElementsOnlyChange(const std::string& orig_line, const std::string& mod_line);

        std::string BuildNodePatch(const VecStr& orig_lines, const VecStr& mod_lines) const;

    public:
        DeltaSerializer(nemesis::HavokVersion version, std::string mod_code);

        void Serialize(const nemesis::hkPackfile& original, const nemesis::hkPackfile& modified);
        void Save(const std::filesystem::path& output_dir) const;
        void SaveToFile(const std::filesystem::path& output_file) const;

        const Vec<PatchFile>& GetPatches() const noexcept;
        nemesis::HavokVersion GetContentsVersion() const noexcept;
    };
}
