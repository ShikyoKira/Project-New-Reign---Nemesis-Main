#include <QApplication>
#include <QIcon>
#include <QMessageBox>
#include <QQmlApplicationEngine>
#include <QQmlContext>

#include "PatchExtractorController.h"
#include "WindowBlurHelper.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/resources/icon.png"));

    try
    {
        PatchExtractorController extractor;
        WindowBlurHelper window_blur;

        QQmlApplicationEngine engine;
        QQmlContext* root_context = engine.rootContext();

        root_context->setContextProperty("extractor", &extractor);
        root_context->setContextProperty("windowBlur", &window_blur);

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
