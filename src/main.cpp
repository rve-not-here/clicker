
// clicker — click the mouse for you, with a Hyprland hotkey and a small window.

#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <csignal>
#include <unistd.h>

#include "backend.h"
#include "localipc.h"
#include "theme.h"
#include "translator.h"

namespace {

// Set from a signal handler, which may run on any thread, and read from the
// event loop below. sig_atomic_t is the only thing safe to touch there.
volatile sig_atomic_t quitRequested = 0;

void requestQuit(int) {
    quitRequested = 1;
}

QString serverName() {
    QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty())
        runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty())
        return {};
    return QDir(runtime).filePath(QStringLiteral("clicker-%1.sock").arg(getuid()));
}

// Hands one command to the running instance and requires its acknowledgement.
bool sendCommand(const QString &command, QByteArray *reply = nullptr, QString *error = nullptr) {
    return LocalIpcClient::sendCommand(serverName(), command, reply, error);
}

void printUsage() {
    QTextStream out(stdout);
    out << "clicker — automate mouse clicks\n\n"
        << "Usage: clicker [command]\n\n"
        << "With no command, opens the window.\n\n"
        << "Commands:\n"
        << "  --toggle   start or stop the selected mode\n"
        << "  --start    start the selected mode\n"
        << "  --stop     stop the selected mode\n"
        << "  --emergency-stop stop all automation and release virtual inputs\n"
        << "  --show     open the window, launching it if needed\n"
        << "  --status   print the running instance's state as JSON\n"
        << "  --help     show this help\n"
        << "  --version  show the version\n";
}

} // namespace

int main(int argc, char *argv[]) {
    QStringList arguments;
    for (int i = 1; i < argc; ++i)
        arguments << QString::fromLocal8Bit(argv[i]);

    if (arguments.contains("-h") || arguments.contains("--help")) {
        printUsage();
        return 0;
    }
    if (arguments.contains("--version")) {
        QTextStream out(stdout);
        out << "clicker 1.3.1\n";
        return 0;
    }

    if (arguments.contains("--status")) {
        QCoreApplication app(argc, argv);
        app.setApplicationName(QStringLiteral("clicker"));
        QByteArray reply;
        QString error;
        QTextStream out(stdout);
        if (!sendCommand(QStringLiteral("status"), &reply, &error)) {
            QTextStream(stderr) << "clicker: " << error << "\n";
            out << "{\"running\":false}\n";
            return 1;
        }
        out << QString::fromUtf8(reply).trimmed() << "\n";
        return 0;
    }

    // Control commands must work without a display, so they get a plain
    // QCoreApplication and never load QML.
    for (const char *name : {"--toggle", "--start", "--stop", "--emergency-stop"}) {
        const QString command = QString::fromLatin1(name);
        if (!arguments.contains(command))
            continue;
        QCoreApplication app(argc, argv);
        app.setApplicationName(QStringLiteral("clicker"));
        QString error;
        if (!sendCommand(command.mid(2), nullptr, &error)) {
            QTextStream errorOut(stderr);
            errorOut << "clicker: " << error << "\n";
            return 1;
        }
        return 0;
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("clicker"));
    app.setApplicationVersion(QStringLiteral("1.3.1"));
    app.setDesktopFileName(QStringLiteral("clicker"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("clicker")));

    QQuickStyle::setStyle(QStringLiteral("Material"));

    // A second launch just brings the window back. --show also lands here,
    // so it opens the window when no instance is running.
    if (sendCommand(QStringLiteral("show")))
        return 0;

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;
    backend.prepareFloatingWindow();

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty(QStringLiteral("translator"), &translator);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    // A closed window or Q quits through the event loop, which lets the
    // backend drop its Hyprland binding. Turn SIGTERM/SIGINT into the same
    // orderly quit, so killing the process does not leave a stale binding.
    struct sigaction action {};
    action.sa_handler = requestQuit;
    sigemptyset(&action.sa_mask);
    for (const int signal : {SIGINT, SIGTERM, SIGHUP})
        sigaction(signal, &action, nullptr);
    QTimer signalTimer;
    signalTimer.setInterval(100);
    QObject::connect(&signalTimer, &QTimer::timeout, &app, [&backend] {
        if (quitRequested) {
            quitRequested = 0;
            backend.quit();
        }
    });
    signalTimer.start();

    LocalIpcServer localServer(serverName());
    QString listenError;
    if (!localServer.listen(&listenError)) {
        // A launch can race the earlier forwarding check while the first
        // instance is still loading QML. Forward once the listener is live;
        // if no listener can accept it, report the actual listen failure.
        if (sendCommand(QStringLiteral("show")))
            return 0;
        QTextStream error(stderr);
        error << "clicker: " << listenError << "\n";
        return 1;
    }
    QLocalServer *server = localServer.server();
    QObject::connect(server, &QLocalServer::newConnection, &app, [&] {
        while (QLocalSocket *socket = server->nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QByteArray commandBuffer;
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [&, socket, commandBuffer]() mutable {
                QString command;
                if (!takeIpcCommand(commandBuffer, socket->readAll(), &command))
                    return;
                bool handled = true;
                if (command == QStringLiteral("toggle")) {
                    backend.toggle();
                } else if (command == QStringLiteral("start")) {
                    backend.start();
                } else if (command == QStringLiteral("stop")) {
                    backend.stop();
                } else if (command == QStringLiteral("emergency-stop")) {
                    backend.emergencyStop();
                } else if (command == QStringLiteral("show")) {
                    if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0))) {
                        window->show();
                        window->raise();
                        window->requestActivate();
                    }
                } else if (command == QStringLiteral("status")) {
                    QJsonObject status;
                    status.insert(QStringLiteral("running"), true);
                    status.insert(QStringLiteral("mode"), backend.mode());
                    status.insert(QStringLiteral("automationRunning"), backend.running());
                    status.insert(QStringLiteral("clicking"), backend.clicking());
                    status.insert(QStringLiteral("starting"), backend.starting());
                    status.insert(QStringLiteral("countdown"), backend.countdown());
                    status.insert(QStringLiteral("delay"), backend.delay());
                    status.insert(QStringLiteral("clicks"), backend.clicks());
                    QJsonArray hotkeys;
                    for (const QVariant &value : backend.bindings()) {
                        const QVariantMap binding = value.toMap();
                        if (binding.value(QStringLiteral("set")).toBool())
                            hotkeys.append(binding.value(QStringLiteral("label")).toString());
                    }
                    status.insert(QStringLiteral("hotkeys"), hotkeys);
                    if (!hotkeys.isEmpty())
                        status.insert(QStringLiteral("hotkey"), hotkeys.first());
                    status.insert(QStringLiteral("hotkeyBackend"), backend.hotkeyBackend());
                    status.insert(QStringLiteral("keying"), backend.keying());
                    status.insert(QStringLiteral("keyPresses"), backend.keyPresses());
                    status.insert(QStringLiteral("keyInterval"), backend.keyInterval());
                    QJsonArray autoKeys;
                    for (const QVariant &value : backend.autoKeys()) {
                        const QVariantMap key = value.toMap();
                        if (key.value(QStringLiteral("set")).toBool())
                            autoKeys.append(key.value(QStringLiteral("label")).toString());
                    }
                    status.insert(QStringLiteral("autoKeys"), autoKeys);
                    status.insert(QStringLiteral("soberFocused"), backend.soberFocused());
                    status.insert(QStringLiteral("autoKeyAvailable"), backend.autoKeyAvailable());
                    status.insert(QStringLiteral("sequencing"), backend.sequencing());
                    status.insert(QStringLiteral("sequenceActions"), backend.sequenceActions());
                    status.insert(QStringLiteral("sequenceStepCount"),
                                  backend.sequenceSteps().size());
                    status.insert(QStringLiteral("hyprland"), backend.hyprAvailable());
                    status.insert(QStringLiteral("error"), backend.error());
                    socket->write(QJsonDocument(status).toJson(QJsonDocument::Compact));
                    socket->write("\n");
                    socket->flush();
                    socket->disconnectFromServer();
                    return;
                } else {
                    handled = false;
                }
                socket->write(handled ? "ok\n" : "error\n");
                socket->flush();
                socket->disconnectFromServer();
            });
        }
    });

    return app.exec();
}
