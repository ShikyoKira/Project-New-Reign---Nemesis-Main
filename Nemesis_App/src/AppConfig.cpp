#include <algorithm>
#include <QFile>
#include <QTextStream>
#include <QMessageBox>
#include <QDebug>
#include <QDir>
#include <QSettings>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJSValue>
#include <sstream>
#include <unordered_map>

#include "AppConfig.h"
#include "IniFileHelper.h"

QString AppConfig::formatPlatform(const QString& platform) const
{
    QString lower = platform.trimmed().toLower();

    if (lower == "xb360") return "360";

    constexpr std::array<const char*, 5> platforms = {"win32", "amd64", "ps3", "ps4", "360"};

    for (auto& pltrm : platforms)
    {
        if (pltrm == lower) return lower;
    }

    throw std::runtime_error(
        "Unsupported platform '" + platform.toStdString()
        + "'. Only win32, amd64, ps3, ps4, 360 and xb360 are supported");
}

AppConfig::AppConfig(const std::filesystem::path& filepath, QObject* parent)
    : QObject{parent}
{
    IniFilePath   = QDir(filepath).path();
    IniSettings   = std::make_unique<QSettings>(IniFilePath, QSettings::IniFormat);
    Platform      = formatPlatform(IniSettings->value("Platform", "win32").toString());
    Width         = IniSettings->value("Width", "900").toInt();
    Height        = IniSettings->value("Height", "750").toInt();
    ModNameWidth  = IniSettings->value("ModNameWidth", "550").toInt();
    AuthorWidth   = IniSettings->value("AuthorWidth", "150").toInt();
    PriorityWidth = IniSettings->value("PriorityWidth", "50").toInt();
    FontSize      = std::clamp(IniSettings->value("FontSize", "14").toInt(), 8, 48);
    DevMode       = IniSettings->value("DevMode", "false").toBool();
    auto lang_val = IniSettings->value("Language", "English");
    Language      = lang_val.typeId() == QMetaType::QByteArray ? QString::fromUtf8(lang_val.toByteArray())
                                                               : lang_val.toString();

    auto dir      = IniSettings->value("DataDirectory");
    DataDirectory = dir.typeId() == QMetaType::QByteArray ? QString::fromUtf8(dir.toByteArray()) : dir.toString();
    DataDirectory = DataDirectory.trimmed().isEmpty() ? QString() : QDir::cleanPath(DataDirectory.trimmed());
    dir           = IniSettings->value("StageDirectory");
    StageDirectory
        = dir.typeId() == QMetaType::QByteArray ? QString::fromUtf8(dir.toByteArray()) : dir.toString();
    StageDirectory = StageDirectory.trimmed().isEmpty() ? QString() : QDir::cleanPath(StageDirectory.trimmed());

    QByteArray base64    = IniSettings->value("ListData").toByteArray();
    QByteArray json_data = QByteArray::fromBase64(base64);
    QJsonDocument doc    = QJsonDocument::fromJson(json_data);

    QJsonArray mod_order_list = doc.array();
    ModListData.clear();

    for (const QJsonValue& each : mod_order_list)
    {
        ModListData.append(each.toObject().toVariantMap());
    }
}

AppConfig::~AppConfig()
{
    IniSettings.reset();

    if (IniFilePath.isEmpty()) return;

    QJsonArray mod_order_list;

    for (auto& each : ModListData)
    {
        mod_order_list.append(each.toJsonObject());
    }

    QJsonDocument doc(mod_order_list);
    QByteArray json_data = doc.toJson();
    QByteArray base64    = json_data.toBase64();

    const QList<QPair<QString, QString>> entries = {
        {QStringLiteral("DataDirectory"), getDataDirectory()},
        {QStringLiteral("StageDirectory"), StageDirectory},
        {QStringLiteral("Platform"), Platform},
        {QStringLiteral("Width"), QString::number(Width)},
        {QStringLiteral("Height"), QString::number(Height)},
        {QStringLiteral("ModNameWidth"), QString::number(ModNameWidth)},
        {QStringLiteral("AuthorWidth"), QString::number(AuthorWidth)},
        {QStringLiteral("PriorityWidth"), QString::number(PriorityWidth)},
        {QStringLiteral("FontSize"), QString::number(FontSize)},
        {QStringLiteral("DevMode"), DevMode ? QStringLiteral("true") : QStringLiteral("false")},
        {QStringLiteral("Language"), Language},
        {QStringLiteral("ListData"), QString::fromUtf8(base64)},
    };

    IniFileHelper::writeSection(IniFilePath, QStringLiteral("General"), entries);
}

QString AppConfig::getDataDirectory() const
{
    if (!DataDirectory.isEmpty()) return DataDirectory;

#if _WIN32
    return QDir::cleanPath(QString::fromStdWString(std::filesystem::current_path().parent_path().generic_wstring()));
#else
    return QDir::cleanPath(QString::fromStdString(std::filesystem::current_path().parent_path().generic_string()));
#endif
}

QString AppConfig::getStageDirectory() const
{
    return StageDirectory;
}

QString AppConfig::getPlatform() const
{
    return Platform;
}

int AppConfig::getWidth() const
{
    return Width;
}

int AppConfig::getHeight() const
{
    return Height;
}

int AppConfig::getModNameWidth() const
{
    return ModNameWidth;
}

int AppConfig::getAuthorWidth() const
{
    return AuthorWidth;
}

int AppConfig::getPriorityWidth() const
{
    return PriorityWidth;
}

int AppConfig::getFontSize() const
{
    return FontSize;
}

bool AppConfig::isDevMode() const
{
    return DevMode;
}

QString AppConfig::getLanguage() const
{
    return Language;
}

void AppConfig::setLanguage(const QString& language)
{
    Language = language;
}

Q_INVOKABLE const QVariantList& AppConfig::getModListData() const
{
    return ModListData;
}

Q_INVOKABLE void AppConfig::setModListData(const QVariantList& mod_order_list)
{
    ModListData = mod_order_list;
}
