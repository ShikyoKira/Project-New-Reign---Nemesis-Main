#include <memory>
#include <QDebug>
#include <QDir>
#include <iostream>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QTextStream>
#include <QRegularExpression>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include "AppLauncher.h"
#include "Translator.h"

class ProcessWorker : public QObject
{
    Q_OBJECT
public:
    explicit ProcessWorker(QObject* parent = nullptr)
        : QObject(parent)
    {
    }

public slots:
    void startProcess(const QString& program_path, const QStringList& args)
    {
        ensureProcess();
        current_program_path = program_path;
        process->start(QDir::toNativeSeparators(program_path), args);
    }

    void writeInput(const QByteArray& data)
    {
        if (process && process->isWritable())
        {
            process->write(data);
        }
    }

    void killProcess()
    {
        if (!process || process->state() == QProcess::NotRunning) return;

        process->disconnect(this);

#ifdef Q_OS_WIN
        // QProcess::terminate() posts WM_CLOSE, which is ignored by console processes like Nemesis_Engine.
        process->kill();
        process->waitForFinished(500);
#else
        process->terminate();

        if (!process->waitForFinished(1000))
        {
            process->kill();
            process->waitForFinished(500);
        }
#endif
    }

signals:
    void stdoutReady(const QString& output);
    void stderrReady(const QString& error);
    void processStarted();
    void processFailedToStart(const QString& program_path);
    void processFinished(int exit_code, QProcess::ExitStatus exit_status);

private:
    void ensureProcess()
    {
        if (process) return;

        process = new QProcess(this);
#ifdef Q_OS_WIN
        process->setCreateProcessArgumentsModifier(
            [](QProcess::CreateProcessArguments* args) { args->flags |= BELOW_NORMAL_PRIORITY_CLASS; });
#endif
        connect(process, &QProcess::readyReadStandardOutput, this, [this]() {
            QString out = process->readAllStandardOutput();
            if (!out.isEmpty()) emit stdoutReady(out);
        });
        connect(process, &QProcess::readyReadStandardError, this, [this]() {
            QString err = process->readAllStandardError();
            if (!err.isEmpty()) emit stderrReady(err);
        });
        connect(process, &QProcess::started, this, &ProcessWorker::processStarted);
        connect(process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
            {
                emit processFailedToStart(current_program_path);
            }
        });
        connect(process, &QProcess::finished, this, &ProcessWorker::processFinished);
    }

    QProcess* process = nullptr;
    QString current_program_path;
};

AppLauncher::AppLauncher(Translator* translator, QObject* parent)
    : QObject{parent}
    , translator{translator}
    , worker{new ProcessWorker()}
    , is_started{false}
    , is_read_ready{false}
    , has_error{false}
    , engine_ready{false}
{
    worker->moveToThread(&process_thread);

    connect(&process_thread, &QThread::finished, worker, &QObject::deleteLater);
    connect(worker, &ProcessWorker::stdoutReady, this, &AppLauncher::onStdoutReady, Qt::QueuedConnection);
    connect(worker, &ProcessWorker::stderrReady, this, &AppLauncher::onStderrReady, Qt::QueuedConnection);
    connect(worker, &ProcessWorker::processStarted, this, &AppLauncher::onProcessStarted, Qt::QueuedConnection);
    connect(worker,
            &ProcessWorker::processFailedToStart,
            this,
            &AppLauncher::onProcessFailedToStart,
            Qt::QueuedConnection);
    connect(worker, &ProcessWorker::processFinished, this, &AppLauncher::runFinished, Qt::QueuedConnection);

    process_thread.start();
}

AppLauncher::~AppLauncher()
{
    quitRunningProcess();
}

void AppLauncher::launchProgram(const QString& program_path, const QStringList& args, bool is_preload)
{
    is_read_ready = !is_preload;
    has_error     = false;
    engine_ready  = false;
    is_started    = false;
    is_running.store(true, std::memory_order_release);
    output_buffer.clear();
    pending_line.clear();
    input_buffer.clear();

    std::string args_str;

    for (int i = 0; i < args.count(); ++i)
    {
        if (args[i].contains(" "))
        {
            args_str.append("\"" + args[i].toStdString() + "\"");
        }
        else
        {
            args_str.append(args[i].toStdString());
        }

        if (i + 1 != args.count())
        {
            args_str.append(" ");
        }
    }

    qDebug() << "Starting program: \"" << program_path << "\" " << args_str;

    current_program_path = program_path;
    QMetaObject::invokeMethod(
        worker,
        [w = worker, program_path, args]() { w->startProcess(program_path, args); },
        Qt::QueuedConnection);
}

void AppLauncher::onProcessStarted()
{
    is_started = true;
    flushInputBufferIfReady();
}

void AppLauncher::onProcessFailedToStart(const QString& program_path)
{
    is_started = false;
    is_running.store(false, std::memory_order_release);
    qWarning() << "Failed to start program: " << program_path;
    input_buffer.clear();
    emit finishedReceived();
}

Q_INVOKABLE void AppLauncher::writeToProgram(const QStringList& args)
{
    if (!is_running.load(std::memory_order_acquire)) return;

    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::high_resolution_clock::now().time_since_epoch());
    auto ms_str = std::to_string(duration.count());

    if (args.isEmpty())
    {
        input_buffer = QString::fromStdString(ms_str).toUtf8();
    }
    else
    {
        input_buffer = args.join(' ').append(" " + ms_str).toUtf8();
    }

    std::scoped_lock<std::mutex> lock(read_mutex);
    is_read_ready = true;

    if (!output_buffer.isEmpty())
    {
        QString buffered = std::move(output_buffer);
        output_buffer.clear();
        readFormattedOutput(buffered);
    }

    flushInputBufferIfReady();
}

Q_INVOKABLE bool AppLauncher::isRunning() const
{
    return is_running.load(std::memory_order_acquire);
}

void AppLauncher::flushInputBufferIfReady()
{
    if (!engine_ready || !is_started || input_buffer.isEmpty()) return;

    QByteArray payload = input_buffer + "\n";
    input_buffer.clear();
    engine_ready = false;

    QMetaObject::invokeMethod(
        worker,
        [w = worker, payload]() { w->writeInput(payload); },
        Qt::QueuedConnection);
}

bool AppLauncher::tryHandleJsonLine(const QString& line, QString& batched_output)
{
    QString trimmed = line.trimmed();

    if (!trimmed.startsWith('{') || !trimmed.endsWith('}')) return false;

    QJsonParseError parse_err;
    QJsonDocument doc = QJsonDocument::fromJson(trimmed.toUtf8(), &parse_err);

    if (parse_err.error != QJsonParseError::NoError || !doc.isObject()) return false;

    QJsonObject obj = doc.object();

    if (!obj.contains("type") || !obj["type"].isString()) return false;

    QString type = obj["type"].toString();

    if (type == "progress")
    {
        if (!has_error)
        {
            int step = obj["step"].toInt();
            int max  = obj["max"].toInt();
            qDebug() << step << " / " << max;
            emit progressUp(step, max);
        }

        return true;
    }

    if (type == "ready")
    {
        engine_ready = true;
        emit readyReceived();
        flushInputBufferIfReady();
        return true;
    }

    auto resolveJsonMessage = [this, &obj]() -> QString
    {
        QString fallback = obj["message"].toString();

        if (translator && obj.contains("key") && obj["key"].isString())
        {
            QString key = obj["key"].toString();
            QStringList args;

            if (obj.contains("args") && obj["args"].isArray())
            {
                const QJsonArray arr = obj["args"].toArray();
                args.reserve(arr.size());

                for (const QJsonValue& val : arr)
                {
                    args.append(val.toString());
                }
            }

            return translator->translateWithFallback(key, args, fallback);
        }

        return fallback;
    };

    if (type == "error")
    {
        if (!batched_output.isEmpty())
        {
            emit outputReceived(batched_output);
            batched_output.clear();
        }

        has_error   = true;
        QString msg = resolveJsonMessage();

        if (!msg.endsWith('\n'))
        {
            msg.append('\n');
        }

        emit errorReceived(msg);
        return true;
    }

    if (type == "log")
    {
        QString msg = resolveJsonMessage();

        if (!msg.endsWith('\n'))
        {
            msg.append('\n');
        }

        batched_output.append(msg);
        return true;
    }

    return type == "result";
}

void AppLauncher::readFormattedOutput(const QString& output)
{
    static const QRegularExpression progress_rgx("\\x1b\\[999P(\\d+) / (\\d+)\\x1b\\[999E\\r?\\n");
    QString combined = pending_line + output;
    pending_line.clear();
    QString batched_output;
    int pos = 0;

    while (pos < combined.length())
    {
        QRegularExpressionMatch match = progress_rgx.match(combined, pos);

        if (match.hasMatch() && match.capturedStart() == pos)
        {
            if (!has_error)
            {
                // Extract and process the progress number
                int step = match.captured(1).toInt();
                int max  = match.captured(2).toInt();
                emit progressUp(step, max);
            }

            // Advance position past the matched progress indicator
            pos = match.capturedEnd();
        }
        else
        {
            int newlineIndex = combined.indexOf('\n', pos);

            if (newlineIndex == -1)
            {
                QString tail = combined.mid(pos);

                if (tail.startsWith("Mod Codes: "))
                {
                    engine_ready = true;
                    flushInputBufferIfReady();
                }
                else
                {
                    pending_line = tail;
                }

                break;
            }

            QString regularLine = combined.mid(pos, newlineIndex - pos + 1);
            regularLine.replace("\r\n", "\n");

            if (tryHandleJsonLine(regularLine, batched_output))
            {
                pos = newlineIndex + 1;
                continue;
            }

            if (regularLine.startsWith("Mod Codes: "))
            {
                engine_ready = true;
                flushInputBufferIfReady();
            }
            else
            {
                if (regularLine.startsWith("[ERROR]"))
                {
                    if (!batched_output.isEmpty())
                    {
                        emit outputReceived(batched_output);
                        batched_output.clear();
                    }

                    has_error = true;
                    emit errorReceived(regularLine);
                }
                else
                {
                    batched_output.append(regularLine);
                }
            }

            pos = newlineIndex + 1;
        }
    }

    if (!batched_output.isEmpty())
    {
        emit outputReceived(batched_output);
    }
}

void AppLauncher::onStdoutReady(const QString& output)
{
    std::scoped_lock<std::mutex> lock(read_mutex);

    if (!is_read_ready)
    {
        output_buffer += output;

        if (!engine_ready
            && (output_buffer.contains("\"type\":\"ready\"") || output_buffer.contains("\"type\": \"ready\"")
                || output_buffer.contains("Mod Codes: ")))
        {
            engine_ready = true;
            emit readyReceived();
            flushInputBufferIfReady();
        }

        return;
    }

    readFormattedOutput(output);
}

void AppLauncher::onStderrReady(const QString& error)
{
    emit errorReceived(error);
}

void AppLauncher::runFinished(int exit_code, QProcess::ExitStatus exit_status)
{
    is_started = false;
    is_running.store(false, std::memory_order_release);

    {
        std::scoped_lock<std::mutex> lock(read_mutex);

        if (!pending_line.isEmpty())
        {
            QString leftover = pending_line;
            pending_line.clear();
            QString batched_output;

            if (!tryHandleJsonLine(leftover, batched_output))
            {
                if (leftover.startsWith("[ERROR]"))
                {
                    has_error = true;
                    emit errorReceived(leftover);
                }
                else
                {
                    batched_output.append(leftover);
                }
            }

            if (!batched_output.isEmpty())
            {
                emit outputReceived(batched_output);
            }
        }
    }

    if (exit_status != QProcess::NormalExit || (exit_code != 0 && exit_code != 1))
    {
        QString crash_msg
            = translator ? translator->translateWithFallback(
                               "engine.error_crashed", {}, "\n\n[ERROR] Core program crashed unexpectedly\n")
                         : QStringLiteral("\n\n[ERROR] Core program crashed unexpectedly\n");
        emit errorReceived(crash_msg);
    }

    QMetaObject::invokeMethod(
        this,
        [this]() { emit finishedReceived(); },
        Qt::QueuedConnection);
}

void AppLauncher::quitRunningProcess()
{
    if (process_thread.isRunning())
    {
        QMetaObject::invokeMethod(worker, &ProcessWorker::killProcess, Qt::BlockingQueuedConnection);
        process_thread.quit();
        process_thread.wait();
    }

    is_started = false;
    is_running.store(false, std::memory_order_release);
}

#include "AppLauncher.moc"
