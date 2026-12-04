#pragma once

#include <atomic>

#include <QObject>
#include <QString>
#include <QThreadPool>

#include "PatchExtractorModel.h"

class PatchExtractorController : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString originalDir READ originalDir WRITE setOriginalDir NOTIFY originalDirChanged)
    Q_PROPERTY(QString modifiedDir READ modifiedDir WRITE setModifiedDir NOTIFY modifiedDirChanged)
    Q_PROPERTY(QString outputDir READ outputDir WRITE setOutputDir NOTIFY outputDirChanged)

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
    Q_PROPERTY(PatchExtractorModel* diffModel READ diffModel CONSTANT)

public:
    explicit PatchExtractorController(QObject* parent = nullptr);
    ~PatchExtractorController() override;

    QString originalDir() const;
    void setOriginalDir(const QString& dir);

    QString modifiedDir() const;
    void setModifiedDir(const QString& dir);

    QString outputDir() const;
    void setOutputDir(const QString& dir);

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
    PatchExtractorModel* diffModel();

    Q_INVOKABLE QString browseDirectory(const QString& title, const QString& initial_dir);
    Q_INVOKABLE void startScan();
    Q_INVOKABLE void extractPatches();

signals:
    void originalDirChanged();
    void modifiedDirChanged();
    void outputDirChanged();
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
    void logMessage(const QString& line);
    void extractionFinished(bool success, const QString& summary);

private:
    void syncDefaultOutputDir();
    void setScanning(bool value);
    void setExtracting(bool value);
    void setExtractProgress(double value);
    void setStatusText(const QString& text);
    void updateScanStatusText();
    void appendLog(const QString& message);

    PatchExtractorModel diff_model;
    QThreadPool worker_pool;

    QString original_dir;
    QString modified_dir;
    QString output_dir;
    bool output_dir_customized = false;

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
    QString status_text      = QStringLiteral("Select Original (Data) and Modified directories");

    std::atomic<uint64_t> scan_generation{0};
    std::atomic<bool> shutting_down{false};
};
