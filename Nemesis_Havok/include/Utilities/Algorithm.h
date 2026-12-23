#pragma once

#include <filesystem>

#include "Utilities/Types.h"

namespace nemesis
{
    inline std::string to_utf8_string(const std::filesystem::path& path)
    {
#if _WIN32
        auto path_u8 = path.generic_u8string();
        return std::string(path_u8.begin(), path_u8.end());
#else
        return path.generic_string();
#endif
    }

    inline std::filesystem::path from_utf8_string(const std::string& utf8_str)
    {
#if _WIN32
        return std::filesystem::path(
            std::u8string_view(reinterpret_cast<const char8_t*>(utf8_str.data()), utf8_str.size()));
#else
        return std::filesystem::path(utf8_str);
#endif
    }

    inline std::wstring to_utf8_wstring(const std::filesystem::path& path)
    {
        return path.generic_wstring();
    }
}

#if _WIN32
#define PATH_TO_STRING(PATH) (PATH).generic_wstring()
#define LITERAL_PATH(PATH) (L##PATH)

using path_char   = wchar_t;
using path_string = std::wstring;
#else
#define PATH_TO_STRING(PATH) (PATH).generic_string()
#define LITERAL_PATH(PATH) (PATH)

using path_char   = char;
using path_string = std::string;
#endif
