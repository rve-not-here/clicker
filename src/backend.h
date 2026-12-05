#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

#include <memory>

#include "clickloop.h"
#include "globalhotkeys.h"
#include "hotkey.h"
#include "settings.h"

// The app's state and work: settings, the click loop, the virtual mouse, and
// the global shortcuts registered through the current display server.
class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(int interval READ interval NOTIFY intervalChanged)
    Q_PROPERTY(int jitter READ jitter NOTIFY jitterChanged)
    Q_PROPERTY(QString button READ button NOTIFY buttonChanged)
    Q_PROPERTY(bool doubleClick READ doubleClick NOTIFY doubleClickChanged)
    Q_PROPERTY(int limit READ limit NOTIFY limitChanged)
    Q_PROPERTY(int delay READ delay NOTIFY delayChanged)
    Q_PROPERTY(bool fixedPosition READ fixedPosition NOTIFY positionChanged)
    Q_PROPERTY(int positionX READ positionX NOTIFY positionChanged)
    Q_PROPERTY(int positionY READ positionY NOTIFY positionChanged)

    Q_PROPERTY(bool clicking READ clicking NOTIFY clickingChanged)
    Q_PROPERTY(bool starting READ starting NOTIFY startingChanged)
    Q_PROPERTY(int countdown READ countdown NOTIFY countdownChanged)
    Q_PROPERTY(qint64 clicks READ clicks NOTIFY clicksChanged)

    Q_PROPERTY(QVariantList bindings READ bindings NOTIFY bindingsChanged)
    Q_PROPERTY(bool singleKeyBinding READ singleKeyBinding NOTIFY bindingsChanged)
    Q_PROPERTY(bool spaceKeyBound READ spaceKeyBound NOTIFY bindingsChanged)
    Q_PROPERTY(bool quitKeyBound READ quitKeyBound NOTIFY bindingsChanged)
    Q_PROPERTY(bool hotkeysSupported READ hotkeysSupported CONSTANT)
    Q_PROPERTY(QString hotkeyBackend READ hotkeyBackend CONSTANT)
    Q_PROPERTY(QString feedback READ feedback NOTIFY feedbackChanged)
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
    int delay() const { return m_settings.delay; }
    bool fixedPosition() const { return m_settings.fixedPosition; }
    int positionX() const { return m_settings.x; }
    int positionY() const { return m_settings.y; }

    bool clicking() const { return m_clicking; }
    bool starting() const { return m_starting; }
    int countdown() const { return m_countdown; }
    qint64 clicks() const { return m_clicks; }

    QVariantList bindings() const;
    bool singleKeyBinding() const;
    bool spaceKeyBound() const;
    bool quitKeyBound() const;
    bool hotkeysSupported() const;
    QString hotkeyBackend() const;
    QString feedback() const { return m_feedback; }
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
    Q_INVOKABLE void setDelay(int value);
    Q_INVOKABLE void setFixedPosition(bool value);
    Q_INVOKABLE void setPosition(int x, int y);
    Q_INVOKABLE void captureCursor();
    Q_INVOKABLE void prepareFloatingWindow();

    Q_INVOKABLE int addBinding();
    Q_INVOKABLE void removeBinding(int index);
    Q_INVOKABLE bool setBindingKey(int index, int key);
    Q_INVOKABLE void resetBindings();
    Q_INVOKABLE void beginKeyCapture();
    Q_INVOKABLE void endKeyCapture();
    Q_INVOKABLE void clearError();

signals:
    void intervalChanged();
    void jitterChanged();
    void buttonChanged();
    void doubleClickChanged();
    void limitChanged();
    void delayChanged();
    void positionChanged();
    void clickingChanged();
    void startingChanged();
    void countdownChanged();
    void clicksChanged();
    void bindingsChanged();
    void feedbackChanged();
    void errorChanged();

private:
    void beginRun(int interval, int jitter, MouseButton button, bool doubleClick, int limit);
    void beginRunFromSettings();
    void updateLive();
    bool save();

    bool applyHotkeys(const QList<Hotkey::Key> &keys, QString *error);
    bool hasKey(const QString &name) const;
    void setError(const QString &text);
    void setFeedback(const QString &text);

    bool runHypr(const QStringList &arguments, QByteArray *output = nullptr, QString *error = nullptr);
    bool moveCursorToPosition();

    Settings m_settings;
    QString m_configPath;
    std::unique_ptr<ClickSink> m_ownedSink;
    ClickSink *m_sink = nullptr;
    std::unique_ptr<ClickLoop> m_loop;
    std::unique_ptr<GlobalHotkeys> m_hotkeyService;
    bool m_globalHotkeysEnabled = true;

    bool m_clicking = false;
    bool m_starting = false;
    int m_countdown = 0;
    qint64 m_clicks = 0;
    QString m_error;
    QString m_feedback;

    bool m_hyprAvailable = false;
    bool m_windowRuleAdded = false;
    bool m_captureActive = false;
    QTimer m_startTimer;
    QTimer m_feedbackTimer;
    QTimer m_positionWatch;
};
