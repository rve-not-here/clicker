#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <memory>

#include "clickloop.h"
#include "hotkey.h"
#include "settings.h"

// The app's state and work: settings, the click loop, the virtual mouse, and
// the Hyprland binding that turns the hotkey into `clicker --toggle`.
class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(int interval READ interval NOTIFY intervalChanged)
    Q_PROPERTY(int jitter READ jitter NOTIFY jitterChanged)
    Q_PROPERTY(QString button READ button NOTIFY buttonChanged)
    Q_PROPERTY(bool doubleClick READ doubleClick NOTIFY doubleClickChanged)
    Q_PROPERTY(int limit READ limit NOTIFY limitChanged)
    Q_PROPERTY(bool fixedPosition READ fixedPosition NOTIFY positionChanged)
    Q_PROPERTY(int positionX READ positionX NOTIFY positionChanged)
    Q_PROPERTY(int positionY READ positionY NOTIFY positionChanged)

    Q_PROPERTY(bool clicking READ clicking NOTIFY clickingChanged)
    Q_PROPERTY(qint64 clicks READ clicks NOTIFY clicksChanged)

    Q_PROPERTY(QString hotkeyText READ hotkeyText NOTIFY hotkeyChanged)
    Q_PROPERTY(bool hasHotkey READ hasHotkey NOTIFY hotkeyChanged)
    Q_PROPERTY(bool hyprAvailable READ hyprAvailable CONSTANT)

    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    struct Options {
        QString configPath;
        ClickSink *sink = nullptr; // for tests; not owned
        bool globalHotkeys = true;
    };

    Backend();
    explicit Backend(const Options &options, QObject *parent = nullptr);
    ~Backend() override;

    int interval() const { return m_settings.interval; }
    int jitter() const { return m_settings.jitter; }
    QString button() const { return m_settings.button; }
    bool doubleClick() const { return m_settings.doubleClick; }
    int limit() const { return m_settings.limit; }
    bool fixedPosition() const { return m_settings.fixedPosition; }
    int positionX() const { return m_settings.x; }
    int positionY() const { return m_settings.y; }

    bool clicking() const { return m_clicking; }
    qint64 clicks() const { return m_clicks; }

    QString hotkeyText() const { return Hotkey::label(m_hotkey); }
    bool hasHotkey() const { return m_hotkey.valid(); }
    bool hyprAvailable() const { return m_hyprAvailable; }

    QString error() const { return m_error; }

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void quit();

    Q_INVOKABLE void setInterval(int value);
    Q_INVOKABLE void setJitter(int value);
    Q_INVOKABLE void setButton(const QString &value);
    Q_INVOKABLE void setDoubleClick(bool value);
    Q_INVOKABLE void setLimit(int value);
    Q_INVOKABLE void setFixedPosition(bool value);
    Q_INVOKABLE void setPosition(int x, int y);
    Q_INVOKABLE void captureCursor();

    Q_INVOKABLE bool setHotkey(int key, int modifiers);
    Q_INVOKABLE void clearHotkey();
    Q_INVOKABLE void clearError();

signals:
    void intervalChanged();
    void jitterChanged();
    void buttonChanged();
    void doubleClickChanged();
    void limitChanged();
    void positionChanged();
    void clickingChanged();
    void clicksChanged();
    void hotkeyChanged();
    void errorChanged();

private:
    void beginRun(int interval, int jitter, MouseButton button, bool doubleClick, int limit);
    void updateLive();
    void save();

    bool runHypr(const QStringList &arguments, QByteArray *output = nullptr, QString *error = nullptr);
    bool registerHotkey(const Hotkey::Key &key, bool report);
    void unbindHotkey(const Hotkey::Key &key);
    void setError(const QString &text);

    bool moveCursorToPosition();

    Settings m_settings;
    QString m_configPath;
    std::unique_ptr<ClickSink> m_ownedSink;
    ClickSink *m_sink = nullptr;
    std::unique_ptr<ClickLoop> m_loop;

    Hotkey::Key m_hotkey;
    bool m_clicking = false;
    qint64 m_clicks = 0;
    QString m_error;

    bool m_hyprAvailable = false;
    bool m_globalHotkeys = true;
    QTimer m_hotkeyWatch;
    QTimer m_positionWatch;
};
