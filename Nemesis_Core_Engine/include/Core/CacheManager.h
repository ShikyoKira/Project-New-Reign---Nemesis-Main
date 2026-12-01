#pragma once

#include <filesystem>
#include <mutex>
#include <string>

#include "Utilities/Types.h"

#include "Core/CacheEntry.h"

namespace nemesis
{
    struct CacheManager
    {
    private:
        static nemesis::CacheManager Manager;

        UMap<std::string, SPtr<nemesis::CacheEntry>> Entries;
        std::mutex EntryMutex;
        bool Dirty = false;

    public:
        static SPtr<const nemesis::CacheEntry> AddEntry(const std::string& key,
                                                        const std::string& data,
                                                        bool is_default = false);

        static SPtr<const nemesis::CacheEntry> GetEntry(const std::string& key);

        static void Clear();

        static void SaveFile(const std::filesystem::path& filepath);
        static void LoadFile(const std::filesystem::path& filepath);
    };
}
