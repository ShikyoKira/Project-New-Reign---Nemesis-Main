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
              << "This program will compile or decompile hkx file to/from xml file"
              << "Usage:\n"
              << "     " << std::filesystem::path(program_name).filename()
              << " -t:<output_type> -v:<version> [-o:<output_dir>] <path_1> <path_2> [<mod_code>]\n\n"
              << "Arguments:\n"
              << "     <output_type>   Output format: win32, amd64, xml, ps3, ps4, xb360, xpatch\n"
              << "     <version>       One of the supported versions\n"
              << "     -o:<output_dir> Optional output directory for xpatch (default: <exe_dir>/<mod_code>)\n"
              << "     <path_1>        Path of the input file\n"
              << "     <path_2>        Path of the output file to OR path of the input file 2 for patch\n"
              << "     <mod_code>      Mod code for patch (not required for non-patch)\n\n"
              << "Example:\n"
              << "     " << std::filesystem::path(program_name).filename()
              << " -t:win32 -v:hk_2010.2.0-r1 input.xml output.hkx\n\n"
              << "     " << std::filesystem::path(program_name).filename()
              << " -t:xpatch -v:hk_2010.2.0-r1 skeleton_A.hkx skeleton_B.xml abcde\n\n"
              << "Use --help to show this message.\n"
              << std::endl;
}

bool is_valid_output_type(const std::string& type)
{
    return PlatformMap.find(type) != PlatformMap.end() || type == "xml" || type == "xpatch";
}

std::string to_lower(std::string str)
{
    std::transform(str.begin(), str.end(), str.begin(), [](unsigned char ch) { return std::tolower(ch); });
    return str;
}

std::filesystem::path get_exe_directory(const std::filesystem::path& argv0)
{
#ifdef _WIN32
    std::wstring buf(MAX_PATH, L'\0');

    while (true)
    {
        DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));

        if (len == 0) break;

        if (len < buf.size())
        {
            buf.resize(len);
            return std::filesystem::path(buf).parent_path();
        }

        buf.resize(buf.size() * 2);
    }
#endif

    std::error_code ec;
    auto resolved = std::filesystem::weakly_canonical(argv0, ec);
    return ec ? argv0.parent_path() : resolved.parent_path();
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
    std::filesystem::path output_dir;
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

        if (arg.find("-o:") == 0)
        {
#ifdef _WIN32
            output_dir = std::filesystem::path(std::wstring(argv[i]).substr(3));
#else
            output_dir = std::filesystem::path(arg.substr(3));
#endif
            continue;
        }

        positional_paths.emplace_back(argv[i]);
        positional_utf8.emplace_back(std::move(arg));
    }

    if (positional_paths.size() < 2 || positional_paths.size() > 3)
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
                "Invalid output type. Only win32, amd64, ps3, ps4, xb360, xml and xpatch are supported");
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
        else if (output_type == "xpatch")
        {
            if (positional_utf8.size() < 3)
            {
                throw std::runtime_error("Missing <mod_code> argument for xpatch output type");
            }

            std::string mod_code = positional_utf8[2];
            std::filesystem::path target_dir
                = output_dir.empty() ? (get_exe_directory(argv[0]) / mod_code) : output_dir;

            benchmark(
                [target_dir, path_a, path_b, hk_ver, mod_code]()
                {
                    auto packfile_a = nemesis::hkPackfile::LoadFile(path_a);
                    auto packfile_b = nemesis::hkPackfile::LoadFile(path_b);
                    nemesis::DeltaSerializer delta_ser(hk_ver, mod_code);
                    delta_ser.Serialize(packfile_a, packfile_b);
                    delta_ser.Save(target_dir);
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
