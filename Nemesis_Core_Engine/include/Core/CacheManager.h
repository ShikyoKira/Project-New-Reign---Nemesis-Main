#pragma once

#include <filesystem>
#include <mutex>
#include <string>

#include "Utilities/Types.h"

#include "Core/CacheEntry.h"

namespace nemesis
{
    struct OutputFileState
    {
        uint64_t FileSize = 0;
        int64_t WriteTime = 0;
        uint64_t Crc32    = 0;
    };

    struct CacheManager
    {
    private:
        static nemesis::CacheManager Manager;

        UMap<std::string, SPtr<nemesis::CacheEntry>> Entries;
        UMap<std::string, OutputFileState> OutputStates;
        std::mutex EntryMutex;
        bool Dirty = false;

    public:
        static SPtr<const nemesis::CacheEntry> AddEntry(const std::string& key,
                                                        const std::string& data,
                                                        bool is_default         = false,
                                                        VecStr animation_order  = {});

        static SPtr<const nemesis::CacheEntry> GetEntry(const std::string& key);

        static bool IsOutputFileUpToDate(const std::filesystem::path& filepath,
                                         uint64_t expected_size,
                                         uint64_t expected_crc32);
        static void RecordOutputFile(const std::filesystem::path& filepath, uint64_t size, uint64_t crc32);

        static void Clear();

        static void SaveFile(const std::filesystem::path& filepath);
        static void LoadFile(const std::filesystem::path& filepath);
    };
}
