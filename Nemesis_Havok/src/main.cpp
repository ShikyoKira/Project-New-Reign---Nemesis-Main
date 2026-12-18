#include <algorithm>
#include <chrono>
#include <filesystem>
#include <functional>
#include <iostream>

#ifdef _WIN32
#include <windows.h>
#endif

#include "Serialize/PackfileDeserializer.h"
#include "Serialize/PackfileSerializer.h"

#include "Serialize/NemxSerializer.h"
#include "Serialize/XmlDeserializer.h"
#include "Serialize/XmlSerializer.h"

#include "Serialize/DeltaSerializer.h"

#include "Enums/HavokVersion.h"
#include "Utilities/Algorithm.h"

constexpr std::string_view version("1.0.0");

UMap<std::string, nemesis::PlatformType> PlatformMap = {{"win32", nemesis::PlatformType::WIN32},
                                                        {"amd64", nemesis::PlatformType::AMD64},
                                                        {"ps3", nemesis::PlatformType::PS3},
                                                        {"ps4", nemesis::PlatformType::PS4},
                                                        {"xb360", nemesis::PlatformType::XB360}};

template <typename Func>
void benchmark(Func&& func)
{
    auto start = std::chrono::high_resolution_clock::now();
    func();
    auto end      = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    std::cout << "Time taken: " << duration.count() << " milliseconds" << std::endl;
}

void print_help(const std::string& program_name)
{
    std::cout << "Nemesis Havok Compiler made by Shikyo Kira v" << version << "\n"
              << "This program will compile or decompile hkx file to/from xml file\n"
              << "Usage:\n"
              << "     " << std::filesystem::path(program_name).filename()
              << " -t:<output_type> -v:<version> [-split] <path_1> <path_2> [<path_3> <mod_code>]\n\n"
              << "Arguments:\n"
              << "     <output_type>   Output format: win32, amd64, xml, nemx, ps3, ps4, xb360, xpatch\n"
              << "     <version>       One of the supported versions\n"
              << "     -split          (xpatch only and optional) Output 1 .nemx file per node instead of 1 bundled file per behavior\n"
              << "     <path_1>        Path of the input file (or vanilla directory for batch xpatch)\n"
              << "     <path_2>        Path of the output file OR input file 2 (or mod directory for batch xpatch)\n"
              << "     <path_3>        Output directory for xpatch (required for xpatch)\n"
              << "     <mod_code>      Mod code for xpatch (required for xpatch)\n\n"
              << "Example:\n"
              << "     " << std::filesystem::path(program_name).filename()
              << " -t:win32 -v:hk_2010.2.0-r1 input.xml output.hkx\n\n"
              << "     " << std::filesystem::path(program_name).filename()
              << " -t:nemx -v:hk_2010.2.0-r1 input.hkx output.nemx\n\n"
              << "     " << std::filesystem::path(program_name).filename()
              << " -t:xpatch -v:hk_2010.2.0-r1 skeleton_A.hkx skeleton_B.xml output_dir abcde\n\n"
              << "     " << std::filesystem::path(program_name).filename()
              << " -t:xpatch -v:hk_2010.2.0-r1 vanilla_behaviors/ mod_behaviors/ out_mod/ abcde\n\n"
              << "Use --help to show this message.\n"
              << std::endl;
}

bool is_valid_output_type(const std::string& type)
{
    return PlatformMap.find(type) != PlatformMap.end() || type == "xml" || type == "nemx"
           || type == "xpatch";
}

std::string to_lower(std::string str)
{
    std::transform(str.begin(), str.end(), str.begin(), [](unsigned char ch) { return std::tolower(ch); });
    return str;
}

#ifdef _WIN32
int wmain(int argc, wchar_t* argv[])
{
    SetConsoleOutputCP(CP_UTF8);
    auto arg_to_utf8 = [](const wchar_t* arg) { return nemesis::to_utf8_string(std::filesystem::path(arg)); };
#else
int main(int argc, char* argv[])
{
    auto arg_to_utf8 = [](const char* arg) { return std::string(arg); };
#endif
    if (argc < 5 || to_lower(arg_to_utf8(argv[1])) == "--help")
    {
        print_help(arg_to_utf8(argv[0]));
        return 1;
    }

    std::string output_type, version;
    bool split_per_node = false;
    Vec<std::filesystem::path> positional_paths;
    VecStr positional_utf8;

    for (int i = 1; i < argc; i++)
    {
        std::string arg = arg_to_utf8(argv[i]);

        if (arg.find("-t:") == 0)
        {
            output_type = to_lower(arg.substr(3));
            continue;
        }

        if (arg.find("-v:") == 0)
        {
            version = to_lower(arg.substr(3));
            continue;
        }

        if (to_lower(arg) == "-split")
        {
            split_per_node = true;
            continue;
        }

        positional_paths.emplace_back(argv[i]);
        positional_utf8.emplace_back(std::move(arg));
    }

    if (positional_paths.size() < 2 || positional_paths.size() > 4)
    {
        print_help(arg_to_utf8(argv[0]));
        return 1;
    }

    std::filesystem::path path_a = positional_paths[0], path_b = positional_paths[1];

    try
    {
        if (output_type.empty() || !is_valid_output_type(output_type))
        {
            throw std::runtime_error(
                "Invalid output type. Only win32, amd64, ps3, ps4, xb360, xml, nemx and xpatch are supported");
        }

        nemesis::HavokVersion hk_ver;

        if (version.empty()) throw std::runtime_error("Invalid havok version");

        hk_ver = nemesis::GetEnumVersion(version);

        if (output_type == "xml")
        {
            benchmark(
                [path_a, path_b, hk_ver]()
                {
                    auto packfile = nemesis::hkPackfile::LoadFile(path_a);
                    nemesis::XmlSerializer xml_ser(hk_ver);
                    xml_ser.Serialize(packfile);
                    xml_ser.Save(path_b);
                });
        }
        else if (output_type == "nemx")
        {
            benchmark(
                [path_a, path_b, hk_ver]()
                {
                    auto packfile = nemesis::hkPackfile::LoadFile(path_a);
                    nemesis::NemxSerializer nemx_ser(hk_ver);
                    nemx_ser.Serialize(packfile);
                    nemx_ser.Save(path_b);
                });
        }
        else if (output_type == "xpatch")
        {
            if (positional_paths.size() < 4)
            {
                throw std::runtime_error(
                    "Missing <path_3> and <mod_code> arguments for xpatch output type");
            }

            std::filesystem::path target_dir = positional_paths[2];
            std::string mod_code             = positional_utf8[3];

            bool is_dir_a = std::filesystem::is_directory(path_a);
            bool is_dir_b = std::filesystem::is_directory(path_b);

            if (is_dir_a != is_dir_b)
            {
                throw std::runtime_error(
                    "Both <path_1> and <path_2> must be files or both must be directories for xpatch");
            }

            benchmark(
                [target_dir, path_a, path_b, hk_ver, mod_code, is_dir_a, split_per_node]()
                {
                    if (!is_dir_a)
                    {
                        auto packfile_a = nemesis::hkPackfile::LoadFile(path_a);
                        auto packfile_b = nemesis::hkPackfile::LoadFile(path_b);
                        nemesis::DeltaSerializer delta_ser(hk_ver, mod_code);
                        delta_ser.Serialize(packfile_a, packfile_b);

                        if (split_per_node)
                        {
                            delta_ser.Save(target_dir);
                            return;
                        }

                        if (to_lower(nemesis::to_utf8_string(target_dir.extension())) == ".nemx")
                        {
                            delta_ser.SaveToFile(target_dir);
                            return;
                        }

                        std::filesystem::path out_file = target_dir / path_a.filename();
                        out_file.replace_extension(".nemx");
                        delta_ser.SaveToFile(out_file);
                        return;
                    }

                    size_t patched_files   = 0;
                    size_t unchanged_files = 0;
                    size_t skipped_files   = 0;

                    for (const auto& entry : std::filesystem::recursive_directory_iterator(path_b))
                    {
                        if (!entry.is_regular_file()) continue;

                        const auto& mod_file = entry.path();
                        std::string ext      = to_lower(nemesis::to_utf8_string(mod_file.extension()));

                        if (ext != ".hkx" && ext != ".xml" && ext != ".nemx") continue;

                        auto rel       = std::filesystem::relative(mod_file, path_b);
                        auto orig_file = path_a / rel;

                        if (!std::filesystem::exists(orig_file))
                        {
                            bool found = false;

                            for (const char* candidate_ext : {".hkx", ".xml", ".nemx"})
                            {
                                if (ext == candidate_ext) continue;

                                auto alt_file = orig_file;
                                alt_file.replace_extension(candidate_ext);

                                if (std::filesystem::exists(alt_file))
                                {
                                    orig_file = std::move(alt_file);
                                    found     = true;
                                    break;
                                }
                            }

                            if (!found)
                            {
                                std::cout << "[SKIP] No matching original file for \""
                                          << nemesis::to_utf8_string(rel) << "\"" << std::endl;
                                ++skipped_files;
                                continue;
                            }
                        }

                        auto packfile_a = nemesis::hkPackfile::LoadFile(orig_file);
                        auto packfile_b = nemesis::hkPackfile::LoadFile(mod_file);
                        nemesis::DeltaSerializer delta_ser(hk_ver, mod_code);
                        delta_ser.Serialize(packfile_a, packfile_b);

                        if (delta_ser.GetPatches().empty())
                        {
                            ++unchanged_files;
                            continue;
                        }

                        if (split_per_node)
                        {
                            std::filesystem::path out_subdir = target_dir / rel;
                            out_subdir.replace_extension("");
                            delta_ser.Save(out_subdir);
                        }
                        else
                        {
                            std::filesystem::path out_file = target_dir / rel;
                            out_file.replace_extension(".nemx");
                            delta_ser.SaveToFile(out_file);
                        }
                        ++patched_files;
                    }

                    std::cout << "Batch xpatch complete: " << patched_files << " patched, " << unchanged_files
                              << " unchanged, " << skipped_files << " skipped." << std::endl;
                });
        }
        else
        {
            nemesis::PlatformType plt_type = PlatformMap[output_type];

            benchmark(
                [path_a, path_b, plt_type, hk_ver]()
                {
                    auto packfile = nemesis::hkPackfile::LoadFile(path_a);
                    nemesis::PackfileSerializer pf_ser(plt_type, hk_ver);
                    pf_ser.Serialize(packfile);
                    pf_ser.Save(path_b);
                });
        }

        exit(0);
    }
    catch (const std::exception& ex)
    {
        std::cout << ex.what() << std::endl;
        return -1;
    }

    return 0;
}
