#pragma once

#include <atomic>
#include <mutex>
#include <QObject>
#include <QProcess>
#include <QThread>

class Translator;
class ProcessWorker;

class AppLauncher : public QObject
{
    Q_OBJECT
public:
    explicit AppLauncher(Translator* translator = nullptr, QObject* parent = nullptr);
    ~AppLauncher();

    Q_INVOKABLE void launchProgram(const QString& program_path, const QStringList& args, bool is_preload);
    Q_INVOKABLE void writeToProgram(const QStringList& args);
    Q_INVOKABLE bool isRunning() const;

    void readFormattedOutput(const QString& output);

private:
    bool tryHandleJsonLine(const QString& line, QString& batched_output);
    void flushInputBufferIfReady();

signals:
    void outputReceived(const QString& output);
    void errorReceived(const QString& error);
    void finishedReceived();
    void readyReceived();
    void progressUp(int step, int max);

private slots:
    void onStdoutReady(const QString& output);
    void onStderrReady(const QString& error);
    void onProcessStarted();
    void onProcessFailedToStart(const QString& program_path);
    void runFinished(int exit_code, QProcess::ExitStatus exit_status);

public slots:
    void quitRunningProcess();

private:
    Translator* translator;
    QThread process_thread;
    ProcessWorker* worker;
    QString current_program_path;
    QString output_buffer;
    QString pending_line;
    QByteArray input_buffer;
    std::chrono::high_resolution_clock::time_point start_time;
    std::mutex read_mutex;
    std::atomic<bool> is_running{false};
    bool is_started;
    bool is_read_ready;
    bool has_error;
    bool engine_ready;
};
