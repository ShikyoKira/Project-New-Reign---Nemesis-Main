#include <iostream>
#include <thread>

#include "NemesisInfo.h"

#include "Core/EngineContext.h"

nemesis::EngineContext::~EngineContext()
{
    Reset();
}

void nemesis::EngineContext::Reset()
{
    if (ExAnimFuture.valid())
    {
        try
        {
            ExAnimFuture.wait();
        }
        catch (...)
        {
        }
    }

    CompilationMgr.reset();
    AnimRequestRepo.reset();
    TemplateRepo.reset();
    ObjectRepo.reset();
    ModRepo.reset();
    AlterAnimRepo.reset();
    ExAnimRepo.reset();
}

void nemesis::EngineContext::LoadRepositories(const std::filesystem::path& exe_dir,
                                              const std::filesystem::path& data_dir,
                                              bool async,
                                              nemesis::ProgressMeter& progress_meter)
{
    if (async)
    {
        ExAnimFuture = std::async(std::launch::async,
                                  [data_dir, &progress_meter]
                                  {
                                      auto ptr = std::make_unique<nemesis::ExAnimationRepository>(
                                          data_dir / LITERAL_PATH("meshes"));
                                      progress_meter.ProgressUp(10);
                                      return ptr;
                                  });

        auto repo_future = std::async(std::launch::async,
                                      [data_dir, &progress_meter]
                                      {
                                          auto ptr = std::make_unique<nemesis::NObjectRepository>(data_dir, true);
                                          progress_meter.ProgressUp(10);
                                          return ptr;
                                      });

        auto aa_repo_future = std::async(std::launch::async,
                                         [exe_dir, &progress_meter]
                                         {
                                             auto ptr = std::make_unique<nemesis::AlterAnimRepository>(
                                                 exe_dir / LITERAL_PATH("alternate_animations")
                                                 / LITERAL_PATH("AlternateAnimations.json"));
                                             progress_meter.ProgressUp(10);
                                             return ptr;
                                         });

        auto mod_repo_future = std::async(std::launch::async,
                                          [exe_dir, &progress_meter]
                                          {
                                              auto ptr = std::make_unique<nemesis::ModRepository>(
                                                  exe_dir / LITERAL_PATH("mods"), true);
                                              progress_meter.ProgressUp(10);
                                              return ptr;
                                          });

        ObjectRepo = repo_future.get();

        auto templt_repo_future = std::async(std::launch::async,
                                             [exe_dir, this, &progress_meter]
                                             {
                                                 auto ptr = std::make_unique<nemesis::TemplateRepository>(
                                                     exe_dir / LITERAL_PATH("behavior_templates"), *ObjectRepo);
                                                 progress_meter.ProgressUp(10);
                                                 return ptr;
                                             });

        TemplateRepo  = templt_repo_future.get();
        AlterAnimRepo = aa_repo_future.get();

        auto anim_repo_future = std::async(std::launch::async,
                                           [data_dir, this, &progress_meter]
                                           {
                                               auto ptr = std::make_unique<nemesis::AnimationRequestRepository>(
                                                   data_dir, *TemplateRepo, *AlterAnimRepo);
                                               progress_meter.ProgressUp(10);
                                               return ptr;
                                           });

        ModRepo         = mod_repo_future.get();
        AnimRequestRepo = anim_repo_future.get();
    }
    else
    {
        ExAnimRepo = std::make_unique<nemesis::ExAnimationRepository>(data_dir / LITERAL_PATH("meshes"));
        progress_meter.ProgressUp(10);

        ObjectRepo = std::make_unique<nemesis::NObjectRepository>(data_dir, true);
        progress_meter.ProgressUp(10);

        AlterAnimRepo = std::make_unique<nemesis::AlterAnimRepository>(
            exe_dir / LITERAL_PATH("alternate_animations") / LITERAL_PATH("AlternateAnimations.json"));
        progress_meter.ProgressUp(10);

        ModRepo = std::make_unique<nemesis::ModRepository>(exe_dir / LITERAL_PATH("mods"), true);
        progress_meter.ProgressUp(10);

        TemplateRepo = std::make_unique<nemesis::TemplateRepository>(
            exe_dir / LITERAL_PATH("behavior_templates"), *ObjectRepo);
        progress_meter.ProgressUp(10);

        AnimRequestRepo
            = std::make_unique<nemesis::AnimationRequestRepository>(data_dir, *TemplateRepo, *AlterAnimRepo);
        progress_meter.ProgressUp(10);
    }
}

void nemesis::EngineContext::PatchAllMods(nemesis::ProgressMeter& progress_meter)
{
    ObjectRepo->Patch(*ModRepo);
    progress_meter.ProgressUp(10);
}

VecStr nemesis::EngineContext::ApplySelectedMods(const VecStr& selected_mods,
                                                 nemesis::ProgressMeter& progress_meter)
{
    VecStr active_mods = ModRepo->PatchSelectedMods(selected_mods);
    // Required to make sure the console output is flushed and captured correctly
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    progress_meter.ProgressUp(10);
    return active_mods;
}

void nemesis::EngineContext::FinalizePreCompile()
{
    if (ExAnimFuture.valid())
    {
        ExAnimRepo = ExAnimFuture.get();
    }

    if (!NemesisInfo::IsJsonOutput())
    {
        std::cout << "\n" << std::endl;
    }

    ExAnimRepo->OutputExAnimationInfo();
}

size_t nemesis::EngineContext::Compile(const VecStr& active_mods,
                                       std::function<void(int, int)> progress_callback)
{
    CompilationMgr = std::make_unique<nemesis::CompilationManager>(
        active_mods, *AlterAnimRepo, *AnimRequestRepo, *TemplateRepo, *ExAnimRepo);
    ObjectRepo->Compile(*CompilationMgr, std::move(progress_callback));
    return CompilationMgr->GetFullCheckSum();
}
