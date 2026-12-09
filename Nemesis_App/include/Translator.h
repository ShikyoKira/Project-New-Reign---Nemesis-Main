#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class Translator : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentLanguage READ currentLanguage WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QStringList availableLanguages READ availableLanguages NOTIFY availableLanguagesChanged)
    Q_PROPERTY(QString emptyString READ emptyString NOTIFY languageChanged)

public:
    explicit Translator(QObject* parent = nullptr);

    void loadDirectory(const QString& dir_path, const QString& preferred_language = "English");

    QString currentLanguage() const;
    Q_INVOKABLE void setLanguage(const QString& language);
    QStringList availableLanguages() const;
    QString emptyString() const;

    Q_INVOKABLE QString t(const QString& key, const QVariantList& args = {}) const;
    QString
    translateWithFallback(const QString& key, const QStringList& args, const QString& fallback_msg) const;

signals:
    void languageChanged();
    void availableLanguagesChanged();

private:
    static QString formatArgs(const QString& pattern, const QStringList& args);
    static bool parseLanguageFile(const QString& file_path,
                                  QString& out_name,
                                  QString& out_code,
                                  QHash<QString, QString>& out_strings);

    QHash<QString, QHash<QString, QString>> Languages;
    QHash<QString, QString> FallbackStrings;
    QStringList LanguageNames;
    QString CurrentLanguage = "English";
};
