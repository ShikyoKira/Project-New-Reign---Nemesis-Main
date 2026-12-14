#include "Core/ModRepository.h"

#include <iostream>

#include "Utilities/Algorithm.h"
#include "Utilities/Exception.h"
#include "Utilities/ThreadPool.h"

#include "Logger.h"

nemesis::ModRepository::ModRepository(const std::filesystem::path& mods_dir_path, bool lazy_hkx)
{
    Logger::LogKey("engine.processing_mods", "Processing Mod Objects...");

    if (!std::filesystem::exists(mods_dir_path)) return;

    nemesis::ThreadPool thread_pool;

    for (auto& entry : std::filesystem::directory_iterator(mods_dir_path))
    {
        if (!entry.is_directory()) continue;

        auto ini_path = entry.path() / "info.ini";

        if (!std::filesystem::exists(ini_path)) continue;

        auto& mod_cls
            = ModClassList.emplace_back(std::make_unique<nemesis::ModClass>(ini_path, thread_pool, lazy_hkx));
        mod_cls->FinalizeInitialization();
    }

    thread_pool.join_all();
}

Vec<const nemesis::ModClass*> nemesis::ModRepository::GetModClassList() const
{
    if (ModClassListCache) return *ModClassListCache;

    ModClassListCache = std::make_unique<Vec<const nemesis::ModClass*>>();

    for (auto& mod_class : ModClassList)
    {
        ModClassListCache->emplace_back(mod_class.get());
    }

    return *ModClassListCache;
}

VecStr nemesis::ModRepository::PatchSelectedMods(const VecStr& selected_mods) const
{
    VecStr mods;
    USetStr valid_mods;

    for (auto& mod_class : ModClassList)
    {
        auto& info     = mod_class->GetModInfo();
        auto& mod_code = info.GetModCode();
        valid_mods.insert(nemesis::to_lower_copy(mod_code));
    }

    for (auto& mod : selected_mods)
    {
        std::string mod_code = nemesis::to_lower_copy(mod);

        if (valid_mods.find(mod_code) == valid_mods.end())
        {
            throw nemesis::Exception(
                "engine.error_invalid_mod_code",
                "Invalid mod code '" + mod_code
                    + "' selected. Please check if you have installed the mod patch correctly",
                {mod_code});
        }

        auto idx_str = std::to_string(mods.size() + 1);
        Logger::LogKey("engine.active_mod", "Active Mod " + idx_str + ": " + mod_code, {idx_str, mod_code});
        mods.emplace_back(mod_code);
    }

    if (mods.empty())
    {
        Logger::LogKey("engine.no_active_mods", "No active mods detected");
    }

    return mods;
}
