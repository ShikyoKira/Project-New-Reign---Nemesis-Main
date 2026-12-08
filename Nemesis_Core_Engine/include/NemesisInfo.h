#pragma once

#include <filesystem>
#include <mutex>

#include "Utilities/Algorithm.h"

#include "Enums/HavokVersion.h"
#include "Enums/PlatformType.h"

struct NemesisInfo
{
private:
    static NemesisInfo* instance;

    std::filesystem::path data_path;
    std::filesystem::path stage_path;
    std::filesystem::path exe_path;
    std::filesystem::path exe_dir_path;
    std::filesystem::path working_directory;

    bool is_async           = true;
    bool is_preload         = false;
    bool is_debug           = false;
    bool is_xml_output      = false;
    bool is_progress_active = false;
    bool is_json_output     = false;
    bool is_no_cache        = false;
    bool is_rebuild_cache   = false;

    nemesis::PlatformType out_platform = nemesis::PlatformType::WIN32;
    nemesis::HavokVersion out_version = nemesis::HavokVersion::HK_2010_2_0;


    static const std::filesystem::path& CanonizePath(const std::filesystem::path& path);

    static void PrintHelp(const std::filesystem::path& exe_path);

public:
    static int Setup(int argc, path_char* argv[], VecStr& mods);
    static std::string GetVersion();
    static nemesis::PlatformType OutputPlatform();
    static nemesis::PlatformType OutputPlatform(nemesis::PlatformType out_platform);
    static nemesis::HavokVersion OutputVersion();
    static nemesis::HavokVersion OutputVersion(nemesis::HavokVersion out_version);
    static const std::filesystem::path& ExePath();
    static const std::filesystem::path& ExePath(const std::filesystem::path& exe_path);
    static const std::filesystem::path& ExeDirectory();
    static const std::filesystem::path& WorkingDirectory();
    static const std::filesystem::path& WorkingDirectory(const std::filesystem::path& working_directory);
    static const std::filesystem::path& DataPath();
    static const std::filesystem::path& DataPath(const std::filesystem::path& stage_path);
    static const std::filesystem::path& StagePath();
    static const std::filesystem::path& StagePath(const std::filesystem::path& stage_path);
    static std::filesystem::path PatchOutputPath(const std::filesystem::path& filepath);
    static bool IsAsync();
    static bool IsPreload();
    static bool IsDebug();
    static bool IsXmlOutput();
    static bool IsXmlOutput(bool enabled);
    static bool IsProgressIndicatorActive();
    static bool IsJsonOutput();
    static bool IsJsonOutput(bool enabled);
    static bool IsNoCache();
    static bool IsNoCache(bool enabled);
    static bool IsRebuildCache();
    static bool IsRebuildCache(bool enabled);
};
