#include "Translator.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

Translator::Translator(QObject* parent)
    : QObject(parent)
{
}

bool Translator::parseLanguageFile(const QString& file_path,
                                   QString& out_name,
                                   QString& out_code,
                                   QHash<QString, QString>& out_strings)
{
    QFile file(file_path);

    if (!file.open(QIODevice::ReadOnly)) return false;

    QByteArray raw = file.readAll();

    // Strip UTF-8 BOM if present
    if (raw.startsWith("\xEF\xBB\xBF"))
    {
        raw.remove(0, 3);
    }

    QJsonParseError parse_err;
    QJsonDocument doc = QJsonDocument::fromJson(raw, &parse_err);

    if (parse_err.error != QJsonParseError::NoError || !doc.isObject())
    {
        qWarning() << "[Translator] Failed to parse language file:" << file_path << parse_err.errorString();
        return false;
    }

    QJsonObject root = doc.object();
    QJsonObject meta = root.value("meta").toObject();
    out_name         = meta.value("name").toString().trimmed();
    out_code         = meta.value("code").toString().trimmed();

    if (out_name.isEmpty())
    {
        out_name = QFileInfo(file_path).completeBaseName();
    }

    QJsonObject strings_obj = root.value("strings").toObject();
    out_strings.clear();

    for (auto it = strings_obj.constBegin(); it != strings_obj.constEnd(); ++it)
    {
        if (it.value().isString())
        {
            out_strings.insert(it.key(), it.value().toString());
        }
    }

    return true;
}

void Translator::loadDirectory(const QString& dir_path, const QString& preferred_language)
{
    Languages.clear();
    FallbackStrings.clear();
    LanguageNames.clear();

    QDir dir(dir_path);

    if (dir.exists())
    {
        QStringList filters = {"*.json"};
        QFileInfoList files = dir.entryInfoList(filters, QDir::Files | QDir::Readable, QDir::Name);

        for (const QFileInfo& info : files)
        {
            QString name;
            QString code;
            QHash<QString, QString> strings;

            if (!parseLanguageFile(info.absoluteFilePath(), name, code, strings)) continue;

            Languages.insert(name, strings);

            if (!LanguageNames.contains(name))
            {
                LanguageNames.append(name);
            }

            if (code.compare("en", Qt::CaseInsensitive) == 0
                || name.compare("English", Qt::CaseInsensitive) == 0
                || info.completeBaseName().compare("english", Qt::CaseInsensitive) == 0)
            {
                FallbackStrings = strings;
            }
        }
    }

    // Keep English first if available
    int en_idx = LanguageNames.indexOf("English");

    if (en_idx > 0)
    {
        LanguageNames.move(en_idx, 0);
    }

    if (Languages.contains(preferred_language))
    {
        CurrentLanguage = preferred_language;
    }
    else if (Languages.contains("English"))
    {
        CurrentLanguage = "English";
    }
    else if (!LanguageNames.isEmpty())
    {
        CurrentLanguage = LanguageNames.first();
    }
    else
    {
        CurrentLanguage = preferred_language.isEmpty() ? QStringLiteral("English") : preferred_language;
    }

    emit availableLanguagesChanged();
    emit languageChanged();
}

QString Translator::currentLanguage() const
{
    return CurrentLanguage;
}

void Translator::setLanguage(const QString& language)
{
    if (language.isEmpty() || language == CurrentLanguage) return;

    if (!Languages.isEmpty() && !Languages.contains(language)) return;

    CurrentLanguage = language;
    emit languageChanged();
}

QStringList Translator::availableLanguages() const
{
    return LanguageNames;
}

QString Translator::emptyString() const
{
    return QString();
}

QString Translator::formatArgs(const QString& pattern, const QStringList& args)
{
    if (args.isEmpty()) return pattern;

    QString result = pattern;

    for (int i = 0; i < args.size(); ++i)
    {
        result.replace(QStringLiteral("{%1}").arg(i + 1), args[i]);
    }

    return result;
}

QString Translator::t(const QString& key, const QVariantList& args) const
{
    QStringList str_args;
    str_args.reserve(args.size());

    for (const QVariant& arg : args)
    {
        str_args.append(arg.toString());
    }

    return translateWithFallback(key, str_args, key);
}

QString Translator::translateWithFallback(const QString& key,
                                          const QStringList& args,
                                          const QString& fallback_msg) const
{
    if (!key.isEmpty())
    {
        auto lang_it = Languages.constFind(CurrentLanguage);

        if (lang_it != Languages.constEnd())
        {
            auto str_it = lang_it->constFind(key);

            if (str_it != lang_it->constEnd())
            {
                return formatArgs(str_it.value(), args);
            }
        }

        auto fb_it = FallbackStrings.constFind(key);

        if (fb_it != FallbackStrings.constEnd())
        {
            return formatArgs(fb_it.value(), args);
        }
    }

    return fallback_msg;
}
