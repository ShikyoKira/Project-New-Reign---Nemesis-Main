#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

#include "Core/CacheManager.h"

#include "Utilities/Crc32.h"
#include "Utilities/Sha256.h"

#include "NemesisInfo.h"

namespace
{
    constexpr char kCacheMagic[8]     = {'N', 'E', 'M', 'C', 'A', 'C', 'H', 'E'};
    constexpr uint8_t kIndexVersion   = 2;
    constexpr size_t kMaxCacheBytes   = 256ull * 1024ull * 1024ull; // 256 MiB LRU cap for modded objects
    constexpr uint32_t kMaxKeyLength  = 1024;
    constexpr uint32_t kMaxNameLength = 256;

    void WriteFileAtomic(const std::filesystem::path& target_path, const char* data, size_t size)
    {
        if (target_path.has_parent_path())
        {
            std::error_code ec;
            std::filesystem::create_directories(target_path.parent_path(), ec);
        }

        std::filesystem::path temp_path = target_path;
        temp_path += ".tmp";

        {
            std::ofstream ofs(temp_path, std::ios::binary | std::ios::trunc);

            if (!ofs) throw std::runtime_error("Cannot open cache file for writing");

            if (size > 0) ofs.write(data, size);

            if (!ofs)
            {
                ofs.close();
                std::error_code rm_ec;
                std::filesystem::remove(temp_path, rm_ec);
                throw std::runtime_error("Failed while writing cache file");
            }
        }

        std::error_code ec;
        std::filesystem::rename(temp_path, target_path, ec);

        if (ec)
        {
            std::filesystem::remove(target_path, ec);
            ec.clear();
            std::filesystem::rename(temp_path, target_path, ec);

            if (ec)
            {
                std::error_code rm_ec;
                std::filesystem::remove(temp_path, rm_ec);
                throw std::runtime_error("Failed to finalize cache file: " + ec.message());
            }
        }
    }
}

nemesis::CacheManager nemesis::CacheManager::Manager;

std::filesystem::path nemesis::CacheManager::ResolveCacheDirectory() const
{
    if (!CacheDirectory.empty()) return CacheDirectory;

    const auto& exe_dir = NemesisInfo::ExeDirectory();
    if (!exe_dir.empty()) return exe_dir / "cache";

    return std::filesystem::current_path() / "cache";
}

void nemesis::CacheManager::SetCacheDirectory(const std::filesystem::path& dir)
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.CacheDirectory = dir;
}

std::filesystem::path nemesis::CacheManager::GetCacheDirectory()
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    return Manager.ResolveCacheDirectory();
}

SPtr<const nemesis::CacheEntry> nemesis::CacheManager::AddEntry(const std::string& key,
                                                                const std::string& data,
                                                                bool is_default,
                                                                bool force_overwrite)
{
    std::filesystem::path cache_dir;
    {
        std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
        cache_dir = Manager.ResolveCacheDirectory();
    }

    const std::string obj_name = nemesis::SHA256::hex(key) + ".hkx";
    const std::filesystem::path obj_path
        = cache_dir / (is_default ? "default" : "objects") / obj_name;

    std::error_code ec;
    const bool already_on_disk = !force_overwrite && std::filesystem::exists(obj_path, ec) && !ec
                                 && std::filesystem::file_size(obj_path, ec) == data.size() && !ec;

    if (!already_on_disk)
    {
        WriteFileAtomic(obj_path, data.data(), data.size());
    }

    static nemesis::CRC32 crc32;
    auto entry        = std::make_shared<nemesis::CacheEntry>();
    entry->CreateTime = std::chrono::system_clock::now();
    entry->FilePath   = obj_path;
    entry->Size       = static_cast<uint64_t>(data.size());
    entry->Crc32      = static_cast<uint64_t>(crc32.FullCRC(data));
    entry->IsDefault  = is_default;

    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries[key] = entry;
    return entry;
}

SPtr<const nemesis::CacheEntry> nemesis::CacheManager::GetEntry(const std::string& key)
{
    SPtr<nemesis::CacheEntry> entry;
    {
        std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
        auto itr = Manager.Entries.find(key);

        if (itr == Manager.Entries.end() || !itr->second) return nullptr;

        entry = itr->second;
    }

    std::error_code ec;
    if (!std::filesystem::exists(entry->FilePath, ec) || ec)
    {
        std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
        auto itr = Manager.Entries.find(key);
        if (itr != Manager.Entries.end() && itr->second == entry)
        {
            Manager.Entries.erase(itr);
        }
        return nullptr;
    }

    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    entry->CreateTime = std::chrono::system_clock::now();
    return entry;
}

void nemesis::CacheManager::Clear()
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries.clear();
}

void nemesis::CacheManager::SaveFile(const std::filesystem::path& filepath)
{
    std::vector<std::pair<std::string, SPtr<const nemesis::CacheEntry>>> default_entries;
    std::vector<std::pair<std::string, SPtr<const nemesis::CacheEntry>>> object_entries;
    {
        std::scoped_lock<std::mutex> lock(Manager.EntryMutex);

        if (Manager.CacheDirectory.empty() && filepath.has_parent_path())
        {
            Manager.CacheDirectory = filepath.parent_path() / "cache";
        }

        for (const auto& [key, entry] : Manager.Entries)
        {
            if (!entry || key.empty() || key.size() > kMaxKeyLength) continue;

            if (entry->IsDefault)
            {
                default_entries.emplace_back(key, entry);
            }
            else
            {
                object_entries.emplace_back(key, entry);
            }
        }
    }

    // Sort modded objects by most-recently-used so older ones are evicted if over kMaxCacheBytes
    std::sort(object_entries.begin(),
              object_entries.end(),
              [](const auto& a, const auto& b) { return a.second->CreateTime > b.second->CreateTime; });

    std::vector<std::pair<std::string, SPtr<const nemesis::CacheEntry>>> kept;
    kept.reserve(default_entries.size() + object_entries.size());

    for (auto& item : default_entries)
    {
        kept.emplace_back(std::move(item));
    }

    size_t total_object_bytes = 0;

    for (auto& item : object_entries)
    {
        const uint64_t sz = item.second->Size;

        if (total_object_bytes > 0 && total_object_bytes + sz > kMaxCacheBytes)
        {
            std::error_code rm_ec;
            std::filesystem::remove(item.second->FilePath, rm_ec);
            continue;
        }

        total_object_bytes += sz;
        kept.emplace_back(std::move(item));
    }

    std::string index_buf;
    index_buf.reserve(sizeof(kCacheMagic) + 1 + kept.size() * 128);
    index_buf.append(kCacheMagic, sizeof(kCacheMagic));
    index_buf.push_back(static_cast<char>(kIndexVersion));

    auto append_pod = [&index_buf](const auto& val)
    { index_buf.append(reinterpret_cast<const char*>(&val), sizeof(val)); };

    for (const auto& [key, entry] : kept)
    {
        const std::string filename = nemesis::to_utf8_string(entry->FilePath.filename());

        if (filename.empty() || filename.size() > kMaxNameLength) continue;

        const int64_t ns
            = std::chrono::duration_cast<std::chrono::nanoseconds>(entry->CreateTime.time_since_epoch())
                  .count();
        const uint8_t is_default_flag = entry->IsDefault ? 1 : 0;
        const uint32_t key_len        = static_cast<uint32_t>(key.size());
        const uint32_t name_len       = static_cast<uint32_t>(filename.size());

        append_pod(ns);
        append_pod(is_default_flag);
        append_pod(entry->Size);
        append_pod(entry->Crc32);
        append_pod(key_len);
        index_buf.append(key.data(), key_len);
        append_pod(name_len);
        index_buf.append(filename.data(), name_len);
    }

    WriteFileAtomic(filepath, index_buf.data(), index_buf.size());
}

void nemesis::CacheManager::LoadFile(const std::filesystem::path& filepath)
{
    std::scoped_lock<std::mutex> lock(Manager.EntryMutex);
    Manager.Entries.clear();

    if (filepath.has_parent_path())
    {
        Manager.CacheDirectory = filepath.parent_path() / "cache";
    }

    const std::filesystem::path cache_dir = Manager.ResolveCacheDirectory();

    if (!std::filesystem::exists(filepath)) return;

    std::ifstream ifs(filepath, std::ios::binary);

    if (!ifs) return;

    char magic[sizeof(kCacheMagic)] = {};
    uint8_t version                 = 0;
    ifs.read(magic, sizeof(magic));
    ifs.read(reinterpret_cast<char*>(&version), sizeof(version));

    if (!ifs || std::memcmp(magic, kCacheMagic, sizeof(kCacheMagic)) != 0 || version != kIndexVersion)
    {
        return;
    }

    while (ifs.peek() != EOF)
    {
        int64_t ns              = 0;
        uint8_t is_default_flag = 0;
        uint64_t size           = 0;
        uint64_t crc32          = 0;
        uint32_t key_len        = 0;
        uint32_t name_len       = 0;

        ifs.read(reinterpret_cast<char*>(&ns), sizeof(ns));
        ifs.read(reinterpret_cast<char*>(&is_default_flag), sizeof(is_default_flag));
        ifs.read(reinterpret_cast<char*>(&size), sizeof(size));
        ifs.read(reinterpret_cast<char*>(&crc32), sizeof(crc32));
        ifs.read(reinterpret_cast<char*>(&key_len), sizeof(key_len));
        if (!ifs || key_len == 0 || key_len > kMaxKeyLength) break;

        std::string key(key_len, '\0');
        ifs.read(key.data(), key_len);
        if (!ifs) break;

        ifs.read(reinterpret_cast<char*>(&name_len), sizeof(name_len));
        if (!ifs || name_len == 0 || name_len > kMaxNameLength) break;

        std::string filename(name_len, '\0');
        ifs.read(filename.data(), name_len);
        if (!ifs) break;

        const bool is_default = (is_default_flag != 0);
        const std::filesystem::path obj_path
            = cache_dir / (is_default ? "default" : "objects") / filename;

        std::error_code ec;
        if (!std::filesystem::exists(obj_path, ec) || ec) continue;
        if (std::filesystem::file_size(obj_path, ec) != size || ec) continue;

        auto entry = std::make_shared<nemesis::CacheEntry>();
        entry->CreateTime
            = std::chrono::system_clock::time_point(
                  std::chrono::duration_cast<std::chrono::system_clock::duration>(
                      std::chrono::nanoseconds(ns)));
        entry->FilePath  = obj_path;
        entry->Size      = size;
        entry->Crc32     = crc32;
        entry->IsDefault = is_default;

        Manager.Entries[std::move(key)] = std::move(entry);
    }
}
