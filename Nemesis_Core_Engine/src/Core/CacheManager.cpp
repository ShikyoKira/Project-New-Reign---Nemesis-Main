#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "Core/CacheManager.h"

#include "Utilities/Sha256.h"

#include "NemesisInfo.h"

namespace
{
    constexpr char kCacheMagic[8]      = {'N', 'E', 'M', 'C', 'A', 'C', 'H', 'E'};
    constexpr size_t kMaxCacheBytes    = 256ull * 1024ull * 1024ull; // 256 MiB LRU cap
    constexpr uint32_t kMaxKeyLength   = 1024;
    constexpr uint64_t kMaxEntryLength = 128ull * 1024ull * 1024ull; // 128 MiB sanity cap per entry
}

nemesis::CacheManager nemesis::CacheManager::Manager;

void nemesis::CacheManager::AddEntry(const std::string& checksum, const std::string& data)
{
    auto entry        = std::make_shared<nemesis::CacheEntry>();
    entry->CreateTime = std::chrono::system_clock::now();
    entry->Data       = data;

    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries[checksum] = std::move(entry);
}

SPtr<const nemesis::CacheEntry> nemesis::CacheManager::GetEntry(const std::string& checksum)
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    auto itr = Manager.Entries.find(checksum);

    if (itr == Manager.Entries.end() || !itr->second) return nullptr;

    itr->second->CreateTime = std::chrono::system_clock::now();
    return itr->second;
}

void nemesis::CacheManager::Clear()
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries.clear();
}

void nemesis::CacheManager::SaveFile(const std::filesystem::path& filepath)
{
    std::vector<std::pair<std::string, SPtr<const nemesis::CacheEntry>>> snapshot;
    {
        std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
        snapshot.reserve(Manager.Entries.size());

        for (const auto& [key, entry] : Manager.Entries)
        {
            if (!entry || key.empty() || key.size() > kMaxKeyLength) continue;
            snapshot.emplace_back(key, entry);
        }
    }

    // Keep most-recently-used entries first so older entries are evicted if the cache exceeds kMaxCacheBytes
    std::sort(snapshot.begin(),
              snapshot.end(),
              [](const auto& a, const auto& b) { return a.second->CreateTime > b.second->CreateTime; });

    if (filepath.has_parent_path())
    {
        std::error_code ec;
        std::filesystem::create_directories(filepath.parent_path(), ec);
    }

    std::filesystem::path temp_path = filepath;
    temp_path += ".tmp";

    {
        std::ofstream ofs(temp_path, std::ios::binary | std::ios::trunc);

        if (!ofs) throw std::runtime_error("Cannot open cache file for writing");

        ofs.write(kCacheMagic, sizeof(kCacheMagic));

        size_t total_written = 0;

        for (const auto& [key, entry] : snapshot)
        {
            const uint64_t data_len = static_cast<uint64_t>(entry->Data.size());

            if (total_written > 0 && total_written + data_len > kMaxCacheBytes) break;

            const int64_t ns
                = std::chrono::duration_cast<std::chrono::nanoseconds>(entry->CreateTime.time_since_epoch())
                      .count();
            const uint32_t key_len = static_cast<uint32_t>(key.size());

            ofs.write(reinterpret_cast<const char*>(&ns), sizeof(ns));
            ofs.write(reinterpret_cast<const char*>(&key_len), sizeof(key_len));
            ofs.write(key.data(), key_len);
            ofs.write(reinterpret_cast<const char*>(&data_len), sizeof(data_len));
            ofs.write(entry->Data.data(), data_len);

            if (!ofs)
            {
                ofs.close();
                std::error_code rm_ec;
                std::filesystem::remove(temp_path, rm_ec);
                throw std::runtime_error("Failed while writing cache file");
            }

            total_written += data_len;
        }
    }

    std::error_code ec;
    std::filesystem::rename(temp_path, filepath, ec);

    if (ec)
    {
        // Windows rename can fail if target exists on older filesystems; fall back to remove + rename
        std::filesystem::remove(filepath, ec);
        ec.clear();
        std::filesystem::rename(temp_path, filepath, ec);

        if (ec)
        {
            std::error_code rm_ec;
            std::filesystem::remove(temp_path, rm_ec);
            throw std::runtime_error("Failed to finalize cache file: " + ec.message());
        }
    }
}

void nemesis::CacheManager::LoadFile(const std::filesystem::path& filepath)
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries.clear();

    if (!std::filesystem::exists(filepath)) return;

    std::ifstream ifs(filepath, std::ios::binary);

    if (!ifs) return;

    char magic[sizeof(kCacheMagic)] = {};
    ifs.read(magic, sizeof(magic));

    if (!ifs || std::memcmp(magic, kCacheMagic, sizeof(kCacheMagic)) != 0)
    {
        // Unrecognized or legacy cache format — start fresh rather than serving stale/corrupted data
        return;
    }

    while (ifs.peek() != EOF)
    {
        int64_t ns        = 0;
        uint32_t key_len  = 0;
        uint64_t data_len = 0;

        ifs.read(reinterpret_cast<char*>(&ns), sizeof(ns));
        if (!ifs) break;

        ifs.read(reinterpret_cast<char*>(&key_len), sizeof(key_len));
        if (!ifs || key_len == 0 || key_len > kMaxKeyLength) break;

        std::string checksum(key_len, '\0');
        ifs.read(checksum.data(), key_len);
        if (!ifs) break;

        ifs.read(reinterpret_cast<char*>(&data_len), sizeof(data_len));
        if (!ifs || data_len > kMaxEntryLength) break;

        std::string data(data_len, '\0');
        if (data_len > 0)
        {
            ifs.read(data.data(), data_len);
            if (!ifs) break;
        }

        auto entry = std::make_shared<nemesis::CacheEntry>();
        entry->CreateTime
            = std::chrono::system_clock::time_point(
                  std::chrono::duration_cast<std::chrono::system_clock::duration>(
                      std::chrono::nanoseconds(ns)));
        entry->Data = std::move(data);

        Manager.Entries[std::move(checksum)] = std::move(entry);
    }
}
