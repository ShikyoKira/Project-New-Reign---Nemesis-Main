#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QMessageBox>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSettings>

#include "IniFileHelper.h"
#include "PatchExtractorController.h"
#include "Translator.h"
#include "WindowBlurHelper.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/resources/icon-x.png"));

    try
    {
        const QString ini_path = QDir(QCoreApplication::applicationDirPath()).filePath("nemesis.ini");
        QSettings settings(ini_path, QSettings::IniFormat);
        const QVariant lang_val = settings.value("Language", "English");
        const QString preferred_lang
            = lang_val.typeId() == QMetaType::QByteArray ? QString::fromUtf8(lang_val.toByteArray())
                                                         : lang_val.toString();

        const QVariant data_val = settings.value("DataDirectory");
        const QString data_dir
            = data_val.typeId() == QMetaType::QByteArray ? QString::fromUtf8(data_val.toByteArray())
                                                         : data_val.toString();

        Translator translator;
        QString lang_dir = data_dir.isEmpty()
                               ? QDir(QCoreApplication::applicationDirPath()).filePath("languages")
                               : QDir(data_dir).filePath("nemesis_engine/languages");

        if (!QDir(lang_dir).exists())
        {
            lang_dir = QDir(QCoreApplication::applicationDirPath()).filePath("languages");
        }

        translator.loadDirectory(lang_dir, preferred_lang);

        PatchExtractorController extractor(&translator);
        WindowBlurHelper window_blur;

        QQmlApplicationEngine engine;
        QQmlContext* root_context = engine.rootContext();

        root_context->setContextProperty("extractor", &extractor);
        root_context->setContextProperty("windowBlur", &window_blur);
        root_context->setContextProperty("i18n", &translator);
        root_context->setContextProperty("appVersion", QStringLiteral("v2.0.0"));

        QObject::connect(&translator,
                         &Translator::languageChanged,
                         &app,
                         [ini_path, &translator]()
                         {
                             IniFileHelper::writeSection(
                                 ini_path,
                                 QStringLiteral("General"),
                                 {{QStringLiteral("Language"), translator.currentLanguage()}});
                         });

        QObject::connect(
            &engine,
            &QQmlApplicationEngine::objectCreationFailed,
            &app,
            []() { QCoreApplication::exit(-1); },
            Qt::QueuedConnection);

        engine.loadFromModule("Nemesis_PatchExtractor", "Main");
        return app.exec();
    }
    catch (const std::exception& ex)
    {
        QMessageBox msgBox;
        msgBox.setIcon(QMessageBox::Critical);
        msgBox.setText(QObject::tr("Exception Caught!"));
        msgBox.setInformativeText(ex.what());
        msgBox.setStandardButtons(QMessageBox::Abort);
        msgBox.setWindowTitle(QObject::tr("Application Error"));
        msgBox.exec();
        return -1;
    }
}
