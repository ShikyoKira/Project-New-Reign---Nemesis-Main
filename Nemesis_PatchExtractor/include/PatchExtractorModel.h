#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

#include <QAbstractListModel>
#include <QString>

#include "Serialize/DeltaSerializer.h"

struct PatchFileEntry
{
    uint64_t id = 0;
    QString relative_path;
    std::filesystem::path orig_path;
    std::filesystem::path mod_path;
    std::filesystem::path rel_fs_path;
    std::string serialized_mod_code;
    bool checked       = true;
    bool loading       = true;
    int new_count      = 0;
    int modified_count = 0;
    QString error_message;
    std::shared_ptr<nemesis::DeltaSerializer> delta;
};

class PatchExtractorModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles
    {
        RelativePathRole = Qt::UserRole + 1,
        CheckedRole,
        LoadingRole,
        NewCountRole,
        ModifiedCountRole,
        ErrorMessageRole,
    };

    explicit PatchExtractorModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void setChecked(int row, bool checked);

    void clear();
    uint64_t addLoadingEntry(const QString& relative_path,
                             const std::filesystem::path& orig_path,
                             const std::filesystem::path& mod_path,
                             const std::filesystem::path& rel_fs_path,
                             bool initial_checked = true);
    bool completeEntry(uint64_t id,
                       std::shared_ptr<nemesis::DeltaSerializer> delta,
                       const std::string& mod_code,
                       int new_count,
                       int modified_count);
    void failEntry(uint64_t id, const QString& error_message);

    const std::vector<PatchFileEntry>& allEntries() const;
    std::vector<PatchFileEntry> checkedEntries() const;
    bool hasAnyLoading() const;

signals:
    void countChanged();
    void checkedStateChanged(const QString& relative_path, bool checked);

private:
    int findRowById(uint64_t id) const;

    std::vector<PatchFileEntry> entries;
    uint64_t next_id = 1;
};
