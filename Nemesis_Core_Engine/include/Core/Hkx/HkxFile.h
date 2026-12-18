#pragma once

#include "Core/CacheManager.h"
#include "Core/LineStream.h"
#include "Core/SubTemplateObject.h"

#include "Core/Template/TemplateObject.h"

#include "Core/Hkx/HkxPlatform.h"

#include "Enums/HavokVersion.h"
#include "Enums/PlatformType.h"

namespace nemesis
{
    struct HkxNode;
    struct SemanticManager;
    struct TemplateClass;

    struct HkxFile : public nemesis::NObject
    {
    protected:
        Map<std::string, nemesis::HkxNode*> NodeMap;

        nemesis::HkxNode* RootNode = nullptr;

        Map<std::string, UPtr<nemesis::ModObject>> NewNodes;
        UPtr<nemesis::CollectionObject> RegularNodes;

        Map<std::string, SPtr<nemesis::TemplateObject>> TemplateMap;

        USetStr ModInUsedList;
        UMap<std::string, SetStr> ModPatchFiles;
        mutable std::mutex ModInUsedListMutex;

        Vec<Pair<std::filesystem::path, const nemesis::TemplateClass*>> PendingTemplateNodes;
        Vec<Pair<std::string, std::filesystem::path>> PendingModNodePatches;
        Vec<Pair<std::string, std::filesystem::path>> PendingModBehaviorPatches;
        UMap<std::string, Vec<std::filesystem::path>> PendingModPatchMap;
        mutable bool IsParsed = true;
        mutable std::mutex ParseMutex;

        std::filesystem::path FilePath;
        std::filesystem::path TargetPath;
        std::filesystem::path CachedFilePath;
        std::filesystem::path RelativePath;

        mutable std::mutex NodeMutex;
        mutable std::mutex TemplateMutex;

        mutable Vec<std::future<void>> CompileFuture;
        mutable std::mutex CompileFutureMutex;

        DeqNstr CompileAllTemplates(nemesis::CompileState& state) const;
        DeqNstr CompileAllSubTemplates(nemesis::CompileState& state) const;

        void CompileToHkxSync(const std::string& hash,
                              const std::filesystem::path& hkx_path,
                              std::string&& contents,
                              nemesis::CompileState& state,
                              nemesis::PlatformType platform,
                              nemesis::HavokVersion version,
                              bool include_xml,
                              const DeqNstr* source_lines,
                              std::function<void()> callback,
                              bool is_default_cache    = false,
                              VecStr animation_order   = {}) const;

        virtual void PopulateFromDisk() const;
        void EnsureParsedAndPatched(const VecStr& selected_mods) const;

        void CopyFromCacheSync(const SPtr<const nemesis::CacheEntry>& entry,
                               const std::filesystem::path& output_path,
                               std::function<void()> callback = nullptr) const;

        bool IsUnmodified(nemesis::CompileState& state) const;
        std::string GetDefaultCacheKey(nemesis::PlatformType platform,
                                       nemesis::HavokVersion version) const;

        static std::string GetFileFingerprint(const std::filesystem::path& filepath);
        static std::string FlattenCompiledLines(const DeqNstr& lines);
        static const nemesis::Line* FindSourceLine(const DeqNstr& lines, size_t target_line) noexcept;

    public:
        virtual std::filesystem::path CompileFile(nemesis::CompileState& state,
                                                  nemesis::PlatformType platform,
                                                  nemesis::HavokVersion version,
                                                  bool include_xml) const;
        virtual void CompileFileAsXml(const std::filesystem::path& filepath,
                                      nemesis::CompileState& state) const;
        virtual void CompileFileAsHkx(const std::filesystem::path& filepath,
                                      nemesis::CompileState& state,
                                      nemesis::PlatformType platform,
                                      nemesis::HavokVersion version,
                                      bool include_xml) const;
        virtual std::filesystem::path ScheduleCompileFile(nemesis::CompileState& state,
                                                          nemesis::PlatformType platform,
                                                          nemesis::HavokVersion version,
                                                          bool include_xml) const;
        virtual void ScheduleCompileFileAs(const std::filesystem::path& filepath,
                                           nemesis::CompileState& state,
                                           nemesis::PlatformType platform,
                                           nemesis::HavokVersion version,
                                           bool include_xml,
                                           std::function<void()> callback) const;
        void ScheduleCompileFileAs(const std::filesystem::path& filepath,
                                   nemesis::CompileState& state,
                                   nemesis::PlatformType platform,
                                   nemesis::HavokVersion version,
                                   bool include_xml) const;
        void WaitForCompleteCompilation() const;

        void AddTemplate(const SPtr<nemesis::TemplateObject>& templt_obj);
        void AddPendingTemplateNode(const std::filesystem::path& templt_path,
                                    const nemesis::TemplateClass* templt_class);
        void AddPendingModNodePatch(const std::string& modcode, const std::filesystem::path& patch_path);
        void AddPendingModBehaviorPatch(const std::string& modcode, const std::filesystem::path& patch_path);
        bool IsFileParsed() const noexcept { return IsParsed; }

        void AddModNode(const std::string& modcode, const std::filesystem::path& patch_path = {});
        nemesis::HkxNode* AddModNode(const std::string& modcode, UPtr<nemesis::HkxNode>&& node);

        nemesis::HkxNode* GetNodeById(const std::string& node_id);
        const nemesis::HkxNode* GetNodeById(const std::string& node_id) const;

        const std::filesystem::path& GetFilePath() const noexcept;
        const std::filesystem::path& GetTargetPath() const noexcept;
        const std::filesystem::path& GetCachedFilePath() const noexcept;
        const std::filesystem::path& GetRelativePath() const noexcept;

        bool IsSameAsCached(nemesis::CompileState& state) const;

        virtual size_t GetSize() const;
        virtual std::string GetHash(nemesis::CompileState& state) const;

    protected:
        static bool TryGetValueInHkcString(const std::string& line, std::string& value);
    };
}
