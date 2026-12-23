// screens — Visual display layout and monitor manager for Hyprland on Omarchy.

#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTextStream>
#include <QUrl>

#include "backend.h"
#include "theme.h"
#include "translator.h"

namespace {

int runCli(int argc, char *argv[]) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qunsetenv("QT_QPA_PLATFORMTHEME");
    QCoreApplication app(argc, argv);
    app.setApplicationName("screens");
    app.setApplicationVersion("0.2.0");

    const QStringList args = app.arguments();
    const QString cmd = args.value(1);
    const bool jsonFlag = args.contains("--json");
    const bool demoFlag = args.contains("--demo");

    QTextStream out(stdout);
    QTextStream err(stderr);

    if (cmd == "--help" || cmd == "-h" || cmd == "help") {
        out << "Usage:\n"
            << "  screens [open] [--demo]      Launch the graphical monitor manager\n"
            << "  screens list [--json]        List connected monitors from Hyprland\n"
            << "  screens export [--demo]      Print generated monitors.lua preview\n";
        return 0;
    }

    Backend backend;
    if (demoFlag) {
        backend.loadDemoMonitors();
    } else if (!backend.refresh()) {
        err << backend.errorMessage() << "\n";
        return 1;
    }

    if (cmd == "list") {
        if (jsonFlag) {
            out << QString::fromUtf8(QJsonDocument(backend.toJsonArray()).toJson(QJsonDocument::Indented));
        } else {
            for (const auto &item : backend.monitors()) {
                const QVariantMap m = item.toMap();
                out << m.value("name").toString()
                    << (m.value("disabled").toBool() ? " [disabled]" : "")
                    << " " << m.value("modeString").toString()
                    << " pos=" << m.value("x").toInt() << "x" << m.value("y").toInt()
                    << " scale=" << m.value("scaleLabel").toString()
                    << " transform=" << m.value("transform").toInt()
                    << "\n";
            }
        }
        return 0;
    }

    if (cmd == "export") {
        out << backend.generatedLuaPreview();
        return 0;
    }

    err << "Unknown command: " << cmd << "\n";
    return 1;
}

} // namespace

int main(int argc, char *argv[]) {
    if (argc > 1) {
        const QString first = QString::fromLocal8Bit(argv[1]);
        if (first == "list" || first == "export" || first == "help" || first == "--help" || first == "-h")
            return runCli(argc, argv);
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("screens");
    app.setApplicationVersion("0.2.0");

    // Matches the window to screens.desktop, so Hyprland (Wayland app_id)
    // and the Omarchy launcher pick up the installed icon.
    app.setDesktopFileName("screens");
    app.setWindowIcon(QIcon::fromTheme("screens"));

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    const bool demoRequested = app.arguments().contains("--demo");
    if (demoRequested)
        backend.loadDemoMonitors();
    else
        backend.refresh();

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
