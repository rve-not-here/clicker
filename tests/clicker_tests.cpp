#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include "autokeyloop.h"
#include "backend.h"
#include "clickloop.h"
#include "hotkey.h"
#include "hyprctl.h"
#include "localipc.h"
#include "settings.h"
#include "uinputwrite.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include <linux/input-event-codes.h>
#include <unistd.h>

class FakeSink : public ClickSink {
public:
    bool open(QString *error) override
    {
        if (!m_open && error)
            *error = QStringLiteral("fake");
        m_open = true;
        return true;
    }
    bool isOpen() const override { return m_open; }
    bool click(MouseButton button) override
    {
        ++clicks;
        last = button;
        return working;
    }

    int clicks = 0;
    MouseButton last = MouseButton::Left;
    bool working = true;

private:
    bool m_open = true;
};

class FakeKeySink : public KeySink {
public:
    bool open(QString *) override
    {
        m_open = true;
        return true;
    }
    bool isOpen() const override { return m_open; }
    bool press(int keyCode) override
    {
        ++presses;
        last = keyCode;
        return working;
    }

    int presses = 0;
    int last = 0;
    bool working = true;

private:
    bool m_open = true;
};

class ClickerTests : public QObject {
    Q_OBJECT

private slots:
    void shortcutFromLetter()
    {
        const auto key = Hotkey::fromQt(Qt::Key_C);
        QVERIFY(key.valid());
        QCOMPARE(key.key, QStringLiteral("C"));
        QCOMPARE(key.key, QStringLiteral("C"));
    }

    void soberIdentifiersUseExactAllowlist()
    {
        QVERIFY(SoberFocusMonitor::isSoberIdentifier(QStringLiteral("org.vinegarhq.Sober")));
        QVERIFY(!SoberFocusMonitor::isSoberIdentifier(QStringLiteral("NotSober")));
        QVERIFY(!SoberFocusMonitor::isSoberIdentifier(QStringLiteral("soberness")));
        QVERIFY(!SoberFocusMonitor::isSoberIdentifier(QStringLiteral("org.vinegarhq.sober")));
    }

    void soberX11MatchingUsesOnlyWindowClassHints()
    {
        QVERIFY(SoberFocusMonitor::isSoberX11Window(QStringLiteral("org.vinegarhq.Sober"), QString()));
        QVERIFY(SoberFocusMonitor::isSoberX11Window(QString(), QStringLiteral("org.vinegarhq.Sober")));
        QVERIFY(!SoberFocusMonitor::isSoberX11Window(QStringLiteral("NotSober"), QString()));
        QVERIFY(!SoberFocusMonitor::isSoberX11Window(QString(), QStringLiteral("soberness")));
        QVERIFY(!SoberFocusMonitor::isSoberX11Window(QString(), QString()));
    }

    void localIpcUsesUserOnlyAccessAndDoesNotRemoveLiveServer()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString name = dir.filePath(QStringLiteral("clicker.sock"));
        QLocalServer owner;
        owner.setSocketOptions(QLocalServer::UserAccessOption);
        QVERIFY(owner.listen(name));

        LocalIpcServer second(name);
        QString error;
        QVERIFY(!second.listen(&error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(second.socketOptions(), QLocalServer::UserAccessOption);

        QLocalSocket probe;
        probe.connectToServer(name);
        QVERIFY(probe.waitForConnected(500));
        QTRY_VERIFY_WITH_TIMEOUT(owner.hasPendingConnections(), 500);
    }

    void localIpcRemovesOnlyStaleSocketAndListens()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString name = dir.filePath(QStringLiteral("stale.sock"));
        QFile stale(name);
        QVERIFY(stale.open(QIODevice::WriteOnly));
        stale.write("stale");
        stale.close();

        LocalIpcServer server(name);
        QString error;
        QVERIFY2(server.listen(&error), qPrintable(error));
        QVERIFY(server.isListening());
        QCOMPARE(server.socketOptions(), QLocalServer::UserAccessOption);
    }

    void localIpcClientRequiresAcknowledgementAndValidStatus()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString name = dir.filePath(QStringLiteral("client.sock"));
        std::mutex mutex;
        std::condition_variable ready;
        bool listening = false;
        bool listenSucceeded = false;
        QThread *serverThread = QThread::create([&] {
            QLocalServer server;
            listenSucceeded = server.listen(name);
            QEventLoop loop;
            if (listenSucceeded) {
                QObject::connect(&server, &QLocalServer::newConnection, &server, [&] {
                    QLocalSocket *peer = server.nextPendingConnection();
                    QObject::connect(peer, &QLocalSocket::readyRead, peer, [peer] {
                        peer->readAll();
                        peer->write("ok\n");
                        peer->flush();
                        peer->disconnectFromServer();
                    });
                    QObject::connect(peer, &QLocalSocket::disconnected, &loop, &QEventLoop::quit);
                });
            }
            {
                std::lock_guard<std::mutex> lock(mutex);
                listening = true;
            }
            ready.notify_one();
            if (listenSucceeded)
                loop.exec();
        });
        serverThread->start();
        {
            std::unique_lock<std::mutex> lock(mutex);
            ready.wait_for(lock, std::chrono::seconds(2), [&] { return listening; });
        }
        QString error;
        const bool sent = listenSucceeded &&
                          LocalIpcClient::sendCommand(name, QStringLiteral("show"), nullptr, &error);
        serverThread->quit();
        serverThread->wait();
        delete serverThread;
        QVERIFY2(sent, qPrintable(error));

        QVERIFY(LocalIpcClient::validStatusReply(QByteArrayLiteral("{\"running\":true}\n")));
        QVERIFY(!LocalIpcClient::validStatusReply(QByteArrayLiteral("not json\n")));
        QVERIFY(!LocalIpcClient::validStatusReply(QByteArrayLiteral("{}\n")));
    }

    void localIpcCommandWaitsForCompleteLine()
    {
        QByteArray buffer;
        QString command;
        QVERIFY(!takeIpcCommand(buffer, QByteArrayLiteral("emer"), &command));
        QCOMPARE(command, QString());
        QVERIFY(takeIpcCommand(buffer, QByteArrayLiteral("gency-stop\n"), &command));
        QCOMPARE(command, QStringLiteral("emergency-stop"));
    }

    void soberTargetIsRejectedWithoutProductionFocusMonitor()
    {
        struct RestoreEnvironment {
            QByteArray signature = qgetenv("HYPRLAND_INSTANCE_SIGNATURE");
            bool hadSignature = qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE");
            ~RestoreEnvironment() {
                if (hadSignature)
                    qputenv("HYPRLAND_INSTANCE_SIGNATURE", signature);
                else
                    qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
            }
        } restore;
        qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath(QStringLiteral("config.json"));
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);
        if (backend.autoKeyAvailable())
            QSKIP("This test requires focus detection to be unavailable");
        backend.setClickTarget(QStringLiteral("sober"));
        QCOMPARE(backend.clickTarget(), QStringLiteral("any"));
        QVERIFY(!backend.error().isEmpty());
    }

    void autoKeyStartsFromProductionFocusMonitorInitialState()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString runtime = dir.filePath(QStringLiteral("runtime"));
        const QString hyprDir = runtime + QStringLiteral("/hypr/clicker-test");
        const QString binDir = dir.filePath(QStringLiteral("bin"));
        QVERIFY(QDir().mkpath(hyprDir));
        QVERIFY(QDir().mkpath(binDir));

        QLocalServer focusEvents;
        const QString eventSocket = hyprDir + QStringLiteral("/.socket2.sock");
        QVERIFY(focusEvents.listen(eventSocket));

        QFile hyprctl(binDir + QStringLiteral("/hyprctl"));
        QVERIFY(hyprctl.open(QIODevice::WriteOnly));
        hyprctl.write("#!/bin/sh\nprintf '%s\\n' '{\"class\":\"org.vinegarhq.Sober\"}'\n");
        hyprctl.close();
        QVERIFY(hyprctl.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

        struct RestoreEnvironment {
            QByteArray path = qgetenv("PATH");
            QByteArray runtime = qgetenv("XDG_RUNTIME_DIR");
            QByteArray signature = qgetenv("HYPRLAND_INSTANCE_SIGNATURE");
            bool hadRuntime = qEnvironmentVariableIsSet("XDG_RUNTIME_DIR");
            bool hadSignature = qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE");
            ~RestoreEnvironment() {
                qputenv("PATH", path);
                if (hadRuntime)
                    qputenv("XDG_RUNTIME_DIR", runtime);
                else
                    qunsetenv("XDG_RUNTIME_DIR");
                if (hadSignature)
                    qputenv("HYPRLAND_INSTANCE_SIGNATURE", signature);
                else
                    qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
            }
        } restore;
        qputenv("PATH", (binDir.toLocal8Bit() + ":" + restore.path));
        qputenv("XDG_RUNTIME_DIR", runtime.toLocal8Bit());
        qputenv("HYPRLAND_INSTANCE_SIGNATURE", "clicker-test");

        FakeSink clickSink;
        FakeKeySink keySink;
        Backend::Options options;
        options.configPath = dir.filePath(QStringLiteral("config.json"));
        options.sink = &clickSink;
        options.keySink = &keySink;
        options.globalHotkeys = false;
        Backend backend(options);
        backend.setMode(QStringLiteral("key"));
        QCOMPARE(backend.addAutoKey(), 0);
        QVERIFY(backend.setAutoKey(0, Qt::Key_Z));
        backend.setKeyInterval(5);
        QVERIFY(backend.autoKeyAvailable());
        QVERIFY(backend.soberFocused());
        backend.start();
        QVERIFY(backend.keying());
        QTRY_VERIFY_WITH_TIMEOUT(keySink.presses > 0, 1000);

        QTRY_VERIFY_WITH_TIMEOUT(focusEvents.hasPendingConnections(), 1000);
        QLocalSocket *eventClient = focusEvents.nextPendingConnection();
        QVERIFY(eventClient);
        eventClient->write("activewindow>>org.vinegarhq.Other,Other\n");
        eventClient->flush();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.soberFocused(), 1000);
        const int stoppedAt = keySink.presses;
        QTest::qWait(40);
        QCOMPARE(keySink.presses, stoppedAt);
        delete eventClient;

        backend.stop();
    }

    void shortcutFromNamedKeys()
    {
        QCOMPARE(Hotkey::fromQt(Qt::Key_F12).key, QStringLiteral("F12"));
        QCOMPARE(Hotkey::fromQt(Qt::Key_Space).key, QStringLiteral("space"));
        QCOMPARE(Hotkey::fromQt(Qt::Key_Left).key, QStringLiteral("left"));
        QCOMPARE(Hotkey::fromQt(Qt::Key_PageUp).key, QStringLiteral("Prior"));
    }

    void shortcutUsesThePhysicalKeyForShiftedPunctuation()
    {
        QCOMPARE(Hotkey::fromQt(Qt::Key_Question).key, QStringLiteral("slash"));
        QCOMPARE(Hotkey::fromQt(Qt::Key_Plus).key, QStringLiteral("equal"));
    }

    void shortcutAllowsBareKeys()
    {
        QVERIFY(!Hotkey::fromQt(Qt::Key_Shift).valid());
        QVERIFY(!Hotkey::fromQt(Qt::Key_Control).valid());

        const auto key = Hotkey::fromQt(Qt::Key_X);
        QVERIFY(key.valid());
        QCOMPARE(key.key, QStringLiteral("X"));
    }

    void linuxKeyCodesMapTheSupportedKeys()
    {
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("Z")), int(KEY_Z));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("X")), int(KEY_X));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("F6")), int(KEY_F6));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("F10")), int(KEY_F10));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("F11")), int(KEY_F11));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("F12")), int(KEY_F12));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("F13")), int(KEY_F13));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("F24")), int(KEY_F24));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("F25")), 0);
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("space")), int(KEY_SPACE));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("Escape")), int(KEY_ESC));
        QCOMPARE(Hotkey::linuxKeyCode(QStringLiteral("not-a-key")), 0);
    }

    void linuxKeyCodesAreUnique()
    {
        const QList<int> codes = Hotkey::linuxKeyCodes();
        QList<int> unique;
        for (int code : codes) {
            if (!unique.contains(code))
                unique.append(code);
        }
        QCOMPARE(unique.size(), codes.size());
        QVERIFY(codes.contains(int(KEY_0)));
        QVERIFY(codes.contains(int(KEY_9)));
        QVERIFY(codes.contains(int(KEY_F1)));
        QVERIFY(codes.contains(int(KEY_F24)));
    }

    void bindCodeIsLua()
    {
        const auto key = Hotkey::fromQt(Qt::Key_C);
        const QString code = Hotkey::bindCode(key, QStringLiteral("/usr/bin/clicker"),
                                              {QStringLiteral("--toggle")}, QStringLiteral("Clicker"));
        QVERIFY(code.contains(QStringLiteral("hl.bind(\"C\"")));
        QVERIFY(code.contains(QStringLiteral("hl.dsp.exec_cmd(\"'/usr/bin/clicker' '--toggle'\")")));
        QVERIFY(code.contains(QStringLiteral("description = \"Clicker\"")));
        QVERIFY(code.contains(QStringLiteral("repeating = false")));

        QCOMPARE(Hotkey::unbindCode(key), QStringLiteral("hl.unbind(\"C\")"));
    }

    void stringsAreEscaped()
    {
        QCOMPARE(Hotkey::luaString(QStringLiteral("a\"b\\c")), QStringLiteral("\"a\\\"b\\\\c\""));
        QCOMPARE(Hotkey::shellQuote(QStringLiteral("it's here")), QStringLiteral("'it'\\''s here'"));
    }

    void hyprctlRunnerCapturesOutputAndReportsFailure()
    {
        const QString printfPath = QStandardPaths::findExecutable(QStringLiteral("printf"));
        const QString falsePath = QStandardPaths::findExecutable(QStringLiteral("false"));
        QVERIFY(!printfPath.isEmpty());
        QVERIFY(!falsePath.isEmpty());

        QByteArray output;
        QString error;
        QVERIFY2(Hyprctl::run(printfPath, {QStringLiteral("hello")}, &output, &error),
                 qPrintable(error));
        QCOMPARE(output, QByteArray("hello"));
        QVERIFY(!Hyprctl::run(falsePath, {}, nullptr, &error));
        QCOMPARE(error, QStringLiteral("hyprctl failed."));
    }

    void bindConflictIsReported()
    {
        const QByteArray binds = R"([
            {"modmask": 0, "key": "F12", "submap": "", "mouse": false,
             "description": "Screenshot", "dispatcher": "__lua", "arg": "1"},
            {"modmask": 0, "key": "C", "submap": "", "mouse": false,
             "description": "Clicker", "dispatcher": "__lua", "arg": "2"},
            {"modmask": 0, "key": "F12", "submap": "resize", "mouse": false,
             "description": "", "dispatcher": "resizeactive", "arg": ""}
        ])";

        const auto f12 = Hotkey::fromQt(Qt::Key_F12);
        QCOMPARE(Hotkey::conflict(binds, f12), QStringLiteral("Screenshot"));

        // Our own binding never counts as a conflict.
        const auto c = Hotkey::fromQt(Qt::Key_C);
        QVERIFY(Hotkey::conflict(binds, c).isEmpty());
        QVERIFY(Hotkey::hasBind(binds, c, QStringLiteral("Clicker")));

        // The same key in a submap does not block the default one.
        const auto free = Hotkey::fromQt(Qt::Key_B);
        QVERIFY(Hotkey::conflict(binds, free).isEmpty());
    }

    void settingsRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("config.json");

        Settings settings;
        settings.interval = 42;
        settings.jitter = 5;
        settings.button = "right";
        settings.doubleClick = true;
        settings.limit = 12;
        settings.delay = 3;
        settings.fixedPosition = true;
        settings.x = 300;
        settings.y = -20;
        settings.hotkeys = {{QStringLiteral("C")},
                            {QStringLiteral("F12")}};

        QString error;
        QVERIFY2(settings.save(path, &error), qPrintable(error));

        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.interval, 42);
        QCOMPARE(loaded.jitter, 5);
        QCOMPARE(loaded.button, QStringLiteral("right"));
        QVERIFY(loaded.doubleClick);
        QCOMPARE(loaded.limit, 12);
        QCOMPARE(loaded.delay, 3);
        QVERIFY(loaded.fixedPosition);
        QCOMPARE(loaded.x, 300);
        QCOMPARE(loaded.y, -20);
        QCOMPARE(loaded.hotkeys.size(), 2);
        QCOMPARE(loaded.hotkeys[0].key, QStringLiteral("C"));
        QCOMPARE(loaded.hotkeys[1].key, QStringLiteral("F12"));
    }

    void settingsDoNotWriteLegacyModifierMasks()
    {
        const QJsonArray hotkeys = Settings().toJson().value(QStringLiteral("hotkeys")).toArray();
        QCOMPARE(hotkeys.size(), 1);
        QVERIFY(!hotkeys.first().toObject().contains(QStringLiteral("mods")));
    }

    void settingsMigrateLegacyConfigToDefaultProfile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"interval":37,"autoKeys":[{"key":"Z"}],"clickTarget":"sober"})");
        file.close();
        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.activeProfile, QStringLiteral("Default"));
        QVERIFY(loaded.profiles.contains(QStringLiteral("Default")));
        QCOMPARE(loaded.interval, 37);
        QCOMPARE(loaded.autoKeys.first().key, QStringLiteral("Z"));
        QCOMPARE(loaded.clickTarget, QStringLiteral("sober"));
    }

    void backendPersistsLegacyProfileMigration()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"interval":44})");
        file.close();
        FakeSink sink;
        Backend::Options options;
        options.configPath = path;
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);
        QFile migrated(path);
        QVERIFY(migrated.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(migrated.readAll()).object();
        QCOMPARE(root.value(QStringLiteral("activeProfile")).toString(), QStringLiteral("Default"));
        QVERIFY(root.value(QStringLiteral("profiles")).toObject().contains(QStringLiteral("Default")));
        QCOMPARE(backend.interval(), 44);
    }

    void settingsPersistProfilesAndEmergencyShortcut()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        Settings settings;
        settings.activeProfile = QStringLiteral("Raid");
        settings.emergencyStop = {QStringLiteral("F12")};
        settings.profiles.insert(QStringLiteral("Default"), settings.toJson());
        settings.interval = 27;
        settings.profiles.insert(QStringLiteral("Raid"), settings.toJson());
        QString error;
        QVERIFY2(settings.save(path, &error), qPrintable(error));
        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.activeProfile, QStringLiteral("Raid"));
        QCOMPARE(loaded.interval, 27);
        QCOMPARE(loaded.emergencyStop.key, QStringLiteral("F12"));
        QCOMPARE(loaded.profiles.size(), 2);
    }

    void startStopShortcutDefaultsAndPersistsAcrossProfiles()
    {
        Settings defaults;
        QCOMPARE(defaults.startStop.key, QStringLiteral("F11"));
        QVERIFY(defaults.startStopEnabled);

        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        Settings settings;
        settings.activeProfile = QStringLiteral("Raid");
        settings.startStop = {QStringLiteral("F10")};
        settings.startStopEnabled = false;
        settings.profiles.insert(QStringLiteral("Default"), settings.toJson());
        settings.profiles.insert(QStringLiteral("Raid"), settings.toJson());
        QString error;
        QVERIFY2(settings.save(path, &error), qPrintable(error));

        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.startStop.key, QStringLiteral("F10"));
        QVERIFY(!loaded.startStopEnabled);
    }

    void legacySettingsKeepAnExistingF11Binding()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        QJsonObject legacy = Settings().toJson();
        legacy.insert(QStringLiteral("hotkeys"), QJsonArray{
            QJsonObject{{QStringLiteral("key"), QStringLiteral("F11")}}
        });
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(legacy).toJson());
        file.close();

        const Settings loaded = Settings::load(path);
        QVERIFY(!loaded.startStopEnabled);
        QCOMPARE(loaded.hotkeys.size(), 1);
        QCOMPARE(loaded.hotkeys.first().key, QStringLiteral("F11"));
    }

    void settingsFallBackToDefaults()
    {
        QTemporaryDir dir;
        const Settings loaded = Settings::load(dir.filePath("missing.json"));
        QCOMPARE(loaded.interval, 100);
        QCOMPARE(loaded.button, QStringLiteral("left"));
        QCOMPARE(loaded.delay, 0);
        QCOMPARE(loaded.hotkeys.size(), 1);
        QCOMPARE(loaded.hotkeys[0].key, QStringLiteral("F9"));
    }

    void settingsKeepTheDefaultHotkeyWhenTheFileHasNone()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"interval": 25})");
        file.close();

        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.interval, 25);
        QCOMPARE(loaded.hotkeys.size(), 1);
        QCOMPARE(loaded.hotkeys[0].key, QStringLiteral("F9"));
    }

    void settingsLoadTheOldSingleHotkey()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"interval": 25, "hotkey": {"mods": 5, "key": "C"}})");
        file.close();

        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.hotkeys.size(), 1);
        QCOMPARE(loaded.hotkeys[0].key, QStringLiteral("C"));
    }

    void settingsDropDuplicateAndExtraHotkeys()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({
            "hotkeys": [
                {"mods": 65, "key": "F9"},
                {"mods": 65, "key": "F9"},
                {"mods": 65, "key": "F10"},
                {"mods": 65, "key": "F11"},
                {"mods": 65, "key": "F12"}
            ]
        })");
        file.close();

        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.hotkeys.size(), 3);
        QCOMPARE(loaded.hotkeys[0].key, QStringLiteral("F9"));
        QCOMPARE(loaded.hotkeys[1].key, QStringLiteral("F10"));
        QCOMPARE(loaded.hotkeys[2].key, QStringLiteral("F11"));
    }

    void settingsRememberAClearedHotkey()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");

        Settings settings;
        settings.hotkeys.clear();
        QString error;
        QVERIFY2(settings.save(path, &error), qPrintable(error));

        const Settings loaded = Settings::load(path);
        QVERIFY(loaded.hotkeys.isEmpty());
    }

    void bindingsCanBeAddedEditedAndRemoved()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;

        Backend backend(options);
        QCOMPARE(backend.bindings().size(), 1);
        QVERIFY(backend.bindings()[0].toMap().value("set").toBool());

        QCOMPARE(backend.addBinding(), 1);
        QCOMPARE(backend.bindings().size(), 2);
        QVERIFY(!backend.bindings()[1].toMap().value("set").toBool());

        QVERIFY(backend.setBindingKey(1, Qt::Key_F10));
        QCOMPARE(backend.bindings()[1].toMap().value("label").toString(),
                 QStringLiteral("F10"));
        QVERIFY(backend.error().isEmpty());
        QVERIFY(!backend.feedback().isEmpty());

        Backend again(options);
        QCOMPARE(again.bindings().size(), 2);
        QCOMPARE(again.bindings()[1].toMap().value("label").toString(),
                 QStringLiteral("F10"));

        again.removeBinding(1);
        QCOMPARE(again.bindings().size(), 1);
        again.removeBinding(0);
        QVERIFY(again.bindings().isEmpty());
        again.resetBindings();
        QCOMPARE(again.bindings().size(), 1);
        QCOMPARE(again.bindings()[0].toMap().value("label").toString(),
                 QStringLiteral("F9"));
    }

    void duplicateBindingsAreRejected()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;

        Backend backend(options);
        QCOMPARE(backend.addBinding(), 1);

        QVERIFY(!backend.setBindingKey(1, Qt::Key_F9));
        QVERIFY(backend.error().contains(QStringLiteral("already used")));
        QVERIFY(!backend.bindings()[1].toMap().value("set").toBool());

        QVERIFY(backend.setBindingKey(1, Qt::Key_F10));
        QCOMPARE(backend.bindings()[1].toMap().value("label").toString(),
                 QStringLiteral("F10"));
        QVERIFY(backend.error().isEmpty());
    }

    void specialLocalKeysAreDetected()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;

        Backend backend(options);
        QVERIFY(!backend.spaceKeyBound());
        QVERIFY(!backend.quitKeyBound());
        QCOMPARE(backend.addBinding(), 1);

        QVERIFY(backend.setBindingKey(1, Qt::Key_Space));
        QVERIFY(backend.spaceKeyBound());
        QVERIFY(!backend.quitKeyBound());

        QVERIFY(backend.setBindingKey(1, Qt::Key_Q));
        QVERIFY(backend.quitKeyBound());
        QVERIFY(!backend.spaceKeyBound());

        QVERIFY(backend.setBindingKey(1, Qt::Key_Escape));
        QCOMPARE(backend.bindings()[1].toMap().value("label").toString(),
                 QStringLiteral("Escape"));
    }

    void atMostThreeBindings()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;

        Backend backend(options);
        QCOMPARE(backend.addBinding(), 1);
        QCOMPARE(backend.addBinding(), 2);
        QCOMPARE(backend.addBinding(), -1);
        QCOMPARE(backend.bindings().size(), 3);
        QVERIFY(!backend.error().isEmpty());
    }

    void settingsAutoKeysRoundTrip()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");

        Settings settings;
        settings.autoKeys = {{QStringLiteral("Z")},
                             {QStringLiteral("F6")}};
        settings.keyInterval = 42;
        QString error;
        QVERIFY2(settings.save(path, &error), qPrintable(error));

        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.keyInterval, 42);
        QCOMPARE(loaded.autoKeys.size(), 2);
        QCOMPARE(loaded.autoKeys[0].key, QStringLiteral("Z"));
        QCOMPARE(loaded.autoKeys[1].key, QStringLiteral("F6"));
    }

    void settingsSequenceRoundTrip()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");

        Settings settings;
        SequenceStep click;
        click.type = QStringLiteral("click");
        click.button = QStringLiteral("right");
        click.x = 120;
        click.y = -45;
        click.hasPosition = true;
        SequenceStep key;
        key.type = QStringLiteral("key");
        key.key = QStringLiteral("A");
        SequenceStep wait;
        wait.type = QStringLiteral("wait");
        wait.waitMs = 250;
        settings.sequence = {click, key, wait};
        settings.sequenceRepeat = 3;
        settings.feedbackSound = true;
        settings.feedbackNotify = true;
        QString error;
        QVERIFY2(settings.save(path, &error), qPrintable(error));

        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.sequence.size(), 3);
        QCOMPARE(loaded.sequence[0].type, QStringLiteral("click"));
        QCOMPARE(loaded.sequence[0].button, QStringLiteral("right"));
        QCOMPARE(loaded.sequence[0].x, 120);
        QCOMPARE(loaded.sequence[0].y, -45);
        QVERIFY(loaded.sequence[0].hasPosition);
        QCOMPARE(loaded.sequence[1].type, QStringLiteral("key"));
        QCOMPARE(loaded.sequence[1].key, QStringLiteral("A"));
        QCOMPARE(loaded.sequence[2].type, QStringLiteral("wait"));
        QCOMPARE(loaded.sequence[2].waitMs, 250);
        QCOMPARE(loaded.sequenceRepeat, 3);
        QVERIFY(loaded.feedbackSound);
        QVERIFY(loaded.feedbackNotify);

        // Out-of-range values in a stored step are clamped on load.
        const Settings clamped = Settings::fromJson(QJsonObject{
            {QStringLiteral("sequence"),
             QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("wait")},
                                    {QStringLiteral("waitMs"), 999999},
                                    {QStringLiteral("x"), 99999999}}}}});
        QCOMPARE(clamped.sequence.size(), 1);
        QCOMPARE(clamped.sequence[0].waitMs, 60000);
        QCOMPARE(clamped.sequence[0].x, 100000);
    }

    void autoKeyLoopOnlyPressesWhileFocused()
    {
        FakeKeySink sink;
        std::atomic<bool> focused{true};
        AutoKeyLoop loop(&sink, &focused);

        loop.begin({Hotkey::linuxKeyCode(QStringLiteral("Z")),
                    Hotkey::linuxKeyCode(QStringLiteral("X"))}, 10);
        const bool started = loop.keying();
        const bool gotPresses = QTest::qWaitFor([&] { return sink.presses >= 4; }, 1500);
        const int lastAfterRun = sink.last;

        focused = false;
        QTest::qWait(40);
        const int paused = sink.presses;
        QTest::qWait(80);
        const int afterPause = sink.presses;

        focused = true;
        const bool resumed = QTest::qWaitFor([&] { return sink.presses > afterPause; }, 1500);

        loop.end();
        QVERIFY(!loop.keying());
        QVERIFY(started);
        QVERIFY(gotPresses);
        QVERIFY(lastAfterRun == KEY_Z || lastAfterRun == KEY_X);
        QCOMPARE(afterPause, paused);
        QVERIFY(resumed);
    }

    void switchingModesStopsTheOtherAutomation()
    {
        QTemporaryDir dir;
        FakeSink clickSink;
        FakeKeySink keySink;
        std::atomic<bool> focused{true};

        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &clickSink;
        options.keySink = &keySink;
        options.soberFocus = &focused;
        options.globalHotkeys = false;
        Backend backend(options);

        QCOMPARE(backend.mode(), QStringLiteral("clicker"));
        backend.setInterval(10);
        backend.start();
        QVERIFY(backend.clicking());
        QTRY_VERIFY_WITH_TIMEOUT(clickSink.clicks > 0, 1500);

        backend.setMode(QStringLiteral("key"));
        QCOMPARE(backend.mode(), QStringLiteral("key"));
        QVERIFY(!backend.clicking());
        const int clicksWhenStopped = clickSink.clicks;
        QTest::qWait(60);
        QCOMPARE(clickSink.clicks, clicksWhenStopped);

        QCOMPARE(backend.addAutoKey(), 0);
        QVERIFY(backend.setAutoKey(0, Qt::Key_Z));
        QCOMPARE(backend.addAutoKey(), 1);
        QVERIFY(backend.setAutoKey(1, Qt::Key_X));
        backend.setKeyInterval(10);
        backend.start();
        QVERIFY(backend.keying());
        QVERIFY(!backend.clicking());
        QTRY_VERIFY_WITH_TIMEOUT(keySink.presses > 0, 1500);

        backend.setMode(QStringLiteral("clicker"));
        QVERIFY(!backend.keying());
        const int keysWhenStopped = keySink.presses;
        QTest::qWait(60);
        QCOMPARE(keySink.presses, keysWhenStopped);

        backend.start();
        QVERIFY(backend.clicking());
        QVERIFY(!backend.keying());
        backend.stop();
    }

    void emergencyStopStopsBothModesAndCanRestartManually()
    {
        QTemporaryDir dir;
        FakeSink clickSink;
        FakeKeySink keySink;
        std::atomic<bool> focused{true};
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &clickSink;
        options.keySink = &keySink;
        options.soberFocus = &focused;
        options.globalHotkeys = false;
        Backend backend(options);
        backend.setInterval(5);
        backend.start();
        QTRY_VERIFY_WITH_TIMEOUT(clickSink.clicks > 0, 1000);
        backend.emergencyStop();
        QVERIFY(!backend.running());
        const int stoppedAt = clickSink.clicks;
        QTest::qWait(40);
        QCOMPARE(clickSink.clicks, stoppedAt);
        QCOMPARE(backend.feedback(), QStringLiteral("Automation stopped"));
        backend.start();
        QVERIFY(backend.clicking());
        backend.stop();
    }

    void emergencyStopStopsAutoKeyWhileFocused()
    {
        QTemporaryDir dir;
        FakeSink clickSink;
        FakeKeySink keySink;
        std::atomic<bool> focused{true};
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &clickSink;
        options.keySink = &keySink;
        options.soberFocus = &focused;
        options.globalHotkeys = false;
        Backend backend(options);
        backend.setMode(QStringLiteral("key"));
        QCOMPARE(backend.addAutoKey(), 0);
        QVERIFY(backend.setAutoKey(0, Qt::Key_Z));
        backend.setKeyInterval(5);
        backend.start();
        QTRY_VERIFY_WITH_TIMEOUT(keySink.presses > 0, 1000);
        backend.emergencyStop();
        QVERIFY(!backend.running());
        const int stoppedAt = keySink.presses;
        QTest::qWait(40);
        QCOMPARE(keySink.presses, stoppedAt);
        QVERIFY(backend.feedback() == QStringLiteral("Automation stopped"));
    }

    void profilesAreIndependentAndSwitchingStopsAutomation()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);
        backend.setInterval(31);
        QVERIFY(backend.createProfile(QStringLiteral("Fast")));
        QVERIFY(backend.selectProfile(QStringLiteral("Fast")));
        QCOMPARE(backend.interval(), 31);
        backend.setInterval(9);
        backend.start();
        QVERIFY(backend.clicking());
        QVERIFY(backend.createProfile(QStringLiteral("Slow")));
        QVERIFY(backend.selectProfile(QStringLiteral("Slow")));
        QVERIFY(!backend.clicking());
        QCOMPARE(backend.interval(), 9);
        backend.setInterval(80);
        QVERIFY(backend.selectProfile(QStringLiteral("Fast")));
        QCOMPARE(backend.interval(), 9);
        QVERIFY(!backend.running());
        QVERIFY(!backend.createProfile(QStringLiteral("fast")));
        Backend selectedAgain(options);
        QCOMPARE(selectedAgain.activeProfile(), QStringLiteral("Fast"));
        QCOMPARE(selectedAgain.interval(), 9);
        QVERIFY(backend.deleteProfile(QStringLiteral("Fast")));
        QVERIFY(backend.profiles().size() >= 2);
        Backend restored(options);
        QCOMPARE(restored.activeProfile(), QStringLiteral("Default"));
        QCOMPARE(restored.interval(), 31);
    }

    void profilesCanBeRenamedAndDuplicatedIndependently()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);
        backend.setInterval(24);
        QVERIFY(backend.renameProfile(QStringLiteral("Farm")));
        QCOMPARE(backend.activeProfile(), QStringLiteral("Farm"));
        QVERIFY(backend.duplicateProfile(QStringLiteral("Farm copy")));
        QCOMPARE(backend.profiles().size(), 2);
        QVERIFY(backend.selectProfile(QStringLiteral("Farm copy")));
        backend.setInterval(91);
        QVERIFY(backend.selectProfile(QStringLiteral("Farm")));
        QCOMPARE(backend.interval(), 24);
    }

    void soberOnlyTargetIsSavedPerProfile()
    {
        QTemporaryDir dir;
        FakeSink sink;
        std::atomic<bool> focus {false};
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.soberFocus = &focus;
        options.globalHotkeys = false;
        Backend backend(options);
        backend.setClickTarget(QStringLiteral("sober"));
        QVERIFY(backend.createProfile(QStringLiteral("Sober")));
        backend.setClickTarget(QStringLiteral("any"));
        QVERIFY(backend.selectProfile(QStringLiteral("Sober")));
        QCOMPARE(backend.clickTarget(), QStringLiteral("sober"));
        QVERIFY(backend.selectProfile(QStringLiteral("Default")));
        QCOMPARE(backend.clickTarget(), QStringLiteral("any"));
    }

    void emergencyShortcutCanBeChangedDisabledAndReset()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);
        QVERIFY(backend.setEmergencyStopKey(Qt::Key_F10));
        QCOMPARE(backend.emergencyStopShortcut(), QStringLiteral("F10"));
        QCOMPARE(backend.addBinding(), 1);
        QVERIFY(!backend.setBindingKey(1, Qt::Key_F10));
        backend.setEmergencyStopEnabled(false);
        QVERIFY(!backend.emergencyStopEnabled());
        backend.resetEmergencyStopKey();
        QCOMPARE(backend.emergencyStopShortcut(), QStringLiteral("F12"));
    }

    void startStopShortcutCanBeChangedDisabledAndRejectConflicts()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);

        QCOMPARE(backend.startStopShortcut(), QStringLiteral("F11"));
        QVERIFY(backend.startStopEnabled());
        QVERIFY(backend.setStartStopKey(Qt::Key_F10));
        QCOMPARE(backend.startStopShortcut(), QStringLiteral("F10"));
        QVERIFY(backend.addBinding() >= 0);
        QVERIFY(!backend.setBindingKey(1, Qt::Key_F10));
        QVERIFY(backend.addAutoKey() >= 0);
        QVERIFY(!backend.setAutoKey(0, Qt::Key_F10));
        QVERIFY(!backend.setEmergencyStopKey(Qt::Key_F10));

        backend.setStartStopEnabled(false);
        QVERIFY(!backend.startStopEnabled());
        backend.resetStartStopKey();
        QCOMPARE(backend.startStopShortcut(), QStringLiteral("F11"));
    }

    void startStopToggleActsOnTheSelectedMode()
    {
        QTemporaryDir dir;
        FakeSink clickSink;
        FakeKeySink keySink;
        std::atomic<bool> focused{true};
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &clickSink;
        options.keySink = &keySink;
        options.soberFocus = &focused;
        options.globalHotkeys = false;
        Backend backend(options);

        QCOMPARE(backend.addAutoKey(), 0);
        QVERIFY(backend.setAutoKey(0, Qt::Key_Z));
        backend.setMode(QStringLiteral("key"));
        backend.toggle();
        QVERIFY(backend.keying());
        backend.toggle();
        QVERIFY(!backend.keying());

        backend.setMode(QStringLiteral("clicker"));
        backend.toggle();
        QVERIFY(backend.clicking());
        backend.toggle();
        QVERIFY(!backend.clicking());
    }

    void startDelayCanBeCancelled()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);

        backend.setDelay(1);
        backend.start();
        QVERIFY(backend.starting());
        QVERIFY(!backend.clicking());
        QCOMPARE(backend.countdown(), 1);

        backend.stop();
        QVERIFY(!backend.starting());
        QCOMPARE(backend.countdown(), 0);

        QTest::qWait(1200);
        QVERIFY(!backend.clicking());
        QCOMPARE(sink.clicks, 0);
        QCOMPARE(backend.clicks(), qint64(0));
    }

    void startDelayBeginsClickingAfterTheCountdown()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);

        backend.setDelay(1);
        backend.setInterval(10);
        QElapsedTimer timer;
        timer.start();
        backend.start();
        QVERIFY(backend.starting());
        QVERIFY(!backend.clicking());

        QTRY_VERIFY_WITH_TIMEOUT(!backend.starting(), 2500);
        QVERIFY(backend.clicking());
        QVERIFY(timer.elapsed() >= 800);
        QTRY_VERIFY_WITH_TIMEOUT(backend.clicks() >= 1, 1500);
        backend.stop();
    }

    void clicksUntilTheLimit()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);

        backend.setInterval(10);
        backend.setDoubleClick(true);
        backend.setLimit(5);
        backend.setButton("right");

        QSignalSpy clicksChanged(&backend, &Backend::clicksChanged);
        backend.start();
        QVERIFY(backend.clicking());

        QTRY_VERIFY_WITH_TIMEOUT(!backend.clicking(), 3000);
        QCOMPARE(sink.clicks, 5);
        QCOMPARE(backend.clicks(), qint64(5));
        QCOMPARE(sink.last, MouseButton::Right);
        QVERIFY(backend.error().isEmpty());
    }

    void stopIsImmediate()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);

        backend.setInterval(5000);
        backend.start();
        QVERIFY(backend.clicking());
        QTRY_VERIFY_WITH_TIMEOUT(backend.clicks() >= 1, 1500);

        QElapsedTimer timer;
        timer.start();
        backend.stop();
        QVERIFY(timer.elapsed() < 500);
        QVERIFY(!backend.clicking());
        QVERIFY(backend.clicks() >= 1);
    }

    void toggleAndSettingsAreRemembered()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;

        {
            Backend backend(options);
            backend.setInterval(37);
            backend.setJitter(3);
            backend.setButton("middle");
            backend.setLimit(9);
            backend.setFixedPosition(true);
            backend.setPosition(120, 80);
            QCOMPARE(backend.button(), QStringLiteral("middle"));
        }

        Backend again(options);
        QCOMPARE(again.interval(), 37);
        QCOMPARE(again.jitter(), 3);
        QCOMPARE(again.button(), QStringLiteral("middle"));
        QCOMPARE(again.limit(), 9);
        QVERIFY(again.fixedPosition());
        QCOMPARE(again.positionX(), 120);
        QCOMPARE(again.positionY(), 80);
    }

    void settingsClampStoredPositions()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("config.json");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"x": 99999999, "y": -99999999})");
        file.close();

        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.x, 100000);
        QCOMPARE(loaded.y, -100000);
    }

    void setPositionClampsToTheUiRange()
    {
        QTemporaryDir dir;
        FakeSink sink;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);

        backend.setPosition(99999999, -99999999);
        QCOMPARE(backend.positionX(), 100000);
        QCOMPARE(backend.positionY(), -100000);
    }

    void clickingStopsWhenTheSinkFails()
    {
        QTemporaryDir dir;
        FakeSink sink;
        sink.working = false;
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.globalHotkeys = false;
        Backend backend(options);

        backend.setInterval(10);
        backend.start();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.clicking(), 2000);
        QVERIFY(!backend.error().isEmpty());
    }

    void backendSequenceRunsStepsInOrder()
    {
        QTemporaryDir dir;
        FakeSink sink;
        FakeKeySink keySink;
        std::atomic<bool> focus {false};
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.keySink = &keySink;
        options.soberFocus = &focus;
        options.globalHotkeys = false;
        Backend backend(options);

        backend.setMode(QStringLiteral("sequence"));
        QCOMPARE(backend.addSequenceStep(), 0);
        backend.setSequenceStepButton(0, QStringLiteral("right"));
        QCOMPARE(backend.addSequenceStep(), 1);
        backend.setSequenceStepType(1, QStringLiteral("key"));
        QVERIFY(backend.setSequenceStepKey(1, Qt::Key_A));
        QCOMPARE(backend.addSequenceStep(), 2);
        backend.setSequenceStepType(2, QStringLiteral("wait"));
        backend.setSequenceStepWait(2, 20);
        backend.setSequenceRepeat(2);

        backend.start();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.sequencing(), 3000);
        QCOMPARE(sink.clicks, 2);
        QCOMPARE(sink.last, MouseButton::Right);
        QCOMPARE(keySink.presses, 2);
        QCOMPARE(keySink.last, int(KEY_A));
        QCOMPARE(backend.sequenceActions(), qint64(4));
        QVERIFY(backend.error().isEmpty());
    }

    void sequenceStepsCanBeEditedMovedAndRemoved()
    {
        QTemporaryDir dir;
        FakeSink sink;
        std::atomic<bool> focus {false};
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.soberFocus = &focus;
        options.globalHotkeys = false;
        Backend backend(options);

        QCOMPARE(backend.addSequenceStep(), 0);
        QCOMPARE(backend.addSequenceStep(), 1);
        backend.setSequenceStepType(1, QStringLiteral("key"));
        QCOMPARE(backend.addSequenceStep(), 2);
        backend.setSequenceStepType(2, QStringLiteral("wait"));
        backend.setSequenceStepPosition(0, 99999999, -99999999, true);
        QCOMPARE(backend.sequenceSteps().size(), 3);
        QCOMPARE(backend.sequenceSteps().at(0).toMap().value(QStringLiteral("x")).toInt(), 100000);
        QCOMPARE(backend.sequenceSteps().at(0).toMap().value(QStringLiteral("y")).toInt(), -100000);

        backend.moveSequenceStep(0, 1);
        QCOMPARE(backend.sequenceSteps().at(0).toMap().value(QStringLiteral("type")).toString(),
                 QStringLiteral("key"));
        QCOMPARE(backend.sequenceSteps().at(1).toMap().value(QStringLiteral("type")).toString(),
                 QStringLiteral("click"));

        backend.removeSequenceStep(2);
        QCOMPARE(backend.sequenceSteps().size(), 2);
        backend.setSequenceRepeat(99999999);
        QCOMPARE(backend.sequenceRepeat(), 1000000);
    }

    void sequenceStopsAtTheClickLimit()
    {
        QTemporaryDir dir;
        FakeSink sink;
        std::atomic<bool> focus {false};
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.soberFocus = &focus;
        options.globalHotkeys = false;
        Backend backend(options);

        backend.setMode(QStringLiteral("sequence"));
        backend.setLimit(2);
        QCOMPARE(backend.addSequenceStep(), 0);
        backend.start();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.sequencing(), 3000);
        QCOMPARE(sink.clicks, 2);
    }

    void feedbackSettingsPersistAcrossProfiles()
    {
        QTemporaryDir dir;
        FakeSink sink;
        std::atomic<bool> focus {false};
        Backend::Options options;
        options.configPath = dir.filePath("config.json");
        options.sink = &sink;
        options.soberFocus = &focus;
        options.globalHotkeys = false;
        Backend backend(options);

        backend.setFeedbackSound(true);
        backend.setFeedbackNotify(true);
        QVERIFY(backend.feedbackSound());
        QVERIFY(backend.feedbackNotify());
        QVERIFY(backend.createProfile(QStringLiteral("Other")));
        QVERIFY(backend.selectProfile(QStringLiteral("Other")));
        QVERIFY(backend.feedbackSound());
        QVERIFY(backend.feedbackNotify());

        Backend reloaded(options);
        QVERIFY(reloaded.feedbackSound());
        QVERIFY(reloaded.feedbackNotify());
    }

    void uinputWritesReachTheDescriptor()
    {
        int descriptors[2] = {-1, -1};
        QVERIFY(::pipe(descriptors) == 0);
        const QByteArray payload = QByteArrayLiteral("press and release");

        QVERIFY(writeUinputEvents(descriptors[1], payload.constData(), payload.size()));
        ::close(descriptors[1]);
        descriptors[1] = -1;

        char buffer[64] = {};
        const ssize_t count = ::read(descriptors[0], buffer, sizeof(buffer));
        ::close(descriptors[0]);
        QCOMPARE(static_cast<qint64>(count), static_cast<qint64>(payload.size()));
        QCOMPARE(QByteArray(buffer, static_cast<int>(count)), payload);
    }

    void uinputWritesLargeBatchesCompletely()
    {
        int descriptors[2] = {-1, -1};
        QVERIFY(::pipe(descriptors) == 0);
        const QByteArray payload(1024 * 1024, 'x');

        QByteArray received;
        received.reserve(payload.size());
        std::thread reader([&] {
            char buffer[4096];
            while (received.size() < payload.size()) {
                const ssize_t count = ::read(descriptors[0], buffer, sizeof(buffer));
                if (count <= 0)
                    break;
                received.append(buffer, static_cast<int>(count));
            }
        });

        const bool result = writeUinputEvents(descriptors[1], payload.constData(), payload.size());
        ::close(descriptors[1]);
        reader.join();
        ::close(descriptors[0]);

        QVERIFY(result);
        QCOMPARE(received, payload);
    }

    void uinputWritesFailOnABadDescriptor()
    {
        QVERIFY(!writeUinputEvents(-1, "x", 1));
    }
};

QTEST_MAIN(ClickerTests)
#include "clicker_tests.moc"
