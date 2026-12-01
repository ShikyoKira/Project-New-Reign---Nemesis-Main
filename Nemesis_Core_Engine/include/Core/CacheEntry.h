#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>

namespace nemesis
{
    struct CacheEntry
    {
        std::chrono::system_clock::time_point CreateTime;
        std::filesystem::path FilePath;
        uint64_t Size   = 0;
        uint64_t Crc32  = 0;
        bool IsDefault  = false;
    };
}
