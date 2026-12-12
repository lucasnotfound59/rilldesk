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
    app.setApplicationVersion(RELAY_VERSION);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({"demo", "Use an independent, in-memory demo workspace."});
    parser.addOption({"snapshot", "Save a demo window to PNG and exit.", "file"});
    parser.addOption({"size", "Window size in logical pixels, e.g. 1280x800.", "widthxheight"});
    parser.addOption({{"l", "language"}, "Override the UI language (system, zh_CN or en).", "locale"});
    parser.addPositionalArgument("folder", "Open a local project.", "[folder]");
    parser.process(app);
    if ((parser.isSet("language") && !Language::supports(parser.value("language"))) ||
        parser.positionalArguments().size() > 1) {
        parser.showHelp(2);
    }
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
        Language language(database != ":memory:", parser.value("language"));
        Workbench desk(database);
        if (!parser.positionalArguments().isEmpty() && !parser.isSet("snapshot"))
            desk.openProject(QUrl::fromLocalFile(QDir(parser.positionalArguments().first()).absolutePath()));
        QQmlApplicationEngine engine;
        loadUi(engine, desk, language);
        if (engine.rootObjects().isEmpty())
            return 1;
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        if (database != ":memory:" && !parser.isSet("size")) {
            restoreLayout(*window);
            QObject::connect(&app, &QCoreApplication::aboutToQuit, window, [window] { saveLayout(*window); });
        }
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
