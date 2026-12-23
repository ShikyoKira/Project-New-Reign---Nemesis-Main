#include "PatchExtractorController.h"
#include "IniFileHelper.h"
#include "Translator.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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

    bool startsWithMeshes(const std::filesystem::path& rel)
    {
        auto it = rel.begin();
        if (it == rel.end()) return false;

        return QString::fromStdU16String(it->u16string()).compare(QLatin1String("meshes"), Qt::CaseInsensitive) == 0;
    }

    std::filesystem::path relativeFromMeshes(const std::filesystem::path& full_path)
    {
        Vec<std::filesystem::path> parts;

        for (const auto& part : full_path)
        {
            parts.push_back(part);
        }

        for (size_t i = parts.size(); i-- > 0;)
        {
            if (QString::fromStdU16String(parts[i].u16string())
                    .compare(QLatin1String("meshes"), Qt::CaseInsensitive)
                == 0)
            {
                std::filesystem::path rel;

                for (size_t j = i; j < parts.size(); ++j)
                {
                    rel /= parts[j];
                }

                return rel;
            }
        }

        return {};
    }

    std::filesystem::path parentBeforeMeshes(const std::filesystem::path& dir_path)
    {
        Vec<std::filesystem::path> parts;

        for (const auto& part : dir_path)
        {
            parts.push_back(part);
        }

        for (size_t i = parts.size(); i-- > 0;)
        {
            if (QString::fromStdU16String(parts[i].u16string())
                    .compare(QLatin1String("meshes"), Qt::CaseInsensitive)
                == 0)
            {
                std::filesystem::path parent;

                for (size_t j = 0; j < i; ++j)
                {
                    parent /= parts[j];
                }

                return parent;
            }
        }

        return {};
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

    bool isAsciiAlnum(QChar ch)
    {
        const ushort u = ch.unicode();
        return (u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z');
    }

    QString sanitizeModCode(const QString& value)
    {
        QString out;
        out.reserve(value.size());

        for (QChar ch : value)
        {
            if (isAsciiAlnum(ch)) out.append(ch);
        }

        return out;
    }

    bool isValidModCode(const QString& code)
    {
        if (code.size() < 4) return false;

        for (QChar ch : code)
        {
            if (!isAsciiAlnum(ch)) return false;
        }

        return true;
    }

    bool isWindowsReservedName(const QString& segment)
    {
        const int dot_idx = segment.indexOf(QLatin1Char('.'));
        const QString base
            = (dot_idx >= 0 ? segment.left(dot_idx) : segment).toUpper();

        if (base == QLatin1String("CON") || base == QLatin1String("PRN") || base == QLatin1String("AUX")
            || base == QLatin1String("NUL"))
        {
            return true;
        }

        if ((base.startsWith(QLatin1String("COM")) || base.startsWith(QLatin1String("LPT")))
            && base.size() == 4 && base[3] >= QLatin1Char('1') && base[3] <= QLatin1Char('9'))
        {
            return true;
        }

        return false;
    }

    bool validateDirectoryPath(const QString& raw_path,
                               bool allow_mod_code_placeholder,
                               QString* error_out = nullptr)
    {
        const QString trimmed = raw_path.trimmed();

        if (trimmed.isEmpty())
        {
            if (error_out) *error_out = QStringLiteral("Path cannot be empty.");
            return false;
        }

        QString normalized = trimmed;
        normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));

        QString rest = normalized;

#ifdef _WIN32
        if (rest.startsWith(QLatin1String("//")))
        {
            rest = rest.mid(2);
        }
        else if (rest.size() >= 2 && rest[1] == QLatin1Char(':'))
        {
            const ushort drv = rest[0].unicode();

            if (!((drv >= 'A' && drv <= 'Z') || (drv >= 'a' && drv <= 'z')))
            {
                if (error_out) *error_out = QStringLiteral("Invalid drive letter.");

                return false;
            }

            const QString drive_root = rest.left(2) + QLatin1Char('/');

            if (!QDir(drive_root).exists())
            {
                if (error_out) *error_out = QStringLiteral("Drive '%1' does not exist.").arg(rest.left(2));

                return false;
            }

            rest = rest.mid(2);
        }

        static const QString invalid_chars = QStringLiteral("*?\"<>|:");
        const QStringList segments         = rest.split(QLatin1Char('/'), Qt::SkipEmptyParts);

        for (int i = 0; i < segments.size(); ++i)
        {
            const QString& seg = segments[i];
            const bool is_last = (i == segments.size() - 1);

            if (allow_mod_code_placeholder && is_last
                && seg.compare(QLatin1String("<mod_code>"), Qt::CaseInsensitive) == 0)
            {
                continue;
            }

            for (QChar ch : seg)
            {
                if (ch.unicode() < 0x20 || invalid_chars.contains(ch))
                {
                    if (error_out)
                    {
                        *error_out = QStringLiteral("Path contains invalid character '%1'.").arg(ch);
                    }

                    return false;
                }
            }

            if (seg != QLatin1String(".") && seg != QLatin1String("..")
                && (seg.endsWith(QLatin1Char(' ')) || seg.endsWith(QLatin1Char('.'))))
            {
                if (error_out)
                {
                    *error_out = QStringLiteral("Path segment '%1' cannot end with a space or dot.").arg(seg);
                }

                return false;
            }

            if (isWindowsReservedName(seg))
            {
                if (error_out)
                {
                    *error_out = QStringLiteral("Path segment '%1' is a reserved Windows name.").arg(seg);
                }

                return false;
            }
        }
#else
        for (QChar ch : rest)
        {
            if (ch.unicode() < 0x20)
            {
                if (error_out) *error_out = QStringLiteral("Path contains invalid control character.");

                return false;
            }
        }

        if (!allow_mod_code_placeholder && rest.contains(QLatin1String("<mod_code>"), Qt::CaseInsensitive))
        {
            if (error_out) *error_out = QStringLiteral("Path still contains '<mod_code>' placeholder.");

            return false;
        }
#endif

        return true;
    }

    QString readIniString(const QSettings& settings, const QString& key)
    {
        const QVariant val = settings.value(key);
        return val.typeId() == QMetaType::QByteArray ? QString::fromUtf8(val.toByteArray()) : val.toString();
    }
}

PatchExtractorController::PatchExtractorController(Translator* translator, QObject* parent)
    : QObject{parent}
    , translator{translator}
{
    worker_pool.setMaxThreadCount(std::max(1, QThread::idealThreadCount()));

    ini_file_path = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("nemesis.ini"));
    loadSettings();

    if (this->translator)
    {
        connect(this->translator,
                &Translator::languageChanged,
                this,
                [this]()
                {
                    if (status_key.isEmpty()) return;

                    setStatusText(trKey(status_key, status_args, status_fallback));
                });
    }

    connect(&diff_model,
            &PatchExtractorModel::checkedStateChanged,
            this,
            [this](const QString& relative_path, bool checked)
            { saved_checked_states[relative_path] = checked; });
}

PatchExtractorController::~PatchExtractorController()
{
    shutting_down.store(true);
    scan_generation.fetch_add(1);
    worker_pool.clear();
    worker_pool.waitForDone();
    saveSettings();
}

void PatchExtractorController::loadSettings()
{
    QSettings settings(ini_file_path, QSettings::IniFormat);

    const int general_font_size = std::clamp(settings.value(QStringLiteral("FontSize"), font_size).toInt(), 8, 48);

    settings.beginGroup(QStringLiteral("PatchExtractor"));

    const QString orig = readIniString(settings, QStringLiteral("OriginalDirectory")).trimmed();
    const QString mod  = readIniString(settings, QStringLiteral("ModifiedDirectory")).trimmed();
    const QString out  = readIniString(settings, QStringLiteral("OutputDirectory")).trimmed();

    original_dir = orig.isEmpty() ? QString() : QDir::cleanPath(orig);
    modified_dir = mod.isEmpty() ? QString() : QDir::cleanPath(mod);

    mod_name     = readIniString(settings, QStringLiteral("ModName"));
    mod_code     = sanitizeModCode(readIniString(settings, QStringLiteral("ModCode")));
    mod_author   = readIniString(settings, QStringLiteral("Author"));
    mod_site     = readIniString(settings, QStringLiteral("Site"));
    mod_auto_ref = readIniString(settings, QStringLiteral("AutoRef"));

    if (!out.isEmpty())
    {
        output_base_dir       = stripModCodeSuffix(out);
        output_dir_customized = !output_base_dir.isEmpty();
    }

    syncOutputDir();

    if (settings.contains(QStringLiteral("FontSize")))
    {
        font_size = std::clamp(settings.value(QStringLiteral("FontSize"), general_font_size).toInt(), 8, 48);
    }
    else
    {
        font_size = general_font_size;
    }

    window_width     = std::max(660, settings.value(QStringLiteral("Width"), window_width).toInt());
    window_height    = std::max(620, settings.value(QStringLiteral("Height"), window_height).toInt());
    clear_output_dir    = settings.value(QStringLiteral("ClearOutputDir"), false).toBool();
    bundle_per_behavior = settings.value(QStringLiteral("BundlePerBehavior"), true).toBool();

    const QByteArray base64    = settings.value(QStringLiteral("ListData")).toByteArray();
    const QByteArray json_data = QByteArray::fromBase64(base64);
    const QJsonDocument doc    = QJsonDocument::fromJson(json_data);

    saved_checked_states.clear();

    if (doc.isArray())
    {
        const QJsonArray arr = doc.array();

        for (const QJsonValue& item : arr)
        {
            if (!item.isObject()) continue;

            const QJsonObject obj = item.toObject();
            const QString path    = obj.value(QStringLiteral("path")).toString();

            if (path.isEmpty()) continue;

            saved_checked_states.insert(path, obj.value(QStringLiteral("checked")).toBool(true));
        }
    }

    settings.endGroup();
}

void PatchExtractorController::saveSettings()
{
    if (ini_file_path.isEmpty()) return;

    QJsonArray list_data;
    const auto& current_entries = diff_model.allEntries();

    if (!current_entries.empty())
    {
        for (const auto& entry : current_entries)
        {
            if (!entry.error_message.isEmpty()) continue;

            QJsonObject obj;
            obj.insert(QStringLiteral("path"), entry.relative_path);
            obj.insert(QStringLiteral("checked"), entry.checked);
            list_data.append(obj);
        }
    }
    else
    {
        for (auto it = saved_checked_states.cbegin(); it != saved_checked_states.cend(); ++it)
        {
            QJsonObject obj;
            obj.insert(QStringLiteral("path"), it.key());
            obj.insert(QStringLiteral("checked"), it.value());
            list_data.append(obj);
        }
    }

    const QString list_data_str
        = list_data.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(list_data).toJson().toBase64());

    const QList<QPair<QString, QString>> entries = {
        {QStringLiteral("OriginalDirectory"), original_dir},
        {QStringLiteral("ModifiedDirectory"), modified_dir},
        {QStringLiteral("OutputDirectory"), output_dir},
        {QStringLiteral("ClearOutputDir"), clear_output_dir ? QStringLiteral("true") : QStringLiteral("false")},
        {QStringLiteral("BundlePerBehavior"),
         bundle_per_behavior ? QStringLiteral("true") : QStringLiteral("false")},
        {QStringLiteral("FontSize"), QString::number(font_size)},
        {QStringLiteral("Width"), QString::number(window_width)},
        {QStringLiteral("Height"), QString::number(window_height)},
        {QStringLiteral("ModName"), mod_name},
        {QStringLiteral("ModCode"), mod_code},
        {QStringLiteral("Author"), mod_author},
        {QStringLiteral("Site"), mod_site},
        {QStringLiteral("AutoRef"), mod_auto_ref},
        {QStringLiteral("ListData"), list_data_str},
    };

    IniFileHelper::writeSection(ini_file_path, QStringLiteral("PatchExtractor"), entries);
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
    syncOutputDir();
    saveSettings();

    if (!original_dir.isEmpty())
    {
        QString err;

        if (!validateDirectoryPath(original_dir, false, &err))
        {
            appendLog(trKey(QStringLiteral("nemesisx.log_invalid_orig_dir"),
                            {err},
                            QStringLiteral("Error: Invalid Original Directory — %1").arg(err)));
            return;
        }
    }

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
    saveSettings();

    if (!modified_dir.isEmpty())
    {
        QString err;

        if (!validateDirectoryPath(modified_dir, false, &err))
        {
            appendLog(trKey(QStringLiteral("nemesisx.log_invalid_mod_dir"),
                            {err},
                            QStringLiteral("Error: Invalid Modified Directory — %1").arg(err)));
            return;
        }
    }

    if (original_dir.isEmpty() || modified_dir.isEmpty()) return;

    startScan();
}

QString PatchExtractorController::outputDir() const
{
    return output_dir;
}

void PatchExtractorController::setOutputDir(const QString& dir)
{
    const QString trimmed = dir.trimmed();

    if (trimmed.isEmpty())
    {
        output_base_dir.clear();
        output_dir_customized = false;
        syncOutputDir();
        return;
    }

    output_base_dir       = stripModCodeSuffix(trimmed);
    output_dir_customized = !output_base_dir.isEmpty();
    syncOutputDir();
    saveSettings();

    QString err;

    if (!output_dir.isEmpty() && !validateDirectoryPath(output_dir, true, &err))
    {
        appendLog(trKey(QStringLiteral("nemesisx.log_invalid_out_dir"),
                        {err},
                        QStringLiteral("Error: Invalid Output Directory — %1").arg(err)));
    }
}

bool PatchExtractorController::clearOutputDir() const
{
    return clear_output_dir;
}

void PatchExtractorController::setClearOutputDir(bool value)
{
    if (clear_output_dir == value) return;

    clear_output_dir = value;
    emit clearOutputDirChanged();
    saveSettings();
}

bool PatchExtractorController::bundlePerBehavior() const
{
    return bundle_per_behavior;
}

void PatchExtractorController::setBundlePerBehavior(bool value)
{
    if (bundle_per_behavior == value) return;

    bundle_per_behavior = value;
    emit bundlePerBehaviorChanged();
    saveSettings();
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
    const QString sanitized = sanitizeModCode(value);

    if (mod_code == sanitized) return;

    mod_code = sanitized;
    emit modCodeChanged();
    syncOutputDir();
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

int PatchExtractorController::windowWidth() const
{
    return window_width;
}

void PatchExtractorController::setWindowWidth(int width)
{
    const int clamped = std::max(660, width);

    if (window_width == clamped) return;

    window_width = clamped;
    emit windowSizeChanged();
}

int PatchExtractorController::windowHeight() const
{
    return window_height;
}

void PatchExtractorController::setWindowHeight(int height)
{
    const int clamped = std::max(620, height);

    if (window_height == clamped) return;

    window_height = clamped;
    emit windowSizeChanged();
}

PatchExtractorModel* PatchExtractorController::diffModel()
{
    return &diff_model;
}

QString PatchExtractorController::browseDirectory(const QString& title, const QString& initial_dir)
{
    QString candidate = initial_dir;

    if (!candidate.isEmpty() && !QDir(candidate).exists())
    {
        const QString stripped = stripModCodeSuffix(candidate);

        if (!stripped.isEmpty() && QDir(stripped).exists())
        {
            candidate = stripped;
        }
    }

    const QString start_dir = !candidate.isEmpty() && QDir(candidate).exists()
                                  ? candidate
                                  : (!original_dir.isEmpty() ? original_dir : QDir::homePath());
    const QString selected
        = QFileDialog::getExistingDirectory(nullptr, title, start_dir, QFileDialog::ShowDirsOnly);
    return selected.isEmpty() ? QString() : QDir::cleanPath(selected);
}

bool PatchExtractorController::isValidDirectoryPath(const QString& path,
                                                    bool allow_mod_code_placeholder) const
{
    return validateDirectoryPath(path, allow_mod_code_placeholder);
}

QString PatchExtractorController::stripModCodeSuffix(const QString& dir) const
{
    QString cleaned = QDir::cleanPath(dir.trimmed());

    if (cleaned.isEmpty()) return {};

    const QString placeholder = QStringLiteral("/<mod_code>");

    if (cleaned.endsWith(placeholder, Qt::CaseInsensitive))
    {
        cleaned.chop(placeholder.size());
        return QDir::cleanPath(cleaned);
    }

    if (!mod_code.isEmpty())
    {
        const QString suffix = QStringLiteral("/") + mod_code;

        if (cleaned.endsWith(suffix, Qt::CaseInsensitive))
        {
            cleaned.chop(suffix.size());
            return QDir::cleanPath(cleaned);
        }
    }

    return cleaned;
}

QString PatchExtractorController::resolvedOutputDir() const
{
    if (output_base_dir.isEmpty()) return {};

    const QString folder_name = mod_code.isEmpty() ? QStringLiteral("<mod_code>") : mod_code;
    return QDir::cleanPath(output_base_dir + QStringLiteral("/") + folder_name);
}

void PatchExtractorController::syncOutputDir()
{
    if (!output_dir_customized && !original_dir.isEmpty())
    {
        output_base_dir = QDir::cleanPath(original_dir + QStringLiteral("/nemesis_engine/mods"));
    }

    const QString updated = resolvedOutputDir();

    if (output_dir == updated) return;

    output_dir = updated;
    emit outputDirChanged();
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

QString PatchExtractorController::trKey(const QString& key,
                                        const QStringList& args,
                                        const QString& fallback) const
{
    return translator ? translator->translateWithFallback(key, args, fallback) : fallback;
}

void PatchExtractorController::setStatusKey(const QString& key,
                                            const QStringList& args,
                                            const QString& fallback)
{
    status_key      = key;
    status_args     = args;
    status_fallback = fallback;
    setStatusText(trKey(key, args, fallback));
}

void PatchExtractorController::updateScanStatusText()
{
    if (total_scanned == 0)
    {
        setStatusKey(QStringLiteral("nemesisx.status_no_matches"),
                     {},
                     QStringLiteral("No matched .nemx / .hkx pairs found"));
        return;
    }

    if (completed_scanned < total_scanned)
    {
        const QString c = QString::number(completed_scanned);
        const QString t = QString::number(total_scanned);
        setStatusKey(QStringLiteral("nemesisx.status_diffing"),
                     {c, t},
                     QStringLiteral("Diffing async · %1 / %2 ready").arg(c, t));
    }
    else
    {
        const QString n = QString::number(diff_model.rowCount());
        setStatusKey(QStringLiteral("nemesisx.status_scan_complete"),
                     {n},
                     QStringLiteral("Delta scan complete · %1 with diffs").arg(n));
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
        setStatusKey(QStringLiteral("nemesisx.status_select_dirs"),
                     {},
                     QStringLiteral("Select Original (Data) and Modified directories"));
        return;
    }

    const std::filesystem::path orig_root = toFsPath(original_dir);
    const std::filesystem::path mod_root  = toFsPath(modified_dir);
    const std::string effective_mod_code
        = mod_code.isEmpty() ? std::string("mod") : mod_code.toUtf8().toStdString();

    setScanning(true);

    struct ScannedFile
    {
        QString display_rel;
        std::filesystem::path orig_path;
        std::filesystem::path mod_path;
        std::filesystem::path rel_fs_path;
    };

    worker_pool.start(
        [this, gen, orig_root, mod_root, effective_mod_code]()
        {
            if (shutting_down.load() || scan_generation.load() != gen) return;

            std::error_code ec;

            if (!std::filesystem::is_directory(orig_root, ec) || !std::filesystem::is_directory(mod_root, ec))
            {
                QMetaObject::invokeMethod(
                    this,
                    [this, gen]()
                    {
                        if (scan_generation.load() != gen) return;

                        setScanning(false);
                        setStatusKey(QStringLiteral("nemesisx.status_invalid_dir"),
                                     {},
                                     QStringLiteral("Invalid directory path"));
                        appendLog(trKey(QStringLiteral("nemesisx.log_dirs_not_exist"),
                                        {},
                                        QStringLiteral("Error: Original or Modified directory does not exist.")));
                    },
                    Qt::QueuedConnection);
                return;
            }

            Vec<ScannedFile> scanned;
            int unmatched_hkx = 0;
            const std::filesystem::path orig_meshes_parent = parentBeforeMeshes(orig_root);

            for (auto it = std::filesystem::recursive_directory_iterator(
                     mod_root, std::filesystem::directory_options::skip_permission_denied, ec);
                 !ec && it != std::filesystem::recursive_directory_iterator();
                 it.increment(ec))
            {
                if (shutting_down.load() || scan_generation.load() != gen) return;

                if (!it->is_regular_file(ec)) continue;

                const std::filesystem::path mod_file = it->path();

                if (!isHkxExtension(mod_file)) continue;

                const std::filesystem::path rel = std::filesystem::relative(mod_file, mod_root, ec);

                if (ec || rel.empty()) continue;

                std::filesystem::path matched_rel = rel;
                std::filesystem::path orig_file   = orig_root / rel;
                orig_file.replace_extension(".nemx");

                bool matched = std::filesystem::is_regular_file(orig_file, ec);

                if (!matched)
                {
                    const std::filesystem::path meshes_rel = relativeFromMeshes(mod_file);

                    if (!meshes_rel.empty())
                    {
                        std::filesystem::path candidate = orig_root / meshes_rel;
                        candidate.replace_extension(".nemx");

                        if (std::filesystem::is_regular_file(candidate, ec))
                        {
                            orig_file   = std::move(candidate);
                            matched_rel = meshes_rel;
                            matched     = true;
                        }
                        else if (!orig_meshes_parent.empty())
                        {
                            candidate = orig_meshes_parent / meshes_rel;
                            candidate.replace_extension(".nemx");

                            if (std::filesystem::is_regular_file(candidate, ec))
                            {
                                orig_file   = std::move(candidate);
                                matched_rel = meshes_rel;
                                matched     = true;
                            }
                        }
                    }
                }
                else if (!startsWithMeshes(matched_rel))
                {
                    const std::filesystem::path meshes_rel = relativeFromMeshes(mod_file);

                    if (!meshes_rel.empty())
                    {
                        matched_rel = meshes_rel;
                    }
                }

                if (!matched)
                {
                    ++unmatched_hkx;
                    continue;
                }

                scanned.push_back({toDisplayRelPath(matched_rel), std::move(orig_file), mod_file, matched_rel});
            }

            if (shutting_down.load() || scan_generation.load() != gen) return;

            auto shared_scanned = std::make_shared<Vec<ScannedFile>>(std::move(scanned));

            QMetaObject::invokeMethod(
                this,
                [this, gen, shared_scanned, unmatched_hkx, effective_mod_code]()
                {
                    if (shutting_down.load() || scan_generation.load() != gen) return;

                    struct PendingPair
                    {
                        uint64_t entry_id;
                        QString display_rel;
                        std::filesystem::path orig_path;
                        std::filesystem::path mod_path;
                    };

                    Vec<PendingPair> pairs;
                    pairs.reserve(shared_scanned->size());

                    for (const auto& item : *shared_scanned)
                    {
                        const bool initial_checked = saved_checked_states.value(item.display_rel, true);
                        const uint64_t id          = diff_model.addLoadingEntry(
                            item.display_rel, item.orig_path, item.mod_path, item.rel_fs_path, initial_checked);
                        pairs.push_back({id, item.display_rel, item.orig_path, item.mod_path});
                    }

                    total_scanned     = static_cast<int>(pairs.size());
                    completed_scanned = 0;
                    emit scanProgressChanged();

                    if (pairs.empty())
                    {
                        setScanning(false);
                        updateScanStatusText();
                        const QString u = QString::number(unmatched_hkx);
                        appendLog(trKey(
                            QStringLiteral("nemesisx.log_no_matches"),
                            {u},
                            QStringLiteral("No .hkx files in Modified Dir matched a .nemx in Original Dir (%1 unmatched).")
                                .arg(u)));
                        return;
                    }

                    setScanning(true);
                    updateScanStatusText();
                    {
                        const QString t = QString::number(total_scanned);
                        const QString u = QString::number(unmatched_hkx);
                        appendLog(trKey(
                            QStringLiteral("nemesisx.log_matched_files"),
                            {t, u},
                            QStringLiteral("Matched %1 Havok file(s) against .nemx originals (%2 unmatched skipped). Running async DeltaSerializer...")
                                .arg(t, u)));
                    }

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
                                                const QString n = QString::number(new_count);
                                                const QString m = QString::number(mod_count);
                                                appendLog(trKey(
                                                    QStringLiteral("nemesisx.log_diff_ready"),
                                                    {pair.display_rel, n, m},
                                                    QStringLiteral("Diff ready: %1 (+%2 new, %3 mod)")
                                                        .arg(pair.display_rel, n, m)));
                                            }

                                            if (completed_scanned >= total_scanned)
                                            {
                                                setScanning(false);
                                                const QString rc = QString::number(diff_model.rowCount());
                                                appendLog(trKey(
                                                    QStringLiteral("nemesisx.log_scan_finished"),
                                                    {rc},
                                                    QStringLiteral("Delta scan finished: %1 file(s) with patches.").arg(rc)));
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
                },
                Qt::QueuedConnection);
        });
}

void PatchExtractorController::extractPatches()
{
    if (is_scanning || is_extracting) return;

    if (!isValidModCode(mod_code))
    {
        appendLog(trKey(
            QStringLiteral("nemesisx.log_invalid_mod_code"),
            {},
            QStringLiteral("Error: Enter a valid alphanumeric Mod Code (minimum 4 characters) in Patch Info before extracting.")));
        emit extractionFinished(false, QStringLiteral("Mod Code must be at least 4 alphanumeric characters."));
        return;
    }

    QString path_err;

    if (!validateDirectoryPath(output_dir, false, &path_err))
    {
        appendLog(trKey(QStringLiteral("nemesisx.log_invalid_out_dir"),
                        {path_err},
                        QStringLiteral("Error: Invalid Output Directory — %1").arg(path_err)));
        emit extractionFinished(false, QStringLiteral("Invalid Output Directory: %1").arg(path_err));
        return;
    }

    Vec<PatchFileEntry> selected = diff_model.checkedEntries();

    if (selected.empty())
    {
        appendLog(trKey(QStringLiteral("nemesisx.log_nothing_selected"),
                        {},
                        QStringLiteral("Nothing selected to extract.")));
        emit extractionFinished(false, QStringLiteral("No checked diff results to extract."));
        return;
    }

    setExtracting(true);
    setExtractProgress(0.0);
    {
        const QString sc = QString::number(selected.size());
        setStatusKey(QStringLiteral("nemesisx.status_extracting"),
                     {sc},
                     QStringLiteral("Extracting %1 patch set(s)...").arg(sc));
    }

    const std::filesystem::path out_root  = toFsPath(output_dir);
    const std::filesystem::path orig_root = toFsPath(original_dir);
    const std::filesystem::path mod_root  = toFsPath(modified_dir);
    const bool should_clear_output        = clear_output_dir;
    const bool should_bundle_per_behavior = bundle_per_behavior;
    const std::string target_mod_code     = mod_code.toUtf8().toStdString();
    const std::string info_name           = mod_name.isEmpty() ? target_mod_code : mod_name.toUtf8().toStdString();
    const std::string info_author         = mod_author.toUtf8().toStdString();
    const std::string info_site           = mod_site.toUtf8().toStdString();
    const std::string info_auto           = mod_auto_ref.toUtf8().toStdString();

    if (should_clear_output)
    {
        std::error_code ec;
        const auto canon_out  = std::filesystem::weakly_canonical(out_root, ec);
        const auto canon_orig = std::filesystem::weakly_canonical(orig_root, ec);
        const auto canon_mod  = std::filesystem::weakly_canonical(mod_root, ec);

        if (canon_out.empty() || canon_out == canon_out.root_path() || canon_out == canon_orig
            || canon_out == canon_mod)
        {
            setExtracting(false);
            setStatusKey(QStringLiteral("nemesisx.status_blocked"),
                         {},
                         QStringLiteral("Extraction blocked"));
            appendLog(trKey(
                QStringLiteral("nemesisx.log_refuse_clear"),
                {},
                QStringLiteral("Error: Refusing to clear Output Directory because it is a root path or matches Original/Modified Dir.")));
            emit extractionFinished(false, QStringLiteral("Unsafe Output Directory for clearing."));
            return;
        }
    }

    {
        const QString sc = QString::number(selected.size());
        appendLog(trKey(QStringLiteral("nemesisx.log_extracting_files"),
                        {sc, output_dir},
                        QStringLiteral("Extracting %1 Havok file(s) to %2...").arg(sc, output_dir)));
    }

    worker_pool.start(
        [this,
         selected = std::move(selected),
         out_root,
         should_clear_output,
         should_bundle_per_behavior,
         target_mod_code,
         info_name,
         info_author,
         info_site,
         info_auto]()
        {
            if (shutting_down.load()) return;

            try
            {
                if (should_clear_output && std::filesystem::exists(out_root))
                {
                    for (const auto& item : std::filesystem::directory_iterator(out_root))
                    {
                        std::filesystem::remove_all(item.path());
                    }

                    QMetaObject::invokeMethod(
                        this,
                        [this]()
                        {
                            appendLog(trKey(QStringLiteral("nemesisx.log_cleared_output"),
                                            {},
                                            QStringLiteral("Cleared existing files in Output Directory.")));
                        },
                        Qt::QueuedConnection);
                }

                std::error_code dir_ec;
                std::filesystem::create_directories(out_root, dir_ec);

                if (dir_ec)
                {
                    throw std::runtime_error("Failed to create output directory: " + dir_ec.message());
                }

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

                    if (should_bundle_per_behavior)
                    {
                        std::filesystem::path target_file = out_root / entry.rel_fs_path;
                        target_file.replace_extension(".nemx");

                        if (target_file.has_parent_path())
                        {
                            std::filesystem::create_directories(target_file.parent_path(), dir_ec);

                            if (dir_ec)
                            {
                                throw std::runtime_error("Failed to create patch directory: " + dir_ec.message());
                            }
                        }

                        delta->SaveToFile(target_file);
                    }
                    else
                    {
                        std::filesystem::path target_dir = out_root / entry.rel_fs_path;
                        target_dir.replace_extension("");
                        std::filesystem::create_directories(target_dir, dir_ec);

                        if (dir_ec)
                        {
                            throw std::runtime_error("Failed to create patch directory: " + dir_ec.message());
                        }

                        delta->Save(target_dir);
                    }
                    written_patches += delta->GetPatches().size();

                    const double progress = static_cast<double>(i + 1) / static_cast<double>(total);
                    const QString rel     = entry.relative_path;
                    const size_t count    = delta->GetPatches().size();

                    QMetaObject::invokeMethod(
                        this,
                        [this, progress, rel, count, should_bundle_per_behavior]()
                        {
                            setExtractProgress(progress);
                            const QString c = QString::number(count);
                            if (should_bundle_per_behavior)
                            {
                                appendLog(trKey(QStringLiteral("nemesisx.log_saved_file_bundled"),
                                                {rel, c},
                                                QStringLiteral("Saved %1 (%2 node patch(es))").arg(rel, c)));
                            }
                            else
                            {
                                appendLog(trKey(QStringLiteral("nemesisx.log_saved_file"),
                                                {rel, c},
                                                QStringLiteral("Saved %1 (%2 .nemx patch file(s))").arg(rel, c)));
                            }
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

                const QString summary
                    = should_bundle_per_behavior
                          ? QStringLiteral("Done! Wrote info.ini and %1 .nemx file(s) (%2 node patch(es)).")
                                .arg(total)
                                .arg(written_patches)
                          : QStringLiteral(
                                "Done! Wrote info.ini and %1 .nemx patch file(s) across %2 Havok file(s).")
                                .arg(written_patches)
                                .arg(total);

                QMetaObject::invokeMethod(
                    this,
                    [this, summary]()
                    {
                        setExtractProgress(1.0);
                        setExtracting(false);
                        setStatusKey(QStringLiteral("nemesisx.status_complete"),
                                     {},
                                     QStringLiteral("Extraction complete"));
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
                        setStatusKey(QStringLiteral("nemesisx.status_failed"),
                                     {},
                                     QStringLiteral("Extraction failed"));
                        appendLog(trKey(QStringLiteral("nemesisx.log_extraction_error"),
                                        {err},
                                        QStringLiteral("Extraction error: %1").arg(err)));
                        emit extractionFinished(false, err);
                    },
                    Qt::QueuedConnection);
            }
        });
}
