#include <QApplication>
#include <QDir>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QMessageBox>
#include <QIcon>

#include "AppConfig.h"
#include "AppLauncher.h"
#include "ModModelHandler.h"
#include "Translator.h"
#include "WindowBlurHelper.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/resources/icon.png"));

    try
    {
        AppConfig app_config(
            QDir(QCoreApplication::applicationDirPath()).filePath("nemesis.ini").toStdWString());
        Translator translator;
        QString lang_dir = QDir(app_config.getDataDirectory()).filePath("nemesis_engine/languages");

        if (!QDir(lang_dir).exists())
        {
            lang_dir = QDir(QCoreApplication::applicationDirPath()).filePath("languages");
        }

        translator.loadDirectory(lang_dir, app_config.getLanguage());

        AppLauncher app_launcher(&translator);
        ModModelHandler mod_handler(app_config);
        WindowBlurHelper window_blur;

        QQmlApplicationEngine engine;
        QQmlContext* root_context = engine.rootContext();

        root_context->setContextProperty("appConfig", &app_config);
        root_context->setContextProperty("appLauncher", &app_launcher);
        root_context->setContextProperty("modHandler", &mod_handler);
        root_context->setContextProperty("windowBlur", &window_blur);
        root_context->setContextProperty("i18n", &translator);
        root_context->setContextProperty("appVersion", QStringLiteral("v2.0.0"));
        root_context->setContextProperty("appDirectoryPath", QGuiApplication::applicationDirPath());
        root_context->setContextProperty("appExecutablePath", QGuiApplication::applicationFilePath());

        QObject::connect(
            &engine,
            &QQmlApplicationEngine::objectCreationFailed,
            &app,
            []() { QCoreApplication::exit(-1); },
            Qt::QueuedConnection);
        QObject::connect(&app, &QApplication::aboutToQuit, &app_launcher, &AppLauncher::quitRunningProcess);
        engine.loadFromModule("Nemesis_App", "Main");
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
