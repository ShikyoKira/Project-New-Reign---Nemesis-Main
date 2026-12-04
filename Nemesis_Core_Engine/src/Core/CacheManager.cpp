#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

#include "Core/CacheManager.h"

#include "Utilities/Crc32.h"

namespace
{
    constexpr char kCacheMagic[8]      = {'N', 'E', 'M', 'C', 'A', 'C', 'H', 'E'};
    constexpr uint8_t kCacheVersion    = 3;
    constexpr size_t kMaxCacheBytes    = 256ull * 1024ull * 1024ull; // 256 MiB LRU cap for modded entries
    constexpr uint32_t kMaxKeyLength   = 1024;
    constexpr uint64_t kMaxEntryLength = 128ull * 1024ull * 1024ull;
}

nemesis::CacheManager nemesis::CacheManager::Manager;

SPtr<const nemesis::CacheEntry> nemesis::CacheManager::AddEntry(const std::string& key,
                                                                const std::string& data,
                                                                bool is_default)
{
    static nemesis::CRC32 crc32;
    auto entry        = std::make_shared<nemesis::CacheEntry>();
    entry->CreateTime = std::chrono::system_clock::now();
    entry->Data       = data;
    entry->Crc32      = static_cast<uint64_t>(crc32.FullCRC(data));
    entry->IsDefault  = is_default;

    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries[key] = entry;
    Manager.Dirty        = true;
    return entry;
}

SPtr<const nemesis::CacheEntry> nemesis::CacheManager::GetEntry(const std::string& key)
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    auto itr = Manager.Entries.find(key);

    if (itr == Manager.Entries.end() || !itr->second) return nullptr;

    itr->second->CreateTime = std::chrono::system_clock::now();
    return itr->second;
}

void nemesis::CacheManager::Clear()
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries.clear();
    Manager.Dirty = false;
}

void nemesis::CacheManager::SaveFile(const std::filesystem::path& filepath)
{
    std::vector<std::pair<std::string, SPtr<const nemesis::CacheEntry>>> default_entries;
    std::vector<std::pair<std::string, SPtr<const nemesis::CacheEntry>>> modded_entries;
    {
        std::scoped_lock<std::mutex> lock(Manager.EntryMutex);

        if (!Manager.Dirty && std::filesystem::exists(filepath)) return;

        for (const auto& [key, entry] : Manager.Entries)
        {
            if (!entry || key.empty() || key.size() > kMaxKeyLength) continue;

            if (entry->IsDefault)
            {
                default_entries.emplace_back(key, entry);
            }
            else
            {
                modded_entries.emplace_back(key, entry);
            }
        }
    }

    // Keep most-recently-used modded entries first so older ones are evicted past kMaxCacheBytes
    std::sort(modded_entries.begin(),
              modded_entries.end(),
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
        ofs.write(reinterpret_cast<const char*>(&kCacheVersion), sizeof(kCacheVersion));

        auto write_entry = [&ofs](const std::string& key, const nemesis::CacheEntry& entry)
        {
            const int64_t ns
                = std::chrono::duration_cast<std::chrono::nanoseconds>(entry.CreateTime.time_since_epoch())
                      .count();
            const uint8_t is_default_flag = entry.IsDefault ? 1 : 0;
            const uint32_t key_len        = static_cast<uint32_t>(key.size());
            const uint64_t data_len       = static_cast<uint64_t>(entry.Data.size());

            ofs.write(reinterpret_cast<const char*>(&ns), sizeof(ns));
            ofs.write(reinterpret_cast<const char*>(&is_default_flag), sizeof(is_default_flag));
            ofs.write(reinterpret_cast<const char*>(&entry.Crc32), sizeof(entry.Crc32));
            ofs.write(reinterpret_cast<const char*>(&key_len), sizeof(key_len));
            ofs.write(key.data(), key_len);
            ofs.write(reinterpret_cast<const char*>(&data_len), sizeof(data_len));

            if (data_len <= 0) return;

            ofs.write(entry.Data.data(), data_len);
        };

        for (const auto& [key, entry] : default_entries)
        {
            write_entry(key, *entry);


            if (!ofs) break;
        }

        size_t total_modded_bytes = 0;

        for (const auto& [key, entry] : modded_entries)
        {
            const size_t data_len = entry->Data.size();

            if (total_modded_bytes > 0 && total_modded_bytes + data_len > kMaxCacheBytes) break;

            write_entry(key, *entry);

            if (!ofs) break;

            total_modded_bytes += data_len;
        }

        if (!ofs)
        {
            ofs.close();
            std::error_code rm_ec;
            std::filesystem::remove(temp_path, rm_ec);
            throw std::runtime_error("Failed while writing cache file");
        }
    }

    std::error_code ec;
    std::filesystem::rename(temp_path, filepath, ec);

    if (ec)
    {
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

    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Dirty = false;
}

void nemesis::CacheManager::LoadFile(const std::filesystem::path& filepath)
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries.clear();
    Manager.Dirty = false;

    if (!std::filesystem::exists(filepath)) return;

    std::ifstream ifs(filepath, std::ios::binary);

    if (!ifs) return;

    char magic[sizeof(kCacheMagic)] = {};
    uint8_t version                 = 0;
    ifs.read(magic, sizeof(magic));
    ifs.read(reinterpret_cast<char*>(&version), sizeof(version));

    if (!ifs || std::memcmp(magic, kCacheMagic, sizeof(kCacheMagic)) != 0 || version != kCacheVersion) return;

    while (ifs.peek() != EOF)
    {
        int64_t ns              = 0;
        uint8_t is_default_flag = 0;
        uint64_t crc32          = 0;
        uint32_t key_len        = 0;
        uint64_t data_len       = 0;

        ifs.read(reinterpret_cast<char*>(&ns), sizeof(ns));
        ifs.read(reinterpret_cast<char*>(&is_default_flag), sizeof(is_default_flag));
        ifs.read(reinterpret_cast<char*>(&crc32), sizeof(crc32));
        ifs.read(reinterpret_cast<char*>(&key_len), sizeof(key_len));

        if (!ifs || key_len == 0 || key_len > kMaxKeyLength) break;

        std::string key(key_len, '\0');
        ifs.read(key.data(), key_len);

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
        entry->Data      = std::move(data);
        entry->Crc32     = crc32;
        entry->IsDefault = (is_default_flag != 0);

        Manager.Entries[std::move(key)] = std::move(entry);
    }
}
