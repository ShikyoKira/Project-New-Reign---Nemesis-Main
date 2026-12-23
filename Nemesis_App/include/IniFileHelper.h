#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

namespace IniFileHelper
{
    inline QString formatValue(const QString& value)
    {
        if (value.isEmpty()) return value;

        const bool needs_quote = value.front().isSpace() || value.back().isSpace()
                                 || value.contains(QLatin1Char(',')) || value.contains(QLatin1Char(';'))
                                 || value.contains(QLatin1Char('#')) || value.contains(QLatin1Char('"'))
                                 || value.contains(QLatin1Char('\n')) || value.contains(QLatin1Char('\r'));

        if (!needs_quote) return value;

        QString escaped = value;
        escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        escaped.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
        escaped.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
        return QLatin1Char('"') + escaped + QLatin1Char('"');
    }

    // Writes or updates a single [section] in-place using QFile (WriteOnly | Truncate)
    // without temp-file rename or lock files, ensuring compatibility with MO2 USVFS.
    inline bool writeSection(const QString& ini_path,
                             const QString& section,
                             const QList<QPair<QString, QString>>& entries)
    {
        if (ini_path.isEmpty()) return false;

        QStringList lines;
        {
            QFile in_file(ini_path);

            if (in_file.open(QIODevice::ReadOnly))
            {
                QString content = QString::fromUtf8(in_file.readAll());
                content.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
                content.replace(QLatin1Char('\r'), QLatin1Char('\n'));

                if (!content.isEmpty())
                {
                    if (content.endsWith(QLatin1Char('\n'))) content.chop(1);

                    lines = content.split(QLatin1Char('\n'));
                }
            }
        }

        QHash<QString, QString> value_map;
        QHash<QString, bool> written;

        for (const auto& kv : entries)
        {
            value_map.insert(kv.first, kv.second);
            written.insert(kv.first, false);
        }

        const QString target_header = QLatin1Char('[') + section + QLatin1Char(']');
        QStringList out_lines;
        out_lines.reserve(lines.size() + entries.size() + 2);

        bool found_section = false;
        bool in_section    = false;

        auto flush_missing = [&]()
        {
            for (const auto& kv : entries)
            {
                if (written.value(kv.first, false)) continue;

                out_lines.append(kv.first + QLatin1Char('=') + formatValue(kv.second));
                written.insert(kv.first, true);
            }
        };

        for (const QString& line : lines)
        {
            const QString trimmed = line.trimmed();

            if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']')))
            {
                if (in_section)
                {
                    flush_missing();
                    in_section = false;
                }

                if (trimmed.compare(target_header, Qt::CaseInsensitive) == 0)
                {
                    found_section = true;
                    in_section    = true;
                }

                out_lines.append(line);
                continue;
            }

            if (in_section)
            {
                const int eq_idx = line.indexOf(QLatin1Char('='));

                if (eq_idx > 0)
                {
                    const QString key = line.left(eq_idx).trimmed();

                    if (value_map.contains(key))
                    {
                        out_lines.append(key + QLatin1Char('=') + formatValue(value_map.value(key)));
                        written.insert(key, true);
                        continue;
                    }
                }
            }

            out_lines.append(line);
        }

        if (in_section)
        {
            flush_missing();
        }
        else if (!found_section)
        {
            if (!out_lines.isEmpty() && !out_lines.last().trimmed().isEmpty())
            {
                out_lines.append(QString());
            }

            out_lines.append(target_header);
            flush_missing();
        }

        QDir().mkpath(QFileInfo(ini_path).absolutePath());
        QFile out_file(ini_path);

        if (!out_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;

        const QByteArray bytes = (out_lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n")).toUtf8();
        const qint64 n         = out_file.write(bytes);
        out_file.flush();
        out_file.close();
        return n == bytes.size();
    }
}
