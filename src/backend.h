#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

#include <atomic>
#include <memory>

#include "autokeyloop.h"
#include "clickloop.h"
#include "globalhotkeys.h"
#include "hotkey.h"
#include "sequenceloop.h"
#include "settings.h"
#include "soberfocus.h"

class QSoundEffect;

// The app's state and work: settings, the click and Auto Key loops, the
// virtual input devices, and the global shortcuts registered through the
// current display server.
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
    Q_PROPERTY(QString clickTarget READ clickTarget NOTIFY clickTargetChanged)
    Q_PROPERTY(QString activeProfile READ activeProfile NOTIFY profilesChanged)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(QString startStopShortcut READ startStopShortcut NOTIFY startStopChanged)
    Q_PROPERTY(bool startStopEnabled READ startStopEnabled NOTIFY startStopChanged)
    Q_PROPERTY(bool startStopSupported READ startStopSupported CONSTANT)
    Q_PROPERTY(QString emergencyStopShortcut READ emergencyStopShortcut NOTIFY emergencyStopChanged)
    Q_PROPERTY(bool emergencyStopEnabled READ emergencyStopEnabled NOTIFY emergencyStopChanged)
    Q_PROPERTY(bool emergencyStopSupported READ emergencyStopSupported CONSTANT)

    Q_PROPERTY(QString mode READ mode NOTIFY modeChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool clicking READ clicking NOTIFY clickingChanged)
    Q_PROPERTY(bool starting READ starting NOTIFY startingChanged)
    Q_PROPERTY(int countdown READ countdown NOTIFY countdownChanged)
    Q_PROPERTY(qint64 clicks READ clicks NOTIFY clicksChanged)

    Q_PROPERTY(QVariantList bindings READ bindings NOTIFY bindingsChanged)
    Q_PROPERTY(bool spaceKeyBound READ spaceKeyBound NOTIFY bindingsChanged)
    Q_PROPERTY(bool quitKeyBound READ quitKeyBound NOTIFY bindingsChanged)
    Q_PROPERTY(bool hotkeysSupported READ hotkeysSupported CONSTANT)
    Q_PROPERTY(QString hotkeyBackend READ hotkeyBackend CONSTANT)

    Q_PROPERTY(QVariantList autoKeys READ autoKeys NOTIFY autoKeysChanged)
    Q_PROPERTY(int keyInterval READ keyInterval NOTIFY keyIntervalChanged)
    Q_PROPERTY(bool keying READ keying NOTIFY keyingChanged)
    Q_PROPERTY(qint64 keyPresses READ keyPresses NOTIFY keyPressesChanged)
    Q_PROPERTY(bool soberFocused READ soberFocused NOTIFY soberFocusedChanged)
    Q_PROPERTY(bool autoKeyAvailable READ autoKeyAvailable CONSTANT)

    Q_PROPERTY(QVariantList sequenceSteps READ sequenceSteps NOTIFY sequenceChanged)
    Q_PROPERTY(int sequenceRepeat READ sequenceRepeat NOTIFY sequenceChanged)
    Q_PROPERTY(bool sequencing READ sequencing NOTIFY sequencingChanged)
    Q_PROPERTY(qint64 sequenceActions READ sequenceActions NOTIFY sequenceActionsChanged)
    Q_PROPERTY(bool feedbackSound READ feedbackSound NOTIFY feedbackSettingsChanged)
    Q_PROPERTY(bool feedbackNotify READ feedbackNotify NOTIFY feedbackSettingsChanged)

    Q_PROPERTY(QString feedback READ feedback NOTIFY feedbackChanged)
    Q_PROPERTY(bool hyprAvailable READ hyprAvailable CONSTANT)

    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    struct Options {
        QString configPath;
        ClickSink *sink = nullptr; // for tests; not owned
        KeySink *keySink = nullptr; // for tests; not owned
        std::atomic<bool> *soberFocus = nullptr; // for tests; replaces the monitor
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
    QString clickTarget() const { return m_settings.clickTarget; }
    QString activeProfile() const { return m_settings.activeProfile; }
    QVariantList profiles() const;
    QString startStopShortcut() const;
    bool startStopEnabled() const { return m_settings.startStopEnabled; }
    bool startStopSupported() const;
    QString emergencyStopShortcut() const;
    bool emergencyStopEnabled() const { return m_settings.emergencyStopEnabled; }
    bool emergencyStopSupported() const;

    QString mode() const;
    bool running() const { return m_clicking || m_starting || m_keying || m_sequencing; }
    bool clicking() const { return m_clicking; }
    bool starting() const { return m_starting; }
    int countdown() const { return m_countdown; }
    qint64 clicks() const { return m_clicks; }

    QVariantList bindings() const;
    bool spaceKeyBound() const;
    bool quitKeyBound() const;
    bool hotkeysSupported() const;
    QString hotkeyBackend() const;

    QVariantList autoKeys() const;
    int keyInterval() const { return m_settings.keyInterval; }
    bool keying() const { return m_keying; }
    qint64 keyPresses() const { return m_keyPresses; }
    bool soberFocused() const;
    bool autoKeyAvailable() const { return m_autoKeyAvailable; }

    QVariantList sequenceSteps() const;
    int sequenceRepeat() const { return m_settings.sequenceRepeat; }
    bool sequencing() const { return m_sequencing; }
    qint64 sequenceActions() const { return m_sequenceActions; }
    bool feedbackSound() const { return m_settings.feedbackSound; }
    bool feedbackNotify() const { return m_settings.feedbackNotify; }

    QString feedback() const { return m_feedback; }
    bool hyprAvailable() const { return m_hyprAvailable; }

    QString error() const { return m_error; }

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void quit();
    Q_INVOKABLE void setMode(const QString &mode);

    Q_INVOKABLE void setInterval(int value);
    Q_INVOKABLE void setJitter(int value);
    Q_INVOKABLE void setButton(const QString &value);
    Q_INVOKABLE void setDoubleClick(bool value);
    Q_INVOKABLE void setLimit(int value);
    Q_INVOKABLE void setDelay(int value);
    Q_INVOKABLE void setFixedPosition(bool value);
    Q_INVOKABLE void setPosition(int x, int y);
    Q_INVOKABLE void setClickTarget(const QString &target);
    Q_INVOKABLE bool createProfile(const QString &name);
    Q_INVOKABLE bool renameProfile(const QString &name);
    Q_INVOKABLE bool duplicateProfile(const QString &name);
    Q_INVOKABLE bool deleteProfile(const QString &name);
    Q_INVOKABLE bool selectProfile(const QString &name);
    Q_INVOKABLE bool setStartStopKey(int key);
    Q_INVOKABLE void setStartStopEnabled(bool enabled);
    Q_INVOKABLE void resetStartStopKey();
    Q_INVOKABLE bool setEmergencyStopKey(int key);
    Q_INVOKABLE void setEmergencyStopEnabled(bool enabled);
    Q_INVOKABLE void resetEmergencyStopKey();
    Q_INVOKABLE void emergencyStop();
    Q_INVOKABLE void captureCursor();
    Q_INVOKABLE void prepareFloatingWindow();
    Q_INVOKABLE void resizeFloatingWindow(int width, int height);

    Q_INVOKABLE void setKeyInterval(int value);
    Q_INVOKABLE int addAutoKey();
    Q_INVOKABLE void removeAutoKey(int index);
    Q_INVOKABLE bool setAutoKey(int index, int key);

    Q_INVOKABLE int addSequenceStep();
    Q_INVOKABLE void removeSequenceStep(int index);
    Q_INVOKABLE void moveSequenceStep(int index, int direction);
    Q_INVOKABLE void setSequenceStepType(int index, const QString &type);
    Q_INVOKABLE void setSequenceStepButton(int index, const QString &button);
    Q_INVOKABLE void setSequenceStepWait(int index, int waitMs);
    Q_INVOKABLE void setSequenceStepPosition(int index, int x, int y, bool hasPosition);
    Q_INVOKABLE bool setSequenceStepKey(int index, int key);
    Q_INVOKABLE void setSequenceRepeat(int value);
    Q_INVOKABLE void setFeedbackSound(bool enabled);
    Q_INVOKABLE void setFeedbackNotify(bool enabled);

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
    void clickTargetChanged();
    void profilesChanged();
    void startStopChanged();
    void emergencyStopChanged();
    void modeChanged();
    void runningChanged();
    void clickingChanged();
    void startingChanged();
    void countdownChanged();
    void clicksChanged();
    void bindingsChanged();
    void autoKeysChanged();
    void keyIntervalChanged();
    void keyingChanged();
    void keyPressesChanged();
    void soberFocusedChanged();
    void sequenceChanged();
    void sequencingChanged();
    void sequenceActionsChanged();
    void feedbackSettingsChanged();
    void feedbackChanged();
    void errorChanged();

private:
    enum class Mode {
        Clicker,
        AutoKey,
        Sequence
    };

    void startClicker();
    void stopClicker();
    void startAutoKey();
    void stopAutoKey();
    void beginAutoKeyLoop();
    void startSequence();
    void stopSequence();
    void beginSequenceLoop();
    void stopAll();
    bool isRunning() const { return m_clicking || m_starting || m_keying || m_sequencing; }

    void beginRun(int interval, int jitter, MouseButton button, bool doubleClick, int limit);
    void beginRunFromSettings();
    void updateLive();
    bool save();

    bool applyHotkeys(const QList<Hotkey::Key> &keys, QString *error);
    void syncGlobalHotkeys();
    bool hasKey(const QString &name) const;
    void setError(const QString &text);
    void setFeedback(const QString &text);
    void announce(bool started);

    bool moveCursorToPosition();

    Settings m_settings;
    QString m_configPath;
    QString m_hyprctl;
    std::unique_ptr<ClickSink> m_ownedSink;
    ClickSink *m_sink = nullptr;
    std::unique_ptr<ClickLoop> m_loop;

    std::unique_ptr<KeySink> m_ownedKeySink;
    KeySink *m_keySink = nullptr;
    std::unique_ptr<AutoKeyLoop> m_keyLoop;
    std::unique_ptr<SequenceLoop> m_sequenceLoop;
    std::unique_ptr<QSoundEffect> m_startSound;
    std::unique_ptr<QSoundEffect> m_stopSound;
    std::unique_ptr<SoberFocusMonitor> m_focusMonitor;
    std::atomic<bool> m_soberFocused{false};
    std::atomic<bool> *m_focusFlag = nullptr;

    std::unique_ptr<GlobalHotkeys> m_hotkeyService;
    std::unique_ptr<GlobalHotkeys> m_startStopHotkeyService;
    std::unique_ptr<GlobalHotkeys> m_emergencyHotkeyService;
    bool m_globalHotkeysEnabled = true;

    Mode m_mode = Mode::Clicker;
    bool m_clicking = false;
    bool m_starting = false;
    int m_countdown = 0;
    qint64 m_clicks = 0;

    bool m_keying = false;
    qint64 m_keyPresses = 0;
    bool m_autoKeyAvailable = false;
    bool m_sequencing = false;
    qint64 m_sequenceActions = 0;

    QString m_error;
    QString m_feedback;

    bool m_hyprAvailable = false;
    bool m_windowRuleAdded = false;
    bool m_captureActive = false;
    bool m_emergencyStopped = false;
    QTimer m_startTimer;
    QTimer m_feedbackTimer;
    QTimer m_positionWatch;
};
