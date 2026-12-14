#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

#include "Core/CacheManager.h"

#include "Utilities/Algorithm.h"
#include "Utilities/Crc32.h"

namespace
{
    constexpr char kCacheMagic[8]      = {'N', 'E', 'M', 'C', 'A', 'C', 'H', 'E'};
    constexpr uint8_t kCacheVersion    = 5;
    constexpr size_t kMaxCacheBytes    = 256ull * 1024ull * 1024ull; // 256 MiB LRU cap for modded entries
    constexpr uint32_t kMaxKeyLength   = 1024;
    constexpr uint64_t kMaxEntryLength = 128ull * 1024ull * 1024ull;
    constexpr uint32_t kMaxAnimOrder   = 200000;
}

nemesis::CacheManager nemesis::CacheManager::Manager;

SPtr<const nemesis::CacheEntry> nemesis::CacheManager::AddEntry(const std::string& key,
                                                                const std::string& data,
                                                                bool is_default,
                                                                VecStr animation_order)
{
    static nemesis::CRC32 crc32;
    auto entry            = std::make_shared<nemesis::CacheEntry>();
    entry->CreateTime     = std::chrono::system_clock::now();
    entry->Data           = data;
    entry->AnimationOrder = std::move(animation_order);
    entry->Crc32          = static_cast<uint64_t>(crc32.FullCRC(data));
    entry->IsDefault      = is_default;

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

bool nemesis::CacheManager::IsOutputFileUpToDate(const std::filesystem::path& filepath,
                                                 uint64_t expected_size,
                                                 uint64_t expected_crc32)
{
    std::string key = nemesis::to_utf8_string(filepath);
    OutputFileState rec;

    {
        std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
        auto itr = Manager.OutputStates.find(key);

        if (itr == Manager.OutputStates.end()) return false;

        rec = itr->second;
    }

    if (rec.FileSize != expected_size || rec.Crc32 != expected_crc32) return false;

    std::error_code ec;
    uint64_t actual_size = std::filesystem::file_size(filepath, ec);

    if (ec || actual_size != rec.FileSize) return false;

    auto ftime = std::filesystem::last_write_time(filepath, ec);

    if (ec) return false;

    int64_t actual_mtime = static_cast<int64_t>(ftime.time_since_epoch().count());
    return actual_mtime == rec.WriteTime;
}

void nemesis::CacheManager::RecordOutputFile(const std::filesystem::path& filepath,
                                             uint64_t size,
                                             uint64_t crc32)
{
    std::error_code ec;
    auto ftime = std::filesystem::last_write_time(filepath, ec);

    if (ec) return;

    int64_t mtime   = static_cast<int64_t>(ftime.time_since_epoch().count());
    std::string key = nemesis::to_utf8_string(filepath);

    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.OutputStates[std::move(key)] = OutputFileState{size, mtime, crc32};
    Manager.Dirty                        = true;
}

void nemesis::CacheManager::Clear()
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries.clear();
    Manager.OutputStates.clear();
    Manager.Dirty = false;
}

void nemesis::CacheManager::SaveFile(const std::filesystem::path& filepath)
{
    std::vector<std::pair<std::string, SPtr<const nemesis::CacheEntry>>> default_entries;
    std::vector<std::pair<std::string, SPtr<const nemesis::CacheEntry>>> modded_entries;
    std::vector<std::pair<std::string, OutputFileState>> output_states;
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

        for (const auto& [key, rec] : Manager.OutputStates)
        {
            if (key.empty() || key.size() > kMaxKeyLength) continue;

            output_states.emplace_back(key, rec);
        }
    }

    // Keep most-recently-used modded entries first so older ones are evicted past kMaxCacheBytes
    std::sort(modded_entries.begin(),
              modded_entries.end(),
              [](const auto& a, const auto& b) { return a.second->CreateTime > b.second->CreateTime; });

    // Select modded entries within kMaxCacheBytes before writing count
    std::vector<std::pair<std::string, SPtr<const nemesis::CacheEntry>>> kept_modded;
    size_t total_modded_bytes = 0;

    for (const auto& item : modded_entries)
    {
        const size_t data_len = item.second->Data.size();

        if (total_modded_bytes > 0 && total_modded_bytes + data_len > kMaxCacheBytes) break;

        kept_modded.push_back(item);
        total_modded_bytes += data_len;
    }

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

        const uint32_t entry_count = static_cast<uint32_t>(default_entries.size() + kept_modded.size());
        ofs.write(reinterpret_cast<const char*>(&entry_count), sizeof(entry_count));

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

            if (data_len > 0)
            {
                ofs.write(entry.Data.data(), data_len);
            }

            const uint32_t anim_count = static_cast<uint32_t>(entry.AnimationOrder.size());
            ofs.write(reinterpret_cast<const char*>(&anim_count), sizeof(anim_count));

            for (const auto& anim : entry.AnimationOrder)
            {
                const uint32_t anim_len = static_cast<uint32_t>(anim.size());
                ofs.write(reinterpret_cast<const char*>(&anim_len), sizeof(anim_len));

                if (anim_len > 0)
                {
                    ofs.write(anim.data(), anim_len);
                }
            }
        };

        for (const auto& [key, entry] : default_entries)
        {
            write_entry(key, *entry);

            if (!ofs) break;
        }

        for (const auto& [key, entry] : kept_modded)
        {
            write_entry(key, *entry);

            if (!ofs) break;
        }

        const uint32_t output_count = static_cast<uint32_t>(output_states.size());
        ofs.write(reinterpret_cast<const char*>(&output_count), sizeof(output_count));

        for (const auto& [key, rec] : output_states)
        {
            const uint32_t key_len = static_cast<uint32_t>(key.size());
            ofs.write(reinterpret_cast<const char*>(&key_len), sizeof(key_len));
            ofs.write(key.data(), key_len);
            ofs.write(reinterpret_cast<const char*>(&rec.FileSize), sizeof(rec.FileSize));
            ofs.write(reinterpret_cast<const char*>(&rec.WriteTime), sizeof(rec.WriteTime));
            ofs.write(reinterpret_cast<const char*>(&rec.Crc32), sizeof(rec.Crc32));

            if (!ofs) break;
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
    Manager.OutputStates.clear();
    Manager.Dirty = false;

    if (!std::filesystem::exists(filepath)) return;

    std::ifstream ifs(filepath, std::ios::binary);

    if (!ifs) return;

    char magic[sizeof(kCacheMagic)] = {};
    uint8_t version                 = 0;
    ifs.read(magic, sizeof(magic));
    ifs.read(reinterpret_cast<char*>(&version), sizeof(version));

    if (!ifs || std::memcmp(magic, kCacheMagic, sizeof(kCacheMagic)) != 0 || version != kCacheVersion) return;

    uint32_t entry_count = 0;
    ifs.read(reinterpret_cast<char*>(&entry_count), sizeof(entry_count));

    if (!ifs) return;

    for (uint32_t i = 0; i < entry_count; ++i)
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

        if (!ifs || key_len == 0 || key_len > kMaxKeyLength) return;

        std::string key(key_len, '\0');
        ifs.read(key.data(), key_len);

        if (!ifs) return;

        ifs.read(reinterpret_cast<char*>(&data_len), sizeof(data_len));

        if (!ifs || data_len > kMaxEntryLength) return;

        std::string data(data_len, '\0');

        if (data_len > 0)
        {
            ifs.read(data.data(), data_len);

            if (!ifs) return;
        }

        uint32_t anim_count = 0;
        ifs.read(reinterpret_cast<char*>(&anim_count), sizeof(anim_count));

        if (!ifs || anim_count > kMaxAnimOrder) return;

        VecStr anim_order;
        anim_order.reserve(anim_count);

        for (uint32_t j = 0; j < anim_count; ++j)
        {
            uint32_t anim_len = 0;
            ifs.read(reinterpret_cast<char*>(&anim_len), sizeof(anim_len));

            if (!ifs || anim_len > kMaxKeyLength) return;

            std::string anim(anim_len, '\0');

            if (anim_len > 0)
            {
                ifs.read(anim.data(), anim_len);

                if (!ifs) return;
            }

            anim_order.emplace_back(std::move(anim));
        }

        auto entry = std::make_shared<nemesis::CacheEntry>();
        entry->CreateTime
            = std::chrono::system_clock::time_point(
                  std::chrono::duration_cast<std::chrono::system_clock::duration>(
                      std::chrono::nanoseconds(ns)));
        entry->Data           = std::move(data);
        entry->AnimationOrder = std::move(anim_order);
        entry->Crc32          = crc32;
        entry->IsDefault      = (is_default_flag != 0);

        Manager.Entries[std::move(key)] = std::move(entry);
    }

    uint32_t output_count = 0;
    ifs.read(reinterpret_cast<char*>(&output_count), sizeof(output_count));

    if (!ifs) return;

    for (uint32_t i = 0; i < output_count; ++i)
    {
        uint32_t key_len = 0;
        ifs.read(reinterpret_cast<char*>(&key_len), sizeof(key_len));

        if (!ifs || key_len == 0 || key_len > kMaxKeyLength) break;

        std::string key(key_len, '\0');
        ifs.read(key.data(), key_len);

        OutputFileState rec;
        ifs.read(reinterpret_cast<char*>(&rec.FileSize), sizeof(rec.FileSize));
        ifs.read(reinterpret_cast<char*>(&rec.WriteTime), sizeof(rec.WriteTime));
        ifs.read(reinterpret_cast<char*>(&rec.Crc32), sizeof(rec.Crc32));

        if (!ifs) break;

        Manager.OutputStates[std::move(key)] = rec;
    }
}
