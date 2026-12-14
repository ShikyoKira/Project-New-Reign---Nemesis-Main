#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include "Utilities/Types.h"

namespace nemesis
{
    struct CacheEntry
    {
        std::chrono::system_clock::time_point CreateTime;
        std::string Data;
        VecStr AnimationOrder;
        uint64_t Crc32 = 0;
        bool IsDefault = false;
    };
}
