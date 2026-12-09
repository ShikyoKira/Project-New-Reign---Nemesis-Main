#include <algorithm>

#include "Core/CompilationManager.h"

#include "NemesisInfo.h"

#include "Utilities/Algorithm.h"
#include "Utilities/Crc32.h"

nemesis::CompilationManager::CompilationManager(const VecStr& selected_mods,
                                                const nemesis::AlterAnimRepository& alter_anim_repo,
                                                const nemesis::AnimationRequestRepository& anim_repo,
                                                const nemesis::TemplateRepository& templt_repo,
                                                const nemesis::ExAnimationRepository& ex_anim_repo)
    : AlterAnimationRepository(alter_anim_repo)
    , AnimationRepository(anim_repo)
    , TemplateRepository(templt_repo)
    , ExAnimRepository(ex_anim_repo)
    , SelectedMods(selected_mods)
{
}

bool nemesis::CompilationManager::IsModSelected(const std::string& modcode) const
{
    for (size_t i = 0; i < SelectedMods.size(); ++i)
    {
        if (modcode == SelectedMods[i]) return true;
    }

    return false;
}

bool nemesis::CompilationManager::IsModSelected(const std::string_view& modcode) const
{
    for (size_t i = 0; i < SelectedMods.size(); ++i)
    {
        if (modcode == SelectedMods[i]) return true;
    }

    return false;
}

const VecStr& nemesis::CompilationManager::GetSelectedMods() const noexcept
{
    return SelectedMods;
}

nemesis::CompileState& nemesis::CompilationManager::CreateCompileState(const std::filesystem::path& filepath)
{
    auto path = filepath;
    path.replace_extension(".hkx");
    std::string lower_path(nemesis::to_lower_copy(nemesis::to_utf8_string(path)));

    std::scoped_lock<std::mutex> lock(StateListMutex);
    auto itr = StateList.find(lower_path);

    if (itr == StateList.end()) return StateList.try_emplace(lower_path, *this).first->second;

    throw std::runtime_error("CompileState for file already exist '" + nemesis::to_utf8_string(filepath) + "'");
}

nemesis::CompileState* nemesis::CompilationManager::GetCompileState(const std::filesystem::path& filepath)
{
    auto path = filepath;
    path.replace_extension(".hkx");
    std::string lower_path(nemesis::to_lower_copy(nemesis::to_utf8_string(path)));

    std::scoped_lock<std::mutex> lock(StateListMutex);
    auto itr = StateList.find(lower_path);

    if (itr != StateList.end()) return &itr->second;

    return nullptr;
}

const nemesis::AlterAnimRepository& nemesis::CompilationManager::GetAlterAnimRepository() const noexcept
{
    return AlterAnimationRepository;
}

const nemesis::AnimationRequestRepository&
nemesis::CompilationManager::GetAnimationRepository() const noexcept
{
    return AnimationRepository;
}

const nemesis::TemplateRepository& nemesis::CompilationManager::GetTemplateRepository() const noexcept
{
    return TemplateRepository;
}

const nemesis::ExAnimationRepository& nemesis::CompilationManager::GetExAnimationRepository() const noexcept
{
    return ExAnimRepository;
}

void nemesis::CompilationManager::AddCheckSum(const std::filesystem::path& target_path,
                                              const std::string& checksum)
{
    std::scoped_lock<std::mutex> lock(CheckSumMutex);
    CheckSumMap[NormalizeCheckSumKey(target_path)] = checksum;
}

void nemesis::CompilationManager::ClearCheckSum() noexcept
{
    CheckSumMap.clear();
}

size_t nemesis::CompilationManager::GetFullCheckSum() const noexcept
{
    static nemesis::CRC32 crc32;
    std::string checksum;

    for (auto& each : CheckSumMap)
    {
        checksum.append(each.first + "_" + each.second + "\n");
    }

    return 100000000 + (crc32.FullCRC(checksum) % 873328672);
}

std::string nemesis::CompilationManager::NormalizeCheckSumKey(const std::filesystem::path& target_path)
{
    auto normalize_generic = [](const std::filesystem::path& p)
    {
        std::string s = nemesis::to_utf8_string(p);
        std::replace(s.begin(), s.end(), '\\', '/');
        return nemesis::to_lower_copy(s);
    };

    std::string norm_path = normalize_generic(target_path);

    auto try_strip_root = [&norm_path, &normalize_generic](const std::filesystem::path& root) -> bool
    {
        if (root.empty()) return false;

        std::string norm_root = normalize_generic(root);

        while (!norm_root.empty() && norm_root.back() == '/')
        {
            norm_root.pop_back();
        }

        if (norm_root.empty()) return false;

        if (norm_path.size() > norm_root.size() && norm_path.compare(0, norm_root.size(), norm_root) == 0
            && norm_path[norm_root.size()] == '/')
        {
            norm_path.erase(0, norm_root.size() + 1);
            return true;
        }

        return false;
    };

    if (!try_strip_root(NemesisInfo::StagePath()))
    {
        try_strip_root(NemesisInfo::DataPath());
    }

    return norm_path;
}
