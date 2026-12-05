#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "clickloop.h"
#include "hotkey.h"
#include "settings.h"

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

class ClickerTests : public QObject {
    Q_OBJECT

private slots:
    void shortcutFromLetter()
    {
        const auto key = Hotkey::fromQt(Qt::Key_C, Qt::MetaModifier | Qt::ShiftModifier);
        QVERIFY(key.valid());
        QVERIFY(key.usable());
        QCOMPARE(key.mods, unsigned(Hotkey::Super | Hotkey::Shift));
        QCOMPARE(key.key, QStringLiteral("C"));
        QCOMPARE(Hotkey::label(key), QStringLiteral("SUPER + SHIFT + C"));
    }

    void shortcutFromNamedKeys()
    {
        QCOMPARE(Hotkey::fromQt(Qt::Key_F12, Qt::ControlModifier).key, QStringLiteral("F12"));
        QCOMPARE(Hotkey::fromQt(Qt::Key_Space, Qt::AltModifier).key, QStringLiteral("space"));
        QCOMPARE(Hotkey::fromQt(Qt::Key_Left, Qt::MetaModifier).key, QStringLiteral("left"));
        QCOMPARE(Hotkey::fromQt(Qt::Key_PageUp, Qt::MetaModifier).key, QStringLiteral("Prior"));
    }

    void shortcutUsesThePhysicalKeyForShiftedPunctuation()
    {
        QCOMPARE(Hotkey::fromQt(Qt::Key_Question, Qt::ControlModifier | Qt::ShiftModifier).key,
                 QStringLiteral("slash"));
        QCOMPARE(Hotkey::fromQt(Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier).key,
                 QStringLiteral("equal"));
    }

    void shortcutNeedsARealModifier()
    {
        QVERIFY(!Hotkey::fromQt(Qt::Key_Shift, Qt::ShiftModifier).valid());
        QVERIFY(!Hotkey::fromQt(Qt::Key_Control, Qt::ControlModifier).valid());

        const auto bare = Hotkey::fromQt(Qt::Key_X, Qt::NoModifier);
        QVERIFY(bare.valid());
        QVERIFY(!bare.usable());

        const auto shifted = Hotkey::fromQt(Qt::Key_X, Qt::ShiftModifier);
        QVERIFY(!shifted.usable());

        QVERIFY(Hotkey::fromQt(Qt::Key_X, Qt::ControlModifier).usable());
    }

    void bindCodeIsLua()
    {
        const auto key = Hotkey::fromQt(Qt::Key_C, Qt::MetaModifier | Qt::ShiftModifier);
        const QString code = Hotkey::bindCode(key, QStringLiteral("/usr/bin/clicker"),
                                              {QStringLiteral("--toggle")}, QStringLiteral("Clicker"));
        QVERIFY(code.contains(QStringLiteral("hl.bind(\"SUPER + SHIFT + C\"")));
        QVERIFY(code.contains(QStringLiteral("hl.dsp.exec_cmd(\"'/usr/bin/clicker' '--toggle'\")")));
        QVERIFY(code.contains(QStringLiteral("description = \"Clicker\"")));

        QCOMPARE(Hotkey::unbindCode(key), QStringLiteral("hl.unbind(\"SUPER + SHIFT + C\")"));
    }

    void stringsAreEscaped()
    {
        QCOMPARE(Hotkey::luaString(QStringLiteral("a\"b\\c")), QStringLiteral("\"a\\\"b\\\\c\""));
        QCOMPARE(Hotkey::shellQuote(QStringLiteral("it's here")), QStringLiteral("'it'\\''s here'"));
    }

    void bindConflictIsReported()
    {
        const QByteArray binds = R"([
            {"modmask": 65, "key": "F12", "submap": "", "mouse": false,
             "description": "Screenshot", "dispatcher": "__lua", "arg": "1"},
            {"modmask": 64, "key": "C", "submap": "", "mouse": false,
             "description": "Clicker", "dispatcher": "__lua", "arg": "2"},
            {"modmask": 65, "key": "F12", "submap": "resize", "mouse": false,
             "description": "", "dispatcher": "resizeactive", "arg": ""}
        ])";

        const auto f12 = Hotkey::fromQt(Qt::Key_F12, Qt::MetaModifier | Qt::ShiftModifier);
        QCOMPARE(Hotkey::conflict(binds, f12), QStringLiteral("Screenshot"));

        // Our own binding never counts as a conflict.
        const auto c = Hotkey::fromQt(Qt::Key_C, Qt::MetaModifier);
        QVERIFY(Hotkey::conflict(binds, c).isEmpty());
        QVERIFY(Hotkey::hasBind(binds, c, QStringLiteral("Clicker")));

        // The same key in a submap does not block the default one.
        const auto free = Hotkey::fromQt(Qt::Key_B, Qt::MetaModifier);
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
        settings.fixedPosition = true;
        settings.x = 300;
        settings.y = -20;
        settings.hotkeyMods = Hotkey::Super | Hotkey::Shift;
        settings.hotkeyKey = "C";

        QString error;
        QVERIFY2(settings.save(path, &error), qPrintable(error));

        const Settings loaded = Settings::load(path);
        QCOMPARE(loaded.interval, 42);
        QCOMPARE(loaded.jitter, 5);
        QCOMPARE(loaded.button, QStringLiteral("right"));
        QVERIFY(loaded.doubleClick);
        QCOMPARE(loaded.limit, 12);
        QVERIFY(loaded.fixedPosition);
        QCOMPARE(loaded.x, 300);
        QCOMPARE(loaded.y, -20);
        QCOMPARE(loaded.hotkeyMods, unsigned(Hotkey::Super | Hotkey::Shift));
        QCOMPARE(loaded.hotkeyKey, QStringLiteral("C"));
    }

    void settingsFallBackToDefaults()
    {
        QTemporaryDir dir;
        const Settings loaded = Settings::load(dir.filePath("missing.json"));
        QCOMPARE(loaded.interval, 100);
        QCOMPARE(loaded.button, QStringLiteral("left"));
        QCOMPARE(loaded.hotkeyKey, QStringLiteral("F9"));
        QCOMPARE(loaded.hotkeyMods, unsigned(Hotkey::Super | Hotkey::Shift));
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
};

QTEST_MAIN(ClickerTests)
#include "clicker_tests.moc"
