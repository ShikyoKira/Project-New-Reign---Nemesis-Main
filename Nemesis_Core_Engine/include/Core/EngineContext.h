#pragma once

#include <filesystem>
#include <functional>
#include <future>

#include "AlternateAnimation/AlterAnimRepository.h"

#include "Core/AnimationRequestRepository.h"
#include "Core/CompilationManager.h"
#include "Core/ModRepository.h"
#include "Core/NObjectRepository.h"
#include "Core/Template/TemplateRepository.h"

#include "ExAnimation/ExAnimationRepository.h"

#include "Utilities/ProgressMeter.h"
#include "Utilities/Types.h"

namespace nemesis
{
    struct EngineContext
    {
    private:
        // Declared in dependency order so RAII destruction tears down dependents first.
        UPtr<nemesis::ExAnimationRepository> ExAnimRepo;
        UPtr<nemesis::AlterAnimRepository> AlterAnimRepo;
        UPtr<nemesis::ModRepository> ModRepo;
        UPtr<nemesis::NObjectRepository> ObjectRepo;
        UPtr<nemesis::TemplateRepository> TemplateRepo;
        UPtr<nemesis::AnimationRequestRepository> AnimRequestRepo;
        UPtr<nemesis::CompilationManager> CompilationMgr;

        std::future<UPtr<nemesis::ExAnimationRepository>> ExAnimFuture;

    public:
        EngineContext() = default;
        ~EngineContext();

        EngineContext(const EngineContext&)            = delete;
        EngineContext& operator=(const EngineContext&) = delete;
        EngineContext(EngineContext&&)                 = default;
        EngineContext& operator=(EngineContext&&)      = default;

        void LoadRepositories(const std::filesystem::path& exe_dir,
                              const std::filesystem::path& data_dir,
                              bool async,
                              nemesis::ProgressMeter& progress_meter);

        void PatchAllMods(nemesis::ProgressMeter& progress_meter);

        VecStr ApplySelectedMods(const VecStr& selected_mods, nemesis::ProgressMeter& progress_meter);

        void FinalizePreCompile();

        size_t Compile(const VecStr& active_mods, std::function<void(int, int)> progress_callback);

        void Reset();

        nemesis::NObjectRepository* GetObjectRepository() noexcept { return ObjectRepo.get(); }
        nemesis::ModRepository* GetModRepository() noexcept { return ModRepo.get(); }
        nemesis::CompilationManager* GetCompilationManager() noexcept { return CompilationMgr.get(); }
    };
}
