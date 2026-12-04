#include "PatchExtractorController.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QMetaObject>
#include <QSettings>
#include <QTime>

#include "Enums/HavokVersion.h"
#include "Havok/hkPackfile.h"
#include "Serialize/DeltaSerializer.h"

namespace
{
    std::filesystem::path toFsPath(const QString& path)
    {
#ifdef _WIN32
        return std::filesystem::path(path.toStdWString());
#else
        return std::filesystem::path(path.toStdString());
#endif
    }

    QString toDisplayRelPath(const std::filesystem::path& rel)
    {
        return QString::fromStdU16String(rel.generic_u16string());
    }

    bool isHkxExtension(const std::filesystem::path& p)
    {
        const QString ext = QString::fromStdU16String(p.extension().u16string()).toLower();
        return ext == QLatin1String(".hkx");
    }

    nemesis::HavokVersion detectHavokVersion(const nemesis::hkPackfile& packfile)
    {
        const std::string& ver_str = packfile.GetHeader().GetContentsVersionString();

        if (!ver_str.empty())
        {
            try
            {
                return nemesis::GetEnumVersion(ver_str);
            }
            catch (...)
            {
            }
        }

        return nemesis::HavokVersion::HK_2010_2_0;
    }

    bool isValidModCode(const QString& code)
    {
        if (code.isEmpty()) return false;

        static const QString forbidden = QStringLiteral("/\\:*?\"<>|");

        for (QChar ch : code)
        {
            if (forbidden.contains(ch) || ch.isSpace()) return false;
        }

        return code != QLatin1String(".") && code != QLatin1String("..");
    }
}

PatchExtractorController::PatchExtractorController(QObject* parent)
    : QObject{parent}
{
    worker_pool.setMaxThreadCount(std::max(1, QThread::idealThreadCount()));

    const QString ini_path = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("nemesis.ini"));
    QSettings settings(ini_path, QSettings::IniFormat);

    if (!settings.contains(QStringLiteral("FontSize")))
    {
        settings.setValue(QStringLiteral("FontSize"), QString::number(font_size));
    }
    else
    {
        font_size = std::clamp(settings.value(QStringLiteral("FontSize"), font_size).toInt(), 8, 48);
    }
}

PatchExtractorController::~PatchExtractorController()
{
    shutting_down.store(true);
    scan_generation.fetch_add(1);
    worker_pool.clear();
    worker_pool.waitForDone();
}

QString PatchExtractorController::originalDir() const
{
    return original_dir;
}

void PatchExtractorController::setOriginalDir(const QString& dir)
{
    const QString cleaned = QDir::cleanPath(dir.trimmed());

    if (original_dir == cleaned) return;

    original_dir = cleaned;
    emit originalDirChanged();
    syncDefaultOutputDir();

    if (!original_dir.isEmpty() && !modified_dir.isEmpty())
    {
        startScan();
    }
}

QString PatchExtractorController::modifiedDir() const
{
    return modified_dir;
}

void PatchExtractorController::setModifiedDir(const QString& dir)
{
    const QString cleaned = QDir::cleanPath(dir.trimmed());

    if (modified_dir == cleaned) return;

    modified_dir = cleaned;
    emit modifiedDirChanged();

    if (!original_dir.isEmpty() && !modified_dir.isEmpty())
    {
        startScan();
    }
}

QString PatchExtractorController::outputDir() const
{
    return output_dir;
}

void PatchExtractorController::setOutputDir(const QString& dir)
{
    const QString cleaned = QDir::cleanPath(dir.trimmed());

    if (output_dir == cleaned) return;

    output_dir            = cleaned;
    output_dir_customized = !cleaned.isEmpty();
    emit outputDirChanged();
}

QString PatchExtractorController::modName() const
{
    return mod_name;
}

void PatchExtractorController::setModName(const QString& value)
{
    if (mod_name == value) return;

    mod_name = value;
    emit modNameChanged();
}

QString PatchExtractorController::modCode() const
{
    return mod_code;
}

void PatchExtractorController::setModCode(const QString& value)
{
    const QString trimmed = value.trimmed();

    if (mod_code == trimmed) return;

    mod_code = trimmed;
    emit modCodeChanged();
    syncDefaultOutputDir();
}

QString PatchExtractorController::author() const
{
    return mod_author;
}

void PatchExtractorController::setAuthor(const QString& value)
{
    if (mod_author == value) return;

    mod_author = value;
    emit authorChanged();
}

QString PatchExtractorController::site() const
{
    return mod_site;
}

void PatchExtractorController::setSite(const QString& value)
{
    if (mod_site == value) return;

    mod_site = value;
    emit siteChanged();
}

QString PatchExtractorController::autoRef() const
{
    return mod_auto_ref;
}

void PatchExtractorController::setAutoRef(const QString& value)
{
    if (mod_auto_ref == value) return;

    mod_auto_ref = value;
    emit autoRefChanged();
}

bool PatchExtractorController::isScanning() const
{
    return is_scanning;
}

bool PatchExtractorController::isExtracting() const
{
    return is_extracting;
}

int PatchExtractorController::totalScanned() const
{
    return total_scanned;
}

int PatchExtractorController::completedScanned() const
{
    return completed_scanned;
}

double PatchExtractorController::extractProgress() const
{
    return extract_progress;
}

QString PatchExtractorController::statusText() const
{
    return status_text;
}

int PatchExtractorController::fontSize() const
{
    return font_size;
}

PatchExtractorModel* PatchExtractorController::diffModel()
{
    return &diff_model;
}

QString PatchExtractorController::browseDirectory(const QString& title, const QString& initial_dir)
{
    const QString start_dir = !initial_dir.isEmpty() && QDir(initial_dir).exists()
                                  ? initial_dir
                                  : (!original_dir.isEmpty() ? original_dir : QDir::homePath());
    const QString selected
        = QFileDialog::getExistingDirectory(nullptr, title, start_dir, QFileDialog::ShowDirsOnly);

    return selected.isEmpty() ? QString() : QDir::cleanPath(selected);
}

void PatchExtractorController::syncDefaultOutputDir()
{
    if (output_dir_customized || original_dir.isEmpty()) return;

    const QString folder_name = mod_code.isEmpty() ? QStringLiteral("<mod_code>") : mod_code;
    const QString suggested
        = QDir::cleanPath(original_dir + QStringLiteral("/nemesis_engine/mods/") + folder_name);

    if (output_dir != suggested)
    {
        output_dir = suggested;
        emit outputDirChanged();
    }
}

void PatchExtractorController::setScanning(bool value)
{
    if (is_scanning == value) return;

    is_scanning = value;
    emit scanningChanged();
}

void PatchExtractorController::setExtracting(bool value)
{
    if (is_extracting == value) return;

    is_extracting = value;
    emit extractingChanged();
}

void PatchExtractorController::setExtractProgress(double value)
{
    if (qFuzzyCompare(extract_progress, value)) return;

    extract_progress = value;
    emit extractProgressChanged();
}

void PatchExtractorController::setStatusText(const QString& text)
{
    if (status_text == text) return;

    status_text = text;
    emit statusTextChanged();
}

void PatchExtractorController::updateScanStatusText()
{
    if (total_scanned == 0)
    {
        setStatusText(QStringLiteral("No matched .nemx / .hkx pairs found"));
        return;
    }

    if (completed_scanned < total_scanned)
    {
        setStatusText(QStringLiteral("Diffing async · %1 / %2 ready")
                          .arg(completed_scanned)
                          .arg(total_scanned));
    }
    else
    {
        setStatusText(QStringLiteral("Delta scan complete · %1 with diffs").arg(diff_model.rowCount()));
    }
}

void PatchExtractorController::appendLog(const QString& message)
{
    const QString stamp = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
    emit logMessage(QStringLiteral("[%1] %2").arg(stamp, message));
}

void PatchExtractorController::startScan()
{
    if (is_extracting) return;

    const uint64_t gen = scan_generation.fetch_add(1) + 1;
    diff_model.clear();
    total_scanned     = 0;
    completed_scanned = 0;
    emit scanProgressChanged();

    if (original_dir.isEmpty() || modified_dir.isEmpty())
    {
        setScanning(false);
        setStatusText(QStringLiteral("Select Original (Data) and Modified directories"));
        return;
    }

    const std::filesystem::path orig_root = toFsPath(original_dir);
    const std::filesystem::path mod_root  = toFsPath(modified_dir);

    std::error_code ec;

    if (!std::filesystem::is_directory(orig_root, ec) || !std::filesystem::is_directory(mod_root, ec))
    {
        setScanning(false);
        setStatusText(QStringLiteral("Invalid directory path"));
        appendLog(QStringLiteral("Error: Original or Modified directory does not exist."));
        return;
    }

    struct PendingPair
    {
        uint64_t entry_id;
        QString display_rel;
        std::filesystem::path orig_path;
        std::filesystem::path mod_path;
    };

    std::vector<PendingPair> pairs;
    int unmatched_hkx = 0;

    for (auto it = std::filesystem::recursive_directory_iterator(
             mod_root, std::filesystem::directory_options::skip_permission_denied, ec);
         !ec && it != std::filesystem::recursive_directory_iterator();
         it.increment(ec))
    {
        if (!it->is_regular_file(ec)) continue;

        const std::filesystem::path mod_file = it->path();

        if (!isHkxExtension(mod_file)) continue;

        const std::filesystem::path rel = std::filesystem::relative(mod_file, mod_root, ec);

        if (ec || rel.empty()) continue;

        std::filesystem::path orig_file = orig_root / rel;
        orig_file.replace_extension(".nemx");

        if (!std::filesystem::is_regular_file(orig_file, ec))
        {
            ++unmatched_hkx;
            continue;
        }

        const QString display_rel = toDisplayRelPath(rel);
        const uint64_t id         = diff_model.addLoadingEntry(display_rel, orig_file, mod_file, rel);
        pairs.push_back({id, display_rel, std::move(orig_file), std::move(mod_file)});
    }

    total_scanned     = static_cast<int>(pairs.size());
    completed_scanned = 0;
    emit scanProgressChanged();

    if (pairs.empty())
    {
        setScanning(false);
        updateScanStatusText();
        appendLog(QStringLiteral("No .hkx files in Modified Dir matched a .nemx in Original Dir (%1 unmatched).")
                      .arg(unmatched_hkx));
        return;
    }

    setScanning(true);
    updateScanStatusText();
    appendLog(QStringLiteral("Matched %1 Havok file(s) against .nemx originals (%2 unmatched skipped). Running async DeltaSerializer...")
                  .arg(total_scanned)
                  .arg(unmatched_hkx));

    const std::string effective_mod_code
        = mod_code.isEmpty() ? std::string("mod") : mod_code.toUtf8().toStdString();

    for (const auto& pair : pairs)
    {
        worker_pool.start(
            [this, gen, pair, effective_mod_code]()
            {
                if (shutting_down.load() || scan_generation.load() != gen) return;

                try
                {
                    auto orig_pack = nemesis::hkPackfile::LoadFile(pair.orig_path);

                    if (shutting_down.load() || scan_generation.load() != gen) return;

                    auto mod_pack = nemesis::hkPackfile::LoadFile(pair.mod_path);

                    if (shutting_down.load() || scan_generation.load() != gen) return;

                    const nemesis::HavokVersion hk_ver = detectHavokVersion(orig_pack);
                    auto delta = std::make_shared<nemesis::DeltaSerializer>(hk_ver, effective_mod_code);
                    delta->Serialize(orig_pack, mod_pack);

                    int new_count = 0;
                    int mod_count = 0;

                    for (const auto& patch : delta->GetPatches())
                    {
                        if (patch.IsNewNode)
                        {
                            ++new_count;
                        }
                        else
                        {
                            ++mod_count;
                        }
                    }

                    if (shutting_down.load() || scan_generation.load() != gen) return;

                    QMetaObject::invokeMethod(
                        this,
                        [this, gen, pair, delta, effective_mod_code, new_count, mod_count]()
                        {
                            if (scan_generation.load() != gen) return;

                            const bool kept = diff_model.completeEntry(
                                pair.entry_id, delta, effective_mod_code, new_count, mod_count);
                            ++completed_scanned;
                            emit scanProgressChanged();

                            if (kept)
                            {
                                appendLog(QStringLiteral("Diff ready: %1 (+%2 new, %3 mod)")
                                              .arg(pair.display_rel)
                                              .arg(new_count)
                                              .arg(mod_count));
                            }

                            if (completed_scanned >= total_scanned)
                            {
                                setScanning(false);
                                appendLog(QStringLiteral("Delta scan finished: %1 file(s) with patches.")
                                              .arg(diff_model.rowCount()));
                            }

                            updateScanStatusText();
                        },
                        Qt::QueuedConnection);
                }
                catch (const std::exception& ex)
                {
                    if (shutting_down.load() || scan_generation.load() != gen) return;

                    const QString err = QString::fromUtf8(ex.what());

                    QMetaObject::invokeMethod(
                        this,
                        [this, gen, pair, err]()
                        {
                            if (scan_generation.load() != gen) return;

                            diff_model.failEntry(pair.entry_id, err);
                            ++completed_scanned;
                            emit scanProgressChanged();
                            appendLog(QStringLiteral("Error diffing %1: %2").arg(pair.display_rel, err));

                            if (completed_scanned >= total_scanned)
                            {
                                setScanning(false);
                            }

                            updateScanStatusText();
                        },
                        Qt::QueuedConnection);
                }
            });
    }
}

void PatchExtractorController::extractPatches()
{
    if (is_scanning || is_extracting) return;

    if (!isValidModCode(mod_code))
    {
        appendLog(QStringLiteral("Error: Enter a valid Mod Code (no spaces or path characters) in Patch Info before extracting."));
        emit extractionFinished(false, QStringLiteral("Invalid or empty Mod Code."));
        return;
    }

    if (output_dir.isEmpty() || output_dir.contains(QStringLiteral("<mod_code>")))
    {
        appendLog(QStringLiteral("Error: Select a valid Output Directory."));
        emit extractionFinished(false, QStringLiteral("Invalid Output Directory."));
        return;
    }

    std::vector<PatchFileEntry> selected = diff_model.checkedEntries();

    if (selected.empty())
    {
        appendLog(QStringLiteral("Nothing selected to extract."));
        emit extractionFinished(false, QStringLiteral("No checked diff results to extract."));
        return;
    }

    setExtracting(true);
    setExtractProgress(0.0);
    setStatusText(QStringLiteral("Extracting %1 patch set(s)...").arg(selected.size()));

    const std::filesystem::path out_root = toFsPath(output_dir);
    const std::string target_mod_code    = mod_code.toUtf8().toStdString();
    const std::string info_name          = mod_name.isEmpty() ? target_mod_code : mod_name.toUtf8().toStdString();
    const std::string info_author        = mod_author.toUtf8().toStdString();
    const std::string info_site          = mod_site.toUtf8().toStdString();
    const std::string info_auto          = mod_auto_ref.toUtf8().toStdString();

    appendLog(QStringLiteral("Extracting %1 Havok file(s) to %2...").arg(selected.size()).arg(output_dir));

    worker_pool.start(
        [this, selected = std::move(selected), out_root, target_mod_code, info_name, info_author, info_site, info_auto]()
        {
            if (shutting_down.load()) return;

            try
            {
                std::filesystem::create_directories(out_root);

                const size_t total = selected.size();
                size_t written_patches = 0;

                for (size_t i = 0; i < total; ++i)
                {
                    if (shutting_down.load()) return;

                    const auto& entry = selected[i];
                    std::shared_ptr<nemesis::DeltaSerializer> delta = entry.delta;

                    if (!delta || entry.serialized_mod_code != target_mod_code)
                    {
                        auto orig_pack = nemesis::hkPackfile::LoadFile(entry.orig_path);
                        auto mod_pack  = nemesis::hkPackfile::LoadFile(entry.mod_path);
                        const nemesis::HavokVersion hk_ver = detectHavokVersion(orig_pack);
                        delta = std::make_shared<nemesis::DeltaSerializer>(hk_ver, target_mod_code);
                        delta->Serialize(orig_pack, mod_pack);
                    }

                    const std::filesystem::path target_subdir
                        = out_root / entry.rel_fs_path.parent_path() / entry.rel_fs_path.stem();
                    delta->Save(target_subdir);
                    written_patches += delta->GetPatches().size();

                    const double progress = static_cast<double>(i + 1) / static_cast<double>(total);
                    const QString rel     = entry.relative_path;
                    const size_t count    = delta->GetPatches().size();

                    QMetaObject::invokeMethod(
                        this,
                        [this, progress, rel, count]()
                        {
                            setExtractProgress(progress);
                            appendLog(QStringLiteral("Saved %1 (%2 .nemx patch file(s))").arg(rel).arg(count));
                        },
                        Qt::QueuedConnection);
                }

                {
                    std::ofstream info_out(out_root / "info.ini", std::ios::binary | std::ios::trunc);

                    if (!info_out.is_open())
                    {
                        throw std::runtime_error("Failed to write info.ini in output directory.");
                    }

                    info_out << "name=" << info_name << "\n"
                             << "author=" << info_author << "\n"
                             << "site=" << info_site << "\n"
                             << "auto=" << info_auto << "\n";
                }

                const QString summary = QStringLiteral("Done! Wrote info.ini and %1 .nemx patch file(s) across %2 Havok file(s).")
                                            .arg(written_patches)
                                            .arg(total);

                QMetaObject::invokeMethod(
                    this,
                    [this, summary]()
                    {
                        setExtractProgress(1.0);
                        setExtracting(false);
                        setStatusText(QStringLiteral("Extraction complete"));
                        appendLog(summary);
                        emit extractionFinished(true, summary);
                    },
                    Qt::QueuedConnection);
            }
            catch (const std::exception& ex)
            {
                const QString err = QString::fromUtf8(ex.what());

                QMetaObject::invokeMethod(
                    this,
                    [this, err]()
                    {
                        setExtracting(false);
                        setStatusText(QStringLiteral("Extraction failed"));
                        appendLog(QStringLiteral("Extraction error: %1").arg(err));
                        emit extractionFinished(false, err);
                    },
                    Qt::QueuedConnection);
            }
        });
}
