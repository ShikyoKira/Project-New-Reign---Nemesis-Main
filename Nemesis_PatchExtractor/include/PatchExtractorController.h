#pragma once

#include <atomic>

#include <QHash>
#include <QObject>
#include <QString>
#include <QThreadPool>

#include "PatchExtractorModel.h"

class Translator;

class PatchExtractorController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString originalDir READ originalDir WRITE setOriginalDir NOTIFY originalDirChanged)
    Q_PROPERTY(QString modifiedDir READ modifiedDir WRITE setModifiedDir NOTIFY modifiedDirChanged)
    Q_PROPERTY(QString outputDir READ outputDir WRITE setOutputDir NOTIFY outputDirChanged)
    Q_PROPERTY(bool clearOutputDir READ clearOutputDir WRITE setClearOutputDir NOTIFY clearOutputDirChanged)
    Q_PROPERTY(bool bundlePerBehavior READ bundlePerBehavior WRITE setBundlePerBehavior NOTIFY bundlePerBehaviorChanged)

    Q_PROPERTY(QString modName READ modName WRITE setModName NOTIFY modNameChanged)
    Q_PROPERTY(QString modCode READ modCode WRITE setModCode NOTIFY modCodeChanged)
    Q_PROPERTY(QString author READ author WRITE setAuthor NOTIFY authorChanged)
    Q_PROPERTY(QString site READ site WRITE setSite NOTIFY siteChanged)
    Q_PROPERTY(QString autoRef READ autoRef WRITE setAutoRef NOTIFY autoRefChanged)

    Q_PROPERTY(bool scanning READ isScanning NOTIFY scanningChanged)
    Q_PROPERTY(bool extracting READ isExtracting NOTIFY extractingChanged)
    Q_PROPERTY(int totalScanned READ totalScanned NOTIFY scanProgressChanged)
    Q_PROPERTY(int completedScanned READ completedScanned NOTIFY scanProgressChanged)
    Q_PROPERTY(double extractProgress READ extractProgress NOTIFY extractProgressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(int fontSize READ fontSize CONSTANT)
    Q_PROPERTY(int windowWidth READ windowWidth WRITE setWindowWidth NOTIFY windowSizeChanged)
    Q_PROPERTY(int windowHeight READ windowHeight WRITE setWindowHeight NOTIFY windowSizeChanged)
    Q_PROPERTY(PatchExtractorModel* diffModel READ diffModel CONSTANT)

public:
    explicit PatchExtractorController(Translator* translator = nullptr, QObject* parent = nullptr);
    ~PatchExtractorController() override;

    QString originalDir() const;
    void setOriginalDir(const QString& dir);

    QString modifiedDir() const;
    void setModifiedDir(const QString& dir);

    QString outputDir() const;
    void setOutputDir(const QString& dir);

    bool clearOutputDir() const;
    void setClearOutputDir(bool value);

    bool bundlePerBehavior() const;
    void setBundlePerBehavior(bool value);

    QString modName() const;
    void setModName(const QString& value);

    QString modCode() const;
    void setModCode(const QString& value);

    QString author() const;
    void setAuthor(const QString& value);

    QString site() const;
    void setSite(const QString& value);

    QString autoRef() const;
    void setAutoRef(const QString& value);

    bool isScanning() const;
    bool isExtracting() const;
    int totalScanned() const;
    int completedScanned() const;
    double extractProgress() const;
    QString statusText() const;
    int fontSize() const;
    int windowWidth() const;
    void setWindowWidth(int width);
    int windowHeight() const;
    void setWindowHeight(int height);
    PatchExtractorModel* diffModel();

    Q_INVOKABLE QString browseDirectory(const QString& title, const QString& initial_dir);
    Q_INVOKABLE bool isValidDirectoryPath(const QString& path, bool allow_mod_code_placeholder = false) const;
    Q_INVOKABLE void startScan();
    Q_INVOKABLE void extractPatches();

signals:
    void originalDirChanged();
    void modifiedDirChanged();
    void outputDirChanged();
    void clearOutputDirChanged();
    void bundlePerBehaviorChanged();
    void modNameChanged();
    void modCodeChanged();
    void authorChanged();
    void siteChanged();
    void autoRefChanged();
    void scanningChanged();
    void extractingChanged();
    void scanProgressChanged();
    void extractProgressChanged();
    void statusTextChanged();
    void windowSizeChanged();
    void logMessage(const QString& line);
    void extractionFinished(bool success, const QString& summary);

private:
    void loadSettings();
    void saveSettings();
    QString stripModCodeSuffix(const QString& dir) const;
    QString resolvedOutputDir() const;
    void syncOutputDir();
    void setScanning(bool value);
    void setExtracting(bool value);
    void setExtractProgress(double value);
    void setStatusText(const QString& text);
    void setStatusKey(const QString& key, const QStringList& args, const QString& fallback);
    QString trKey(const QString& key, const QStringList& args, const QString& fallback) const;
    void updateScanStatusText();
    void appendLog(const QString& message);

    Translator* translator = nullptr;
    QString status_key;
    QStringList status_args;
    QString status_fallback;
    PatchExtractorModel diff_model;
    QThreadPool worker_pool;

    QString original_dir;
    QString modified_dir;
    QString output_base_dir;
    QString output_dir;
    bool output_dir_customized = false;
    bool clear_output_dir      = false;
    bool bundle_per_behavior   = true;

    QString mod_name;
    QString mod_code;
    QString mod_author;
    QString mod_site;
    QString mod_auto_ref;

    bool is_scanning         = false;
    bool is_extracting       = false;
    int total_scanned        = 0;
    int completed_scanned    = 0;
    double extract_progress  = 0.0;
    int font_size            = 14;
    int window_width         = 710;
    int window_height        = 680;
    QString status_text      = QStringLiteral("Select Original (Data) and Modified directories");
    QString ini_file_path;
    QHash<QString, bool> saved_checked_states;

    std::atomic<uint64_t> scan_generation{0};
    std::atomic<bool> shutting_down{false};
};
