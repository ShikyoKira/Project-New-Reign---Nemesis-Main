#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <sstream>

#include <Python.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "Logger.h"
#include "NemesisInfo.h"

#include "Core/CoreObject.h"
#include "Core/EngineContext.h"

#include "ExAnimation/ExAnimationRepository.h"

#include "Utilities/Crc32.h"
#include "Utilities/MD5.h"
#include "Utilities/OnScopeEnds.h"
#include "Utilities/ProgressMeter.h"
#include "Utilities/ThreadPool.h"

std::atomic_bool StopProcessFlag(false);

namespace sf = std::filesystem;

void log_compilation_result(const std::chrono::high_resolution_clock::time_point& start,
                            std::string check_sum)
{
    auto end      = std::chrono::high_resolution_clock::now();
    auto elapsed  = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    double secs   = static_cast<double>(elapsed.count()) / 1000.0;
    auto secs_str = std::to_string(secs);
    Logger::LogKey("engine.time_taken", "Time taken: " + secs_str + "s", {secs_str});
    Logger::LogKey("engine.checksum", "CheckSum: " + check_sum, {check_sum});

    if (!NemesisInfo::IsJsonOutput()) return;

    Logger::EmitJson({{"type", "result"}, {"elapsed_seconds", secs}, {"checksum", check_sum}});
}

std::string get_memorable_hash(const std::string& data)
{
    constexpr std::array<const char*, 21> first_adjectives
        = {"BIG",  "SMALL", "NEW",    "OLD",  "FAST", "SLOW", "GOOD", "BAD",   "DEEP", "HIGH", "LOW",
           "LONG", "SHORT", "BRIGHT", "DARK", "HOT",  "COLD", "WARM", "FRESH", "HARD", "SOFT"};
    constexpr std::array<const char*, 21> second_adjectives
        = {"RED",    "BLUE",   "GREEN", "YELLOW", "ORANGE", "BROWN", "PURPLE",
           "COPPER", "GOLDEN", "THIN",  "THICK",  "LOOSE",  "TIGHT", "STURDY",
           "BOUNCY", "DUSTY",  "HEAVY", "LIGHT",  "CLEAN",  "DIRTY", "FRAGILE"};
    constexpr std::array<const char*, 21> objects
        = {"PHONES",  "BUDS",  "COINS", "KEYS",    "CARS",    "SHOES",   "BUTTONS",
           "BOTTLES", "COINS", "HATS",  "EYES",    "BAGS",    "HANDS",   "RINGS",
           "BADGES",  "BALLS", "ROCKS", "WATCHES", "GLASSES", "WALLETS", "CUPS"};

    constexpr const char* salt = "d(3mN*3+H(9cE&>";
    std::string salted_md5     = nemesis::md5::hash_to_string(data + NemesisInfo::GetVersion() + salt);
    std::string checksum;

    checksum.append(std::to_string(std::stoi(salted_md5.substr(0, 4), nullptr, 16) % 98 + 2));
    checksum.push_back(' ');
    checksum.append(first_adjectives[std::stoi(salted_md5.substr(4, 2), nullptr, 16) % 21]);
    checksum.push_back(' ');
    checksum.append(second_adjectives[std::stoi(salted_md5.substr(6, 2), nullptr, 16) % 21]);
    checksum.push_back(' ');
    checksum.append(objects[std::stoi(salted_md5.substr(31, 2), nullptr, 16) % 21]);
    checksum.append(" & ");
    checksum.append(std::to_string(std::stoi(salted_md5.substr(12, 4), nullptr, 16) % 98 + 2));
    checksum.push_back(' ');
    checksum.append(first_adjectives[std::stoi(salted_md5.substr(16, 2), nullptr, 16) % 21]);
    checksum.push_back(' ');
    checksum.append(second_adjectives[std::stoi(salted_md5.substr(18, 2), nullptr, 16) % 21]);
    checksum.push_back(' ');
    checksum.append(objects[std::stoi(salted_md5.substr(25, 2), nullptr, 16) % 21]);
    return checksum;
}

void change_python_config_settings(std::function<PyStatus()> change_settings)
{
    PyStatus status = change_settings();

    if (!PyStatus_Exception(status)) return;

    std::string err_msg = status.err_msg ? status.err_msg : "Unknown Python configuration error";
    throw nemesis::Exception(
        "engine.error_python_init", "Failed to initialize Python environment: " + err_msg, {err_msg});
}

void init_python_environment(const std::filesystem::path& libs_dir)
{
    Logger::Log(LITERAL_PATH("Setting up python environment: ") + PATH_TO_STRING(libs_dir));

    std::wstring dir_path  = libs_dir.wstring();
    std::wstring site_path = (libs_dir / LITERAL_PATH("lib") / LITERAL_PATH("site-packages")).wstring();
    PyConfig config;
    PyConfig_InitPythonConfig(&config);
    nemesis::OnScopeEnds on_ends([&config]() { PyConfig_Clear(&config); });

    config.write_bytecode = 0;

#ifdef _WIN32
    change_python_config_settings([&config, &dir_path]()
                                  { return PyConfig_SetString(&config, &config.home, dir_path.c_str()); });
#else
    change_python_config_settings(
        [&config, &libs_dir]()
        { return PyConfig_SetBytesString(&config, &config.home, libs_dir.string().c_str()); });
#endif

    change_python_config_settings(
        [&config, &site_path]()
        { return PyWideStringList_Append(&config.module_search_paths, site_path.c_str()); });

    change_python_config_settings([&config]() { return Py_InitializeFromConfig(&config); });
}

void run_python_scripts(const std::filesystem::path& libs_dir, const std::filesystem::path& dir_path)
{
    Logger::Log(LITERAL_PATH("Scanning for Python Scripts: ") + PATH_TO_STRING(dir_path));

    if (!std::filesystem::exists(dir_path)) return;

    for (auto entry : std::filesystem::directory_iterator(dir_path))
    {
        auto path = entry.path();

        if (entry.is_directory()) continue;

        if (!nemesis::iequals(PATH_TO_STRING(path.extension()), LITERAL_PATH(".py"))) continue;

        auto path_s = nemesis::to_utf8_string(path);

        try
        {
            FILE* py_file = nullptr;
#if _WIN32
            _wfopen_s(&py_file, path.wstring().c_str(), L"r");
#else
            py_file = fopen(path.string().c_str(), "r");
#endif

            if (!py_file) continue;

            nemesis::OnScopeEnds close_file([py_file]() { fclose(py_file); });

            auto filename_s = nemesis::to_utf8_string(path.filename());
            Logger::LogKey("engine.executing_python", "Executing Python Script: " + filename_s, {filename_s});

            init_python_environment(libs_dir);
            nemesis::OnScopeEnds finalize_py([]() { Py_Finalize(); });

            PyRun_SimpleFile(py_file, filename_s.c_str());

            Logger::Log(LITERAL_PATH("Executed Python Script: ") + PATH_TO_STRING(path.filename()));
        }
        catch (const std::exception& ex)
        {
            std::string ex_msg = ex.what();
            throw nemesis::Exception("engine.error_python_exec",
                                     "Exception occurred when executing a python script (File: " + path_s
                                         + ", Message: " + ex_msg + ")",
                                     {path_s, ex_msg});
        }
    }
}

#if _WIN32
BOOL WINAPI console_ctrl_handler(DWORD ctrl_type)
{
    switch (ctrl_type)
    {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
            StopProcessFlag = true;
            return TRUE;
        default:
            return FALSE;
    }
}

int wmain(int argc, wchar_t* argv[])
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
#else
void signal_handler(int)
{
    StopProcessFlag = true;
}

int main(int argc, char* argv[])
{
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);
#endif

    try
    {
        VecStr mods;
        int rst = NemesisInfo::Setup(argc, argv, mods);

        if (rst < 1) return rst;

        auto start = std::chrono::high_resolution_clock::now();
        std::future<void> cache_future, preload_task;

        if (NemesisInfo::IsPreload())
        {
            preload_task = std::async(
                std::launch::deferred,
                [&mods, &start]()
                {
                    std::string mod_code;
                    std::string mod_code_cmd;

                    if (NemesisInfo::IsJsonOutput())
                    {
                        Logger::EmitJson({{"type", "ready"}});
                    }
                    else
                    {
                        std::cout << "Mod Codes: " << std::flush;
                    }

                    auto wait_for = std::chrono::high_resolution_clock::now();
                    std::getline(std::cin, mod_code_cmd);
                    auto wait_until = std::chrono::high_resolution_clock::now();

                    for (auto& ch : mod_code_cmd)
                    {
                        switch (ch)
                        {
                            case '\n':
                            case '\r':
                                break;
                            default:
                            {
                                mod_code.push_back(ch);
                                break;
                            }
                        }
                    }

                    std::istringstream ss(mod_code);
                    mods.clear();

                    while (std::getline(ss, mod_code, ' '))
                    {
                        if (mod_code.empty()) continue;

                        mods.emplace_back(mod_code);
                    }

                    if (!mods.empty() && nemesis::is_only_number(mods.back()))
                    {
                        std::chrono::milliseconds duration_from_ticks(std::stoll(mods.back()));
                        start = std::chrono::high_resolution_clock::time_point() + duration_from_ticks;
                        mods.pop_back();
                    }
                    else
                    {
                        auto elapsed
                            = std::chrono::duration_cast<std::chrono::milliseconds>(wait_until - wait_for);
                        start += elapsed;
                    }
                });
        }

        std::filesystem::path exe_dir     = NemesisInfo::ExeDirectory();
        std::filesystem::path data_dir    = NemesisInfo::DataPath();
        std::filesystem::path scripts_dir = exe_dir / LITERAL_PATH("scripts");

        nemesis::ProgressMeter progress_meter(
            120,
            NemesisInfo::IsProgressIndicatorActive()
                ? [](unsigned int step, unsigned int max)
                {
                    if (StopProcessFlag) return;

                    if (NemesisInfo::IsJsonOutput())
                    {
                        Logger::EmitJson({{"type", "progress"}, {"step", step}, {"max", max}});
                        return;
                    }
                    
                        std::cout << "\x1b[999P" << step << " / " << max << "\x1b[999E" << std::endl;
                }
                : [](unsigned int step, unsigned int max) {});

        auto emit_blank_line = []()
        {
            if (NemesisInfo::IsJsonOutput()) return;

            std::cout << "\n" << std::endl;
        };

        nemesis::EngineContext context;

        run_python_scripts(scripts_dir, scripts_dir / LITERAL_PATH("start"));

        if (!NemesisInfo::IsNoCache() && !NemesisInfo::IsRebuildCache())
        {
            cache_future = std::async(
                []() { nemesis::CacheManager::LoadFile(NemesisInfo::ExeDirectory() / "nemesis.cache"); });
        }

        progress_meter.ProgressUp(10);
        emit_blank_line();

        context.LoadRepositories(exe_dir, data_dir, NemesisInfo::IsAsync(), progress_meter);
        emit_blank_line();

        context.PatchAllMods(progress_meter);
        emit_blank_line();

        if (preload_task.valid())
        {
            preload_task.get();
        }

        mods = context.ApplySelectedMods(mods, progress_meter);
        context.FinalizePreCompile();

        int cur_step            = 0;
        constexpr int step_size = 20;
        std::mutex step_mtx;

        if (cache_future.valid()) cache_future.get();

        auto check_sum = context.Compile(mods,
                                         [&progress_meter, &cur_step, &step_mtx](int step, int max)
                                         {
                                             std::scoped_lock<std::mutex> lock(step_mtx);
                                             int new_step = static_cast<double>(step) / max * step_size;

                                             if (new_step > cur_step)
                                             {
                                                 progress_meter.ProgressUp(new_step - cur_step);
                                                 cur_step = new_step;
                                             }
                                         });

        emit_blank_line();

        run_python_scripts(scripts_dir, scripts_dir / LITERAL_PATH("end"));

        emit_blank_line();

        if (!NemesisInfo::IsNoCache())
        {
            nemesis::CacheManager::SaveFile(NemesisInfo::ExeDirectory() / "nemesis.cache");
        }

        auto rehash = get_memorable_hash(std::to_string(check_sum));

        progress_meter.Complete();
        log_compilation_result(start, rehash);

        // All outputs and caches are flushed; skip tearing down massive repository graphs on CLI exit
        std::cout.flush();
        std::cerr.flush();
        std::_Exit(0);
    }
    catch (const nemesis::ThreadPool::ThreadException&)
    {
        std::cout.flush();
        std::cerr.flush();
        std::_Exit(1);
    }
    catch (const nemesis::Exception& ex)
    {
        StopProcessFlag = true;
        auto err_str    = std::string("[ERROR] ") + ex.what();

        if (!NemesisInfo::IsJsonOutput())
        {
            std::cout << std::endl;
        }

        if (ex.HasKey())
        {
            Logger::LogKey(ex.GetKey(), err_str, ex.GetArgs());
        }
        else
        {
            Logger::Log(err_str, true);
        }

        if (!NemesisInfo::IsJsonOutput())
        {
            std::cout << std::endl;
        }

        std::cout.flush();
        std::cerr.flush();
        std::_Exit(1);
    }
    catch (const std::exception& ex)
    {
        StopProcessFlag = true;

        if (!NemesisInfo::IsJsonOutput())
        {
            std::cout << std::endl;
        }

        Logger::Log(std::string("[ERROR] ") + ex.what(), true);

        if (!NemesisInfo::IsJsonOutput())
        {
            std::cout << std::endl;
        }

        std::cout.flush();
        std::cerr.flush();
        std::_Exit(1);
    }
    catch (...)
    {
        StopProcessFlag = true;

        if (!NemesisInfo::IsJsonOutput())
        {
            std::cout << std::endl;
        }

        Logger::LogKey("engine.error_unknown", "[ERROR] Unknown exception captured");

        if (!NemesisInfo::IsJsonOutput())
        {
            std::cout << std::endl;
        }

        std::cout.flush();
        std::cerr.flush();
        std::_Exit(1);
    }
}
