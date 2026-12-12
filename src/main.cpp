#include "ui.h"
#include <QCommandLineParser>
#include <QDir>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName("Relay");
    app.setApplicationName("Relay");
    app.setApplicationVersion("0.1.0");
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"demo", "Use an independent, in-memory demo workspace."});
    parser.addOption({"snapshot", "Save a demo window to PNG and exit.", "file"});
    parser.addOption({"size", "Window size in logical pixels, e.g. 1280x800.", "widthxheight"});
    parser.process(app);
    setupUi();

    QString database = ":memory:";
    if (!parser.isSet("demo") && !parser.isSet("snapshot")) {
        QDir data(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        if (!data.mkpath(".")) {
            qCritical() << "Unable to create data directory" << data;
            return 1;
        }
        database = data.filePath("workspace.sqlite");
    }
    try {
        Workbench desk(database);
        QQmlApplicationEngine engine;
        loadUi(engine, desk);
        if (engine.rootObjects().isEmpty())
            return 1;
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const auto size = parser.value("size").split('x');
        if (size.size() == 2 && size[0].toInt() > 0 && size[1].toInt() > 0)
            window->resize(size[0].toInt(), size[1].toInt());
        if (parser.isSet("snapshot")) {
            QTimer::singleShot(600, window, [&] {
                app.exit(window->grabWindow().save(parser.value("snapshot")) ? 0 : 1);
            });
        }
        return app.exec();
    } catch (const std::exception &e) {
        qCritical() << e.what();
        return 1;
    }
}
