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

#include "AppLauncher.h"
#include "Translator.h"

AppLauncher::AppLauncher(Translator* translator, QObject* parent)
    : QObject{parent}
    , translator{translator}
{
    process = new QProcess(this);

    connect(process, &QProcess::readyReadStandardOutput, this, &AppLauncher::readOutput);
    connect(process, &QProcess::readyReadStandardError, this, &AppLauncher::readError);
    connect(process, &QProcess::finished, this, &AppLauncher::runFinished);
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

    process->start(QDir::toNativeSeparators(program_path), args);

    if (process->waitForStarted()) return;

    qWarning() << "Failed to start program: " << program_path;
    QMetaObject::invokeMethod(
        this,
        [this]() { emit finishedReceived(); },
        Qt::QueuedConnection);
}
 
Q_INVOKABLE void AppLauncher::writeToProgram(const QStringList& args)
{
    if (!process->isWritable()) return;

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
    QTextStream stream(&output_buffer, QIODevice::ReadOnly);

    while (!stream.atEnd())
    {
        readFormattedOutput(stream.readLine() + "\n");
    }

    output_buffer.clear();
    flushInputBufferIfReady();
}

Q_INVOKABLE bool AppLauncher::isRunning() const
{
    return process && process->state() != QProcess::NotRunning;
}

void AppLauncher::flushInputBufferIfReady()
{
    if (!engine_ready || input_buffer.isEmpty() || !process->isWritable()) return;

    process->write(input_buffer + "\n");
    input_buffer.clear();
    engine_ready = false;
}

bool AppLauncher::tryHandleJsonLine(const QString& line)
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

        emit outputReceived(msg);
        return true;
    }

    return type == "result";
}

void AppLauncher::readFormattedOutput(const QString& output)
{
    static const QRegularExpression progress_rgx("\\x1b\\[999P(\\d+) / (\\d+)\\x1b\\[999E\\r?\\n");
    QString combined = pending_line + output;
    pending_line.clear();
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
                qDebug() << step << " / " << max;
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

            if (tryHandleJsonLine(regularLine))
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
                qDebug() << regularLine;

                if (regularLine.startsWith("[ERROR]"))
                {
                    has_error = true;
                    emit errorReceived(regularLine);
                }
                else
                {
                    emit outputReceived(regularLine);
                }
            }

            pos = newlineIndex + 1;
        }
    }
}

void AppLauncher::readOutput()
{
    QString output = process->readAllStandardOutput();

    std::scoped_lock<std::mutex> lock(read_mutex);

    if (!is_read_ready)
    {
        output_buffer += output;
        return;
    }

    qDebug() << "Console: " << output;
    readFormattedOutput(output);
}

void AppLauncher::readError()
{
    QString error = process->readAllStandardError();
    emit errorReceived(error);
}

void AppLauncher::runFinished(int exit_code, QProcess::ExitStatus exit_status)
{
    {
        std::scoped_lock<std::mutex> lock(read_mutex);

        if (!pending_line.isEmpty())
        {
            QString leftover = pending_line;
            pending_line.clear();

            if (!tryHandleJsonLine(leftover))
            {
                if (leftover.startsWith("[ERROR]"))
                {
                    has_error = true;
                    emit errorReceived(leftover);
                }
                else
                {
                    emit outputReceived(leftover);
                }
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
    if (process->state() == QProcess::NotRunning) return;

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
