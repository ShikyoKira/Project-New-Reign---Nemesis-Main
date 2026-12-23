#include <fstream>

#include "Core/AnimationData/AnimationDataSingleFile.h"

#include "Core/CacheManager.h"
#include "Core/CollectionObject.h"
#include "Core/CompilationManager.h"
#include "Core/CompileState.h"
#include "Core/SemanticManager.h"

#include "Core/Template/TemplateObject.h"

#include "Logger.h"
#include "NemesisInfo.h"

extern std::atomic_bool StopProcessFlag;

#include "Utilities/Crc32.h"
#include "Utilities/File.h"

VecNstr nemesis::AnimationDataSingleFile::ParseHeaders(nemesis::LineStream& stream,
                                                       nemesis::SemanticManager& manager)
{
    VecNstr headers;

    if (stream.IsEoF()) return headers;

    auto& token = stream.GetToken();
    auto& value = token.Value;

    if (token.Type != nemesis::LineStream::NONE || !is_only_number(value.ToString()))
    {
        throw nemesis::NObjectException("nemesis::AnimationDataSingleFile::ParseHeaders format error (Line: "
                                        + std::to_string(value.GetLineNumber())
                                        + ", File: " + nemesis::to_utf8_string(value.GetFilePath()) + ")");
    }

    for (++stream; !stream.IsEoF() && !is_only_number(stream.GetToken().Value.ToString()); ++stream)
    {
        auto& token = stream.GetToken();

        if (token.Type != nemesis::LineStream::NONE)
        {
            auto& token_value = stream.GetToken().Value;
            throw nemesis::NObjectException(
                "Syntax Error: Unsupport syntax (Line: " + std::to_string(token_value.GetLineNumber())
                + ", File: " + nemesis::to_utf8_string(token_value.GetFilePath()) + ")");
        }

        headers.emplace_back(token.Value);
    }

    return headers;
}

std::future<void> nemesis::AnimationDataSingleFile::CompileFileCore(const std::filesystem::path& filepath,
                                                                    nemesis::CompileState& state,
                                                                    std::function<void()> callback) const
{
    std::filesystem::create_directories(filepath.parent_path());

    return std::async(
        [this, filepath, &state, callback]
        {
            if (StopProcessFlag) return;

            const bool skip_cache = NemesisInfo::IsNoCache();
            std::string hash      = skip_cache ? std::string() : ("ADSF_CRLF|" + GetHash(state));
            auto entry            = (skip_cache || NemesisInfo::IsRebuildCache())
                                        ? nullptr
                                        : nemesis::CacheManager::GetEntry(hash);

            if (entry)
            {
                WriteFileIfChanged(filepath, entry->Data.data(), entry->Data.size(), entry->Crc32);
                state.AddCheckSum(TargetPath, std::to_string(entry->Crc32));
                callback();
                return;
            }

            DeqNstr lines = Compile(state);
            size_t total_size = 0;

            for (auto& line : lines)
            {
                total_size += line.length() + 2;
            }

            std::string content;
            content.reserve(total_size);

            for (size_t idx = 0; idx < lines.size(); ++idx)
            {
                const std::string& raw = lines[idx].ToString();
                size_t start           = (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF
                                && static_cast<unsigned char>(raw[1]) == 0xBB
                                && static_cast<unsigned char>(raw[2]) == 0xBF)
                                             ? 3
                                             : 0;

                for (size_t i = start; i < raw.size(); ++i)
                {
                    if (static_cast<unsigned char>(raw[i]) > 0x7F)
                    {
                        throw nemesis::NObjectException(
                            "Non-ASCII character detected in AnimationDataSingleFile output (Line: "
                            + std::to_string(idx + 1) + ")");
                    }
                }

                content.append(raw, start, std::string::npos);
                content.append("\r\n");
            }

            uint64_t checksum = 0;

            if (!skip_cache)
            {
                auto new_entry = nemesis::CacheManager::AddEntry(hash, content);
                checksum       = new_entry->Crc32;
            }
            else
            {
                static nemesis::CRC32 crc32;
                checksum = static_cast<uint64_t>(crc32.FullCRC(content));
            }

            WriteFileIfChanged(filepath, content.data(), content.size(), checksum);
            state.AddCheckSum(TargetPath, std::to_string(checksum));

            callback();
        });
}

static std::string GetAdsfFileFingerprint(const std::filesystem::path& filepath)
{
    std::error_code ec;
    uint64_t fsize = std::filesystem::file_size(filepath, ec);

    if (ec) fsize = 0;

    ec.clear();
    auto ftime    = std::filesystem::last_write_time(filepath, ec);
    int64_t mtime = ec ? 0 : static_cast<int64_t>(ftime.time_since_epoch().count());

    return nemesis::to_utf8_string(filepath) + "|" + std::to_string(fsize) + "|" + std::to_string(mtime);
}

std::string nemesis::AnimationDataSingleFile::GetHash(nemesis::CompileState& state) const
{
    SetStr hash_set;
    std::ostringstream oss;
    oss << "AnimationDataSingleFile:" << NemesisInfo::GetVersion() << "|"
        << GetAdsfFileFingerprint(FilePath) << "\n";

    {
        std::scoped_lock<std::mutex> lock(ModInUsedListMutex);

        for (auto& mod : state.GetSelectedMods())
        {
            if (ModInUsedList.find(mod) == ModInUsedList.end()) continue;

            oss << "Mod:" << mod << "\n";

            auto patch_itr = ModPatchFiles.find(mod);

            if (patch_itr != ModPatchFiles.end())
            {
                for (const auto& fp : patch_itr->second)
                {
                    oss << "Patch:" << fp << "\n";
                }
            }
        }
    }

    for (auto& project : ProjectList)
    {
        std::string tmpl_hash = project->GetTemplateHash(state);

        if (!tmpl_hash.empty())
        {
            hash_set.insert(std::move(tmpl_hash));
        }
    }

    for (auto& templt_obj : ProjectTemplateList)
    {
        hash_set.insert(templt_obj->GetHash());
    }

    for (auto& hash : hash_set)
    {
        oss << hash << "\n";
    }

    return nemesis::SHA256::hex(oss.str());
}

void nemesis::AnimationDataSingleFile::CompileTo(DeqNstr& lines, nemesis::CompileState& state) const
{
    DeqNstr header_lines;
    DeqNstr project_contents;

    {
        std::scoped_lock lock(ProjectMutex, ProjectTemplateMutex);

        for (auto& project : ProjectList)
        {
            DeqNstr temp_lines = project->Compile(state);

            if (temp_lines.empty()) continue;

            header_lines.emplace_back(project->GetName());

            for (auto& line : temp_lines)
            {
                project_contents.emplace_back(std::move(line));
            }
        }

        for (auto& templt_obj : ProjectTemplateList)
        {
            DeqNstr temp_lines = templt_obj->Compile(state);

            if (temp_lines.empty()) continue;

            header_lines.emplace_back(nemesis::to_utf8_string(templt_obj->GetFilePath().stem()));

            for (auto& line : temp_lines)
            {
                project_contents.emplace_back(std::move(line));
            }
        }
    }

    lines.emplace_back(std::to_string(header_lines.size()));

    for (auto& line : header_lines)
    {
        lines.emplace_back(std::move(line));
    }

    for (auto& line : project_contents)
    {
        lines.emplace_back(std::move(line));
    }
}

void nemesis::AnimationDataSingleFile::SerializeTo(DeqNstr& lines) const
{
    throw nemesis::NObjectException("nemesis::AnimationDataSingleFile::SerializeTo is not supported");
}

UPtr<nemesis::NObject> nemesis::AnimationDataSingleFile::CloneNObject() const
{
    return Clone();
}

UPtr<nemesis::AnimationDataSingleFile> nemesis::AnimationDataSingleFile::Clone() const
{
    std::scoped_lock lock(ProjectMutex, ProjectTemplateMutex);
    auto singlefile = std::make_unique<nemesis::AnimationDataSingleFile>();

    for (auto& project : ProjectList)
    {
        auto& proj = singlefile->ProjectList.emplace_back(project->Clone());
        auto& name = proj->GetName();
        auto itr   = singlefile->ProjectNameMap.find(name);

        if (itr == singlefile->ProjectNameMap.end())
        {
            itr = singlefile->ProjectNameMap.insert({name, Vec<nemesis::AnimationDataProject*>()}).first;
        }

        itr->second.emplace_back(proj.get());
    }

    return singlefile;
}

std::filesystem::path nemesis::AnimationDataSingleFile::CompileFile(nemesis::CompileState& state) const
{
    auto target_path = NemesisInfo::PatchOutputPath(TargetPath);

    CompileFileAs(target_path, state);

    return target_path;
}

void nemesis::AnimationDataSingleFile::CompileFileAs(const std::filesystem::path& filepath,
                                                     nemesis::CompileState& state) const
{
    auto path = PATH_TO_STRING(filepath);
    Logger::Log(LITERAL_PATH("Compiling Target File: ") + path);

    CompileFileCore(filepath, state, [] {}).get();

    Logger::Log(LITERAL_PATH("Compiled Target File: ") + path);
}

std::filesystem::path
nemesis::AnimationDataSingleFile::ScheduleCompileFile(nemesis::CompileState& state) const
{
    auto target_path = NemesisInfo::PatchOutputPath(TargetPath);
    ScheduleCompileFileAs(target_path, state);
    return target_path;
}

std::filesystem::path
nemesis::AnimationDataSingleFile::ScheduleCompileFile(nemesis::CompileState& state,
                                                      std::function<void()> callback) const
{
    auto target_path = NemesisInfo::PatchOutputPath(TargetPath);
    ScheduleCompileFileAs(target_path, state, callback);
    return target_path;
}

void nemesis::AnimationDataSingleFile::ScheduleCompileFileAs(const std::filesystem::path& filepath,
                                                             nemesis::CompileState& state) const
{
    ScheduleCompileFileAs(filepath, state, [] {});
}

void nemesis::AnimationDataSingleFile::ScheduleCompileFileAs(const std::filesystem::path& filepath,
                                                             nemesis::CompileState& state,
                                                             std::function<void()> callback) const
{
    auto path = PATH_TO_STRING(filepath);
    Logger::Log(LITERAL_PATH("Compiling Target File: ") + path);

    auto future = CompileFileCore(filepath,
                                  state,
                                  [path, callback]()
                                  {
                                      callback();
                                      Logger::Log(LITERAL_PATH("Compiled Target File: ") + path);
                                  });

    std::scoped_lock<std::mutex> lock(CompileFutureMutex);
    CompileFuture.emplace_back(std::move(future));
}

void nemesis::AnimationDataSingleFile::WaitForCompleteCompilation() const
{
    std::scoped_lock<std::mutex> lock(CompileFutureMutex);

    for (auto& future : CompileFuture)
    {
        future.get();
    }

    CompileFuture.clear();
}

std::filesystem::path nemesis::AnimationDataSingleFile::GetFilePath() const
{
    return FilePath;
}

std::filesystem::path nemesis::AnimationDataSingleFile::GetTargetPath() const
{
    return TargetPath;
}

std::filesystem::path nemesis::AnimationDataSingleFile::GetRelativePath() const
{
    return RelativePath;
}

nemesis::AnimationDataProject* nemesis::AnimationDataSingleFile::GetProject(const std::string& project_name,
                                                                            size_t order_position)
{
    std::scoped_lock<std::mutex> lock(ProjectMutex);
    auto itr = ProjectNameMap.find(project_name);

    if (itr == ProjectNameMap.end()) return nullptr;

    if (order_position > itr->second.size()) return nullptr;

    return itr->second[order_position - 1];
}

UPtr<nemesis::AnimationDataProject>&
nemesis::AnimationDataSingleFile::AddProject(UPtr<nemesis::AnimationDataProject>&& project)
{
    auto& proj = ProjectList.emplace_back(std::move(project));
    auto& name = proj->GetName();

    std::scoped_lock<std::mutex> lock(ProjectMutex);
    auto itr = ProjectNameMap.find(name);

    if (itr == ProjectNameMap.end())
    {
        itr = ProjectNameMap.insert({name, Vec<nemesis::AnimationDataProject*>()}).first;
    }

    itr->second.emplace_back(proj.get());
    return proj;
}

SPtr<nemesis::TemplateObject>&
nemesis::AnimationDataSingleFile::AddProjectTemplate(const SPtr<nemesis::TemplateObject>& templt_obj)
{
    std::scoped_lock<std::mutex> lock(ProjectTemplateMutex);
    return ProjectTemplateList.emplace_back(templt_obj);
}

void nemesis::AnimationDataSingleFile::AddModNode(const std::string& modcode,
                                                  const std::filesystem::path& patch_path)
{
    std::scoped_lock<std::mutex> lock(ModInUsedListMutex);
    ModInUsedList.insert(modcode);

    if (!patch_path.empty())
    {
        ModPatchFiles[modcode].insert(GetAdsfFileFingerprint(patch_path));
    }
}

void nemesis::AnimationDataSingleFile::SerializeToDirectory(const std::filesystem::path& directory_path) const
{
    std::filesystem::create_directories(directory_path);

    for (size_t i = 0; i < ProjectList.size(); i++)
    {
        auto& project    = ProjectList[i];
        auto folder_name = std::to_string(i + 1) + "~" + project->GetName();
        project->SerializeToDirectory(directory_path / folder_name);
    }
}

UPtr<nemesis::AnimationDataSingleFile>
nemesis::AnimationDataSingleFile::DeserializeFromDirectory(const std::filesystem::path& directory_path)
{
    auto singlefile = std::make_unique<nemesis::AnimationDataSingleFile>();
    Map<size_t, std::pair<std::filesystem::path, std::string>> project_dir;

    for (auto& entry : std::filesystem::directory_iterator(directory_path))
    {
        if (!entry.is_directory()) continue;

        auto path     = entry.path();
        auto filename = nemesis::to_utf8_string(path.filename());
        size_t pos    = filename.rfind("~");

        if (pos == NOT_FOUND) continue;

        std::string num = filename.substr(pos);

        if (is_only_number(num)) continue;

        project_dir[std::stoul(num)] = std::make_pair(path, filename.substr(pos + 1));
    }

    for (auto& each : project_dir)
    {
        singlefile->AddProject(
            nemesis::AnimationDataProject::DeserializeFromDirectory(each.second.first, each.second.second));
    }

    return singlefile;
}

UPtr<nemesis::AnimationDataSingleFile>
nemesis::AnimationDataSingleFile::ParseFromFile(const std::filesystem::path& filepath)
{
    Logger::Log(LITERAL_PATH("AnimationDataSingleFile: ") + PATH_TO_STRING(filepath));

    auto singlefile      = std::make_unique<nemesis::AnimationDataSingleFile>();
    auto filename        = PATH_TO_STRING(filepath.filename());
    singlefile->FilePath = filepath;
    singlefile->TargetPath
        = filepath.parent_path()
          / (nemesis::istarts_with(filename, LITERAL_PATH("nemesis_")) ? filename.substr(8) : filename);
    singlefile->RelativePath
        = PATH_TO_STRING(singlefile->TargetPath).substr(PATH_TO_STRING(NemesisInfo::DataPath()).length() + 1);

    Logger::Log(LITERAL_PATH("Processing AnimationDataSingleFile: ")
                + PATH_TO_STRING(singlefile->GetFilePath()));

    nemesis::SemanticManager manager;
    VecNstr lines;
    GetFileLines(filepath, lines, false);
    nemesis::LineStream stream(lines.begin(), lines.end());

    VecNstr headers         = nemesis::AnimationDataSingleFile::ParseHeaders(stream, manager);
    singlefile->ProjectList = nemesis::AnimationDataProject::ParseObjects(stream, manager, headers);

    for (auto& proj : singlefile->ProjectList)
    {
        auto& name = proj->GetName();
        auto itr   = singlefile->ProjectNameMap.find(name);

        if (itr == singlefile->ProjectNameMap.end())
        {
            itr = singlefile->ProjectNameMap.insert({name, Vec<nemesis::AnimationDataProject*>()}).first;
        }

        itr->second.emplace_back(proj.get());
    }

    return singlefile;
}

UPtr<nemesis::AnimationDataSingleFile>
nemesis::AnimationDataSingleFile::ParseFromFile(const std::filesystem::path& filepath,
                                                nemesis::ThreadPool& threadpool)
{
    Logger::Log(LITERAL_PATH("AnimationDataSingleFile: ") + PATH_TO_STRING(filepath));

    auto singlefile      = std::make_unique<nemesis::AnimationDataSingleFile>();
    auto filename        = PATH_TO_STRING(filepath.filename());
    singlefile->FilePath = filepath;
    singlefile->TargetPath
        = filepath.parent_path()
          / (nemesis::istarts_with(filename, LITERAL_PATH("nemesis_")) ? filename.substr(8) : filename);
    singlefile->RelativePath
        = PATH_TO_STRING(singlefile->TargetPath).substr(PATH_TO_STRING(NemesisInfo::DataPath()).length() + 1);
    auto singlefile_ptr = singlefile.get();

    threadpool.enqueue(
        [singlefile_ptr]()
        {
            Logger::Log(LITERAL_PATH("Processing AnimationDataSingleFile: ")
                        + PATH_TO_STRING(singlefile_ptr->GetFilePath()));

            nemesis::SemanticManager manager;
            VecNstr lines;
            GetFileLines(singlefile_ptr->GetFilePath(), lines, false);
            nemesis::LineStream stream(lines.begin(), lines.end());

            VecNstr headers = nemesis::AnimationDataSingleFile::ParseHeaders(stream, manager);
            singlefile_ptr->ProjectList = nemesis::AnimationDataProject::ParseObjectsParallel(
                lines, static_cast<size_t>(stream.GetPosition()), headers);

            for (auto& proj : singlefile_ptr->ProjectList)
            {
                auto& name = proj->GetName();
                auto itr   = singlefile_ptr->ProjectNameMap.find(name);

                if (itr == singlefile_ptr->ProjectNameMap.end())
                {
                    itr = singlefile_ptr->ProjectNameMap.insert({name, Vec<nemesis::AnimationDataProject*>()})
                              .first;
                }

                itr->second.emplace_back(proj.get());
            }
        });
    return singlefile;
}
