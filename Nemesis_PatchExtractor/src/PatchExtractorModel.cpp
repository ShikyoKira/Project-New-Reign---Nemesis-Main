#include "PatchExtractorModel.h"

PatchExtractorModel::PatchExtractorModel(QObject* parent)
    : QAbstractListModel{parent}
{
}

int PatchExtractorModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid()) return 0;

    return static_cast<int>(entries.size());
}

QVariant PatchExtractorModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(entries.size()))
    {
        return {};
    }

    const auto& entry = entries[static_cast<size_t>(index.row())];

    switch (role)
    {
        case RelativePathRole:
            return entry.relative_path;
        case CheckedRole:
            return entry.checked;
        case LoadingRole:
            return entry.loading;
        case NewCountRole:
            return entry.new_count;
        case ModifiedCountRole:
            return entry.modified_count;
        case ErrorMessageRole:
            return entry.error_message;
        default:
            return {};
    }
}

QHash<int, QByteArray> PatchExtractorModel::roleNames() const
{
    return {
        {RelativePathRole, "relativePath"},
        {CheckedRole, "checked"},
        {LoadingRole, "loading"},
        {NewCountRole, "newCount"},
        {ModifiedCountRole, "modifiedCount"},
        {ErrorMessageRole, "errorMessage"},
    };
}

void PatchExtractorModel::setChecked(int row, bool checked)
{
    if (row < 0 || row >= static_cast<int>(entries.size())) return;

    auto& entry = entries[static_cast<size_t>(row)];

    if (entry.checked == checked) return;

    entry.checked  = checked;
    QModelIndex ix = index(row);
    emit dataChanged(ix, ix, {CheckedRole});
    emit checkedStateChanged(entry.relative_path, checked);
}

void PatchExtractorModel::clear()
{
    if (entries.empty()) return;

    beginResetModel();
    entries.clear();
    endResetModel();
    emit countChanged();
}

uint64_t PatchExtractorModel::addLoadingEntry(const QString& relative_path,
                                              const std::filesystem::path& orig_path,
                                              const std::filesystem::path& mod_path,
                                              const std::filesystem::path& rel_fs_path,
                                              bool initial_checked)
{
    const int row = static_cast<int>(entries.size());
    beginInsertRows(QModelIndex(), row, row);

    PatchFileEntry entry;
    entry.id            = next_id++;
    entry.relative_path = relative_path;
    entry.orig_path     = orig_path;
    entry.mod_path      = mod_path;
    entry.rel_fs_path   = rel_fs_path;
    entry.checked       = initial_checked;
    entry.loading       = true;
    entries.push_back(std::move(entry));

    endInsertRows();
    emit countChanged();
    return entries.back().id;
}

bool PatchExtractorModel::completeEntry(uint64_t id,
                                        std::shared_ptr<nemesis::DeltaSerializer> delta,
                                        const std::string& mod_code,
                                        int new_count,
                                        int modified_count)
{
    const int row = findRowById(id);

    if (row < 0) return false;

    if (new_count == 0 && modified_count == 0)
    {
        beginRemoveRows(QModelIndex(), row, row);
        entries.erase(entries.begin() + row);
        endRemoveRows();
        emit countChanged();
        return false;
    }

    auto& entry               = entries[static_cast<size_t>(row)];
    entry.loading             = false;
    entry.delta               = std::move(delta);
    entry.serialized_mod_code = mod_code;
    entry.new_count           = new_count;
    entry.modified_count      = modified_count;
    entry.error_message.clear();

    QModelIndex ix = index(row);
    emit dataChanged(ix, ix, {LoadingRole, NewCountRole, ModifiedCountRole, ErrorMessageRole});
    return true;
}

void PatchExtractorModel::failEntry(uint64_t id, const QString& error_message)
{
    const int row = findRowById(id);

    if (row < 0) return;

    auto& entry         = entries[static_cast<size_t>(row)];
    entry.loading       = false;
    entry.checked       = false;
    entry.error_message = error_message;

    QModelIndex ix = index(row);
    emit dataChanged(ix, ix, {LoadingRole, CheckedRole, ErrorMessageRole});
}

const std::vector<PatchFileEntry>& PatchExtractorModel::allEntries() const
{
    return entries;
}

std::vector<PatchFileEntry> PatchExtractorModel::checkedEntries() const
{
    std::vector<PatchFileEntry> result;

    for (const auto& entry : entries)
    {
        if (entry.checked && !entry.loading && entry.error_message.isEmpty() && entry.delta)
        {
            result.push_back(entry);
        }
    }

    return result;
}

bool PatchExtractorModel::hasAnyLoading() const
{
    for (const auto& entry : entries)
    {
        if (entry.loading) return true;
    }

    return false;
}

int PatchExtractorModel::findRowById(uint64_t id) const
{
    for (size_t i = 0; i < entries.size(); ++i)
    {
        if (entries[i].id == id) return static_cast<int>(i);
    }

    return -1;
}
