#include "backend.h"
#include "hyprctl.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QStandardPaths>

#include <algorithm>

Backend::Backend()
    : Backend(Options()) {}

Backend::Backend(const Options &options, QObject *parent)
    : QObject(parent),
      m_configPath(options.configPath.isEmpty() ? Settings::defaultPath() : options.configPath),
      m_globalHotkeysEnabled(options.globalHotkeys) {
    bool migrateLegacyConfig = false;
    QFile existingConfig(m_configPath);
    if (existingConfig.open(QIODevice::ReadOnly)) {
        QJsonParseError parseError;
        const QJsonObject root = QJsonDocument::fromJson(existingConfig.readAll(), &parseError).object();
        migrateLegacyConfig = parseError.error == QJsonParseError::NoError && !root.isEmpty() &&
                              !root.contains(QStringLiteral("profiles"));
    }
    m_settings = Settings::load(m_configPath);

    if (options.sink) {
        m_sink = options.sink;
    } else {
        m_ownedSink = std::make_unique<UinputSink>();
        m_sink = m_ownedSink.get();
        QString openError;
        if (!m_sink->open(&openError))
            m_error = tr("Cannot open /dev/uinput: %1").arg(openError);
    }

    const std::atomic<bool> *focus = options.soberFocus ? options.soberFocus : &m_soberFocused;
    m_loop = std::make_unique<ClickLoop>(m_sink, focus, this);
    connect(m_loop.get(), &ClickLoop::progressed, this, [this](qint64 clicks) {
        m_clicks = clicks;
        emit clicksChanged();
    });
    connect(m_loop.get(), &ClickLoop::stopped, this, [this] {
        m_positionWatch.stop();
        if (m_clicking) {
            m_clicking = false;
            emit clickingChanged();
            emit runningChanged();
        }
    });
    connect(m_loop.get(), &ClickLoop::failed, this, [this] {
        setError(tr("Clicking stopped: the virtual mouse is no longer writable."));
    });

    if (options.keySink) {
        m_keySink = options.keySink;
    } else {
        m_ownedKeySink = std::make_unique<UinputKeyboardSink>();
        m_keySink = m_ownedKeySink.get();
    }

    if (options.soberFocus) {
        m_focusFlag = options.soberFocus;
        m_autoKeyAvailable = true;
    } else {
        m_focusMonitor = std::make_unique<SoberFocusMonitor>(this);
        m_focusFlag = &m_soberFocused;
        m_autoKeyAvailable = m_focusMonitor->available();
        m_soberFocused.store(m_focusMonitor->focused());
        connect(m_focusMonitor.get(), &SoberFocusMonitor::focusedChanged, this, [this] {
            const bool focused = m_focusMonitor->focused();
            m_soberFocused.store(focused);
            emit soberFocusedChanged();

            if (m_mode == Mode::AutoKey && m_keying) {
                if (focused)
                    beginAutoKeyLoop();
                else if (m_keyLoop->isRunning())
                    m_keyLoop->end();
            }
        });
    }

    m_keyLoop = std::make_unique<AutoKeyLoop>(m_keySink, m_focusFlag, this);
    connect(m_keyLoop.get(), &AutoKeyLoop::progressed, this, [this](qint64 presses) {
        m_keyPresses = presses;
        emit keyPressesChanged();
    });
    connect(m_keyLoop.get(), &AutoKeyLoop::failed, this, [this] {
        setError(tr("Auto Key stopped: the virtual keyboard is no longer writable."));
        if (m_keying) {
            m_keying = false;
            emit keyingChanged();
            emit runningChanged();
        }
    });

    m_hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
    m_hyprAvailable = m_globalHotkeysEnabled &&
                      !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") &&
                      !m_hyprctl.isEmpty();

    if (m_globalHotkeysEnabled) {
        m_hotkeyService = std::make_unique<GlobalHotkeys>(this);
        connect(m_hotkeyService.get(), &GlobalHotkeys::triggered, this, &Backend::toggle);

        QString hotkeyError;
        if (!applyHotkeys(m_settings.hotkeys, &hotkeyError))
            setError(hotkeyError);

        m_startStopHotkeyService = std::make_unique<GlobalHotkeys>(
            this, QStringLiteral("Clicker Start/Stop"), QStringList{QStringLiteral("--toggle")});
        connect(m_startStopHotkeyService.get(), &GlobalHotkeys::triggered,
                this, &Backend::toggle);
        if (m_settings.startStopEnabled) {
            QString startStopError;
            const bool conflicts = std::any_of(m_settings.hotkeys.cbegin(), m_settings.hotkeys.cend(), [this](const Hotkey::Key &key) {
                return key.valid() && key.key.compare(m_settings.startStop.key, Qt::CaseInsensitive) == 0;
            }) || std::any_of(m_settings.autoKeys.cbegin(), m_settings.autoKeys.cend(), [this](const Hotkey::Key &key) {
                return key.valid() && key.key.compare(m_settings.startStop.key, Qt::CaseInsensitive) == 0;
            }) || m_settings.startStop.key.compare(m_settings.emergencyStop.key, Qt::CaseInsensitive) == 0;
            if (conflicts)
                setError(tr("Start/Stop shortcut conflicts with another key binding."));
            else if (!m_startStopHotkeyService->apply({m_settings.startStop}, &startStopError))
                setError(tr("Start/Stop shortcut registration failed: %1").arg(startStopError));
        }

        m_emergencyHotkeyService = std::make_unique<GlobalHotkeys>(
            this, QStringLiteral("Clicker Emergency Stop"),
            QStringList{QStringLiteral("--emergency-stop")});
        connect(m_emergencyHotkeyService.get(), &GlobalHotkeys::triggered,
                this, &Backend::emergencyStop);
        if (m_settings.emergencyStopEnabled) {
            QString emergencyError;
            const bool conflicts = std::any_of(m_settings.hotkeys.cbegin(), m_settings.hotkeys.cend(), [this](const Hotkey::Key &key) {
                return key.valid() && key.key.compare(m_settings.emergencyStop.key, Qt::CaseInsensitive) == 0;
            }) || std::any_of(m_settings.autoKeys.cbegin(), m_settings.autoKeys.cend(), [this](const Hotkey::Key &key) {
                return key.valid() && key.key.compare(m_settings.emergencyStop.key, Qt::CaseInsensitive) == 0;
            }) || (m_settings.startStopEnabled &&
                   m_settings.startStop.key.compare(m_settings.emergencyStop.key, Qt::CaseInsensitive) == 0);
            if (conflicts)
                setError(tr("Emergency Stop shortcut conflicts with a custom key binding."));
            else if (!m_emergencyHotkeyService->apply({m_settings.emergencyStop}, &emergencyError))
                setError(tr("Emergency Stop shortcut registration failed: %1").arg(emergencyError));
        }
    }

    m_startTimer.setSingleShot(false);
    m_startTimer.setInterval(1000);
    connect(&m_startTimer, &QTimer::timeout, this, [this] {
        if (!m_starting) {
            m_startTimer.stop();
            return;
        }
        if (m_countdown > 1) {
            --m_countdown;
            emit countdownChanged();
            return;
        }
        m_startTimer.stop();
        m_starting = false;
        m_countdown = 0;
        emit startingChanged();
        emit countdownChanged();
        emit runningChanged();
        if (m_mode == Mode::Clicker)
            beginRunFromSettings();
    });

    m_positionWatch.setInterval(750);
    connect(&m_positionWatch, &QTimer::timeout, this, [this] {
        if (m_clicking && m_settings.fixedPosition)
            moveCursorToPosition();
    });

    m_feedbackTimer.setSingleShot(true);
    m_feedbackTimer.setInterval(2500);
    connect(&m_feedbackTimer, &QTimer::timeout, this, [this] { setFeedback({}); });
    if (migrateLegacyConfig)
        save();
}

Backend::~Backend() {
    m_startTimer.stop();
    m_feedbackTimer.stop();
    m_positionWatch.stop();
    stopAll();
    if (m_keyLoop)
        m_keyLoop->end();
    m_hotkeyService.reset();
    m_startStopHotkeyService.reset();
    m_emergencyHotkeyService.reset();

    if (m_windowRuleAdded && m_hyprAvailable) {
        const QString disable = QStringLiteral(
            "hl.window_rule({ name = \"clicker-window\", enabled = false })");
        Hyprctl::run(m_hyprctl, {QStringLiteral("eval"), disable});
    }
}

void Backend::prepareFloatingWindow() {
    if (!m_hyprAvailable)
        return;

    // Small floating utility windows are not a Wayland toplevel feature, so
    // ask Hyprland for a named runtime rule before the window is created.
    // The window keeps the size requested by QML and is centered on screen.
    const QString code = QStringLiteral(
        "hl.window_rule({ name = \"clicker-window\", enabled = true, "
        "match = { class = \"^clicker$\" }, float = true, center = true })");
    m_windowRuleAdded = Hyprctl::run(m_hyprctl, {QStringLiteral("eval"), code});
}

void Backend::resizeFloatingWindow(int width, int height) {
    if (!m_hyprAvailable || width <= 0 || height <= 0)
        return;

    const QString code = QStringLiteral(
        "hl.dispatch(hl.dsp.window.resize({ x = %1, y = %2, relative = false, "
        "window = \"class:clicker\" }))").arg(width).arg(height);
    Hyprctl::run(m_hyprctl, {QStringLiteral("eval"), code});
}

bool Backend::save() {
    m_settings.profiles.insert(m_settings.activeProfile, m_settings.toJson());
    QString error;
    if (!m_settings.save(m_configPath, &error)) {
        setError(tr("Could not save settings: %1").arg(error));
        return false;
    }
    return true;
}

void Backend::setError(const QString &text) {
    if (m_error == text)
        return;
    m_error = text;
    emit errorChanged();
}

void Backend::clearError() {
    setError({});
}

void Backend::setFeedback(const QString &text) {
    if (m_feedback == text)
        return;
    m_feedback = text;
    emit feedbackChanged();
    if (text.isEmpty())
        m_feedbackTimer.stop();
    else
        m_feedbackTimer.start();
}

QVariantList Backend::bindings() const {
    QVariantList list;
    for (const Hotkey::Key &key : m_settings.hotkeys) {
        QVariantMap item;
        item.insert(QStringLiteral("label"), key.valid() ? key.key : QString());
        item.insert(QStringLiteral("set"), key.valid());
        list.append(item);
    }
    return list;
}

bool Backend::hasKey(const QString &name) const {
    for (const Hotkey::Key &key : m_settings.hotkeys) {
        if (key.valid() && key.key.compare(name, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

bool Backend::spaceKeyBound() const {
    return hasKey(QStringLiteral("space"));
}

bool Backend::quitKeyBound() const {
    return hasKey(QStringLiteral("Q"));
}

bool Backend::hotkeysSupported() const {
    return m_hotkeyService && m_hotkeyService->available();
}

QString Backend::hotkeyBackend() const {
    return m_hotkeyService ? m_hotkeyService->description() : QString();
}

QVariantList Backend::profiles() const {
    QVariantList result;
    for (auto it = m_settings.profiles.cbegin(); it != m_settings.profiles.cend(); ++it)
        result.append(it.key());
    return result;
}

QString Backend::emergencyStopShortcut() const {
    return m_settings.emergencyStop.valid() ? m_settings.emergencyStop.key
                                             : tr("Not set");
}

QString Backend::startStopShortcut() const {
    return m_settings.startStop.valid() ? m_settings.startStop.key : tr("Not set");
}

bool Backend::startStopSupported() const {
    return m_startStopHotkeyService && m_startStopHotkeyService->available();
}

bool Backend::emergencyStopSupported() const {
    return m_emergencyHotkeyService && m_emergencyHotkeyService->available();
}

bool Backend::createProfile(const QString &name) {
    const QString normalized = name.trimmed();
    if (normalized.isEmpty() || normalized.size() > 40) {
        setError(tr("Enter a profile name of 1 to 40 characters."));
        return false;
    }
    for (const QString &existing : m_settings.profiles.keys()) {
        if (existing.compare(normalized, Qt::CaseInsensitive) == 0) {
            setError(tr("A profile with that name already exists."));
            return false;
        }
    }
    m_settings.profiles.insert(normalized, m_settings.toJson());
    if (!save())
        return false;
    emit profilesChanged();
    setFeedback(tr("Profile created."));
    return true;
}

bool Backend::renameProfile(const QString &name) {
    const QString normalized = name.trimmed();
    if (normalized.isEmpty() || normalized.size() > 40) {
        setError(tr("Enter a profile name of 1 to 40 characters."));
        return false;
    }
    for (const QString &existing : m_settings.profiles.keys()) {
        if (existing != m_settings.activeProfile && existing.compare(normalized, Qt::CaseInsensitive) == 0) {
            setError(tr("A profile with that name already exists."));
            return false;
        }
    }
    if (normalized == m_settings.activeProfile)
        return true;
    m_settings.profiles.insert(m_settings.activeProfile, m_settings.toJson());
    m_settings.profiles.remove(m_settings.activeProfile);
    m_settings.activeProfile = normalized;
    if (!save())
        return false;
    emit profilesChanged();
    setFeedback(tr("Profile renamed."));
    return true;
}

bool Backend::duplicateProfile(const QString &name) {
    const QString normalized = name.trimmed();
    if (normalized.isEmpty() || normalized.size() > 40) {
        setError(tr("Enter a profile name of 1 to 40 characters."));
        return false;
    }
    for (const QString &existing : m_settings.profiles.keys()) {
        if (existing.compare(normalized, Qt::CaseInsensitive) == 0) {
            setError(tr("A profile with that name already exists."));
            return false;
        }
    }
    m_settings.profiles.insert(m_settings.activeProfile, m_settings.toJson());
    m_settings.profiles.insert(normalized, m_settings.toJson());
    if (!save())
        return false;
    emit profilesChanged();
    setFeedback(tr("Profile duplicated."));
    return true;
}

bool Backend::deleteProfile(const QString &name) {
    if (!m_settings.profiles.contains(name) || m_settings.profiles.size() <= 1) {
        setError(tr("Keep at least one profile."));
        return false;
    }
    if (name == m_settings.activeProfile) {
        QString next;
        for (const QString &candidate : m_settings.profiles.keys())
            if (candidate != name) { next = candidate; break; }
        m_settings.profiles.remove(name);
        const QMap<QString, QJsonObject> profiles = m_settings.profiles;
        const Hotkey::Key startStop = m_settings.startStop;
        const bool startStopEnabled = m_settings.startStopEnabled;
        const Hotkey::Key emergency = m_settings.emergencyStop;
        const bool emergencyEnabled = m_settings.emergencyStopEnabled;
        stopAll();
        m_settings = Settings::fromJson(profiles.value(next));
        m_settings.profiles = profiles;
        m_settings.activeProfile = next;
        m_settings.startStop = startStop;
        m_settings.startStopEnabled = startStopEnabled;
        m_settings.emergencyStop = emergency;
        m_settings.emergencyStopEnabled = emergencyEnabled;
        save();
        syncGlobalHotkeys();
        emit intervalChanged(); emit jitterChanged(); emit buttonChanged(); emit doubleClickChanged();
        emit limitChanged(); emit delayChanged(); emit positionChanged(); emit clickTargetChanged();
        emit keyIntervalChanged(); emit autoKeysChanged(); emit bindingsChanged(); emit profilesChanged();
        setFeedback(tr("Profile deleted."));
        return true;
    }
    m_settings.profiles.remove(name);
    if (!save())
        return false;
    emit profilesChanged();
    setFeedback(tr("Profile deleted."));
    return true;
}

bool Backend::selectProfile(const QString &name) {
    if (name == m_settings.activeProfile)
        return true;
    if (!m_settings.profiles.contains(name))
        return false;
    stopAll();
    m_settings.profiles.insert(m_settings.activeProfile, m_settings.toJson());
    const QMap<QString, QJsonObject> profiles = m_settings.profiles;
    const Hotkey::Key startStop = m_settings.startStop;
    const bool startStopEnabled = m_settings.startStopEnabled;
    const Hotkey::Key emergency = m_settings.emergencyStop;
    const bool emergencyEnabled = m_settings.emergencyStopEnabled;
    m_settings = Settings::fromJson(profiles.value(name));
    m_settings.profiles = profiles;
    m_settings.activeProfile = name;
    m_settings.startStop = startStop;
    m_settings.startStopEnabled = startStopEnabled;
    m_settings.emergencyStop = emergency;
    m_settings.emergencyStopEnabled = emergencyEnabled;
    save();
    syncGlobalHotkeys();
    emit intervalChanged(); emit jitterChanged(); emit buttonChanged(); emit doubleClickChanged();
    emit limitChanged(); emit delayChanged(); emit positionChanged(); emit clickTargetChanged();
    emit keyIntervalChanged(); emit autoKeysChanged(); emit bindingsChanged(); emit profilesChanged();
    setFeedback(tr("Profile switched. Automation remains stopped."));
    return true;
}

bool Backend::setStartStopKey(int key) {
    const Hotkey::Key candidate = Hotkey::fromQt(key);
    if (!candidate.valid()) {
        setError(tr("That key cannot be used as a Start/Stop shortcut."));
        return false;
    }
    const auto matches = [&candidate](const Hotkey::Key &other) {
        return other.valid() && other.key.compare(candidate.key, Qt::CaseInsensitive) == 0;
    };
    if (std::any_of(m_settings.hotkeys.cbegin(), m_settings.hotkeys.cend(), matches) ||
        std::any_of(m_settings.autoKeys.cbegin(), m_settings.autoKeys.cend(), matches) ||
        matches(m_settings.emergencyStop)) {
        setError(tr("Start/Stop shortcut conflicts with another key binding."));
        return false;
    }
    if (m_settings.startStop == candidate)
        return true;
    if (m_startStopHotkeyService && m_settings.startStopEnabled && !m_captureActive) {
        QString error;
        if (!m_startStopHotkeyService->apply({candidate}, &error)) {
            setError(tr("Start/Stop shortcut registration failed: %1").arg(error));
            return false;
        }
    }
    m_settings.startStop = candidate;
    save();
    clearError();
    emit startStopChanged();
    setFeedback(tr("Start/Stop shortcut saved."));
    return true;
}

void Backend::setStartStopEnabled(bool enabled) {
    if (enabled == m_settings.startStopEnabled)
        return;
    if (enabled) {
        const auto matches = [this](const Hotkey::Key &key) {
            return key.valid() && key.key.compare(m_settings.startStop.key, Qt::CaseInsensitive) == 0;
        };
        if (std::any_of(m_settings.hotkeys.cbegin(), m_settings.hotkeys.cend(), matches) ||
            std::any_of(m_settings.autoKeys.cbegin(), m_settings.autoKeys.cend(), matches) ||
            matches(m_settings.emergencyStop)) {
            setError(tr("Start/Stop shortcut conflicts with another key binding."));
            return;
        }
    }
    if (m_startStopHotkeyService && !m_captureActive) {
        QString error;
        if (enabled && !m_startStopHotkeyService->apply({m_settings.startStop}, &error)) {
            setError(tr("Start/Stop shortcut registration failed: %1").arg(error));
            return;
        }
        if (!enabled)
            m_startStopHotkeyService->clear();
    }
    m_settings.startStopEnabled = enabled;
    save();
    emit startStopChanged();
}

void Backend::resetStartStopKey() {
    setStartStopKey(Qt::Key_F11);
}

bool Backend::setEmergencyStopKey(int key) {
    const Hotkey::Key candidate = Hotkey::fromQt(key);
    if (!candidate.valid()) {
        setError(tr("That key cannot be used as an emergency shortcut."));
        return false;
    }
    for (const Hotkey::Key &binding : m_settings.hotkeys)
        if (binding.valid() && binding.key.compare(candidate.key, Qt::CaseInsensitive) == 0) {
            setError(tr("The emergency key conflicts with a custom shortcut."));
            return false;
        }
    for (const Hotkey::Key &binding : m_settings.autoKeys)
        if (binding.valid() && binding.key.compare(candidate.key, Qt::CaseInsensitive) == 0) {
            setError(tr("The emergency key conflicts with an Auto Key."));
            return false;
        }
    if (m_settings.startStop.key.compare(candidate.key, Qt::CaseInsensitive) == 0) {
        setError(tr("The Emergency Stop key conflicts with the Start/Stop shortcut."));
        return false;
    }
    if (m_settings.emergencyStop == candidate)
        return true;
    if (m_emergencyHotkeyService && m_settings.emergencyStopEnabled && !m_captureActive) {
        QString error;
        if (!m_emergencyHotkeyService->apply({candidate}, &error)) {
            setError(tr("Emergency Stop shortcut registration failed: %1").arg(error));
            return false;
        }
    }
    m_settings.emergencyStop = candidate;
    save();
    clearError();
    emit emergencyStopChanged();
    setFeedback(tr("Emergency Stop shortcut saved."));
    return true;
}

void Backend::setEmergencyStopEnabled(bool enabled) {
    if (enabled == m_settings.emergencyStopEnabled)
        return;
    if (m_emergencyHotkeyService && !m_captureActive) {
        QString error;
        if (enabled && !m_emergencyHotkeyService->apply({m_settings.emergencyStop}, &error)) {
            setError(tr("Emergency Stop shortcut registration failed: %1").arg(error));
            return;
        }
        if (!enabled)
            m_emergencyHotkeyService->clear();
    }
    m_settings.emergencyStopEnabled = enabled;
    save();
    emit emergencyStopChanged();
}

void Backend::resetEmergencyStopKey() {
    setEmergencyStopKey(Qt::Key_F12);
}

void Backend::emergencyStop() {
    m_emergencyStopped = true;
    stopAll();
    m_startTimer.stop();
    m_positionWatch.stop();
    setFeedback(tr("Automation stopped"));
}

bool Backend::applyHotkeys(const QList<Hotkey::Key> &keys, QString *error) {
    QList<Hotkey::Key> usable;
    for (const Hotkey::Key &key : keys)
        if (key.valid())
            usable.append(key);
    if (!m_hotkeyService)
        return true;
    return m_hotkeyService->apply(usable, error);
}

void Backend::syncGlobalHotkeys() {
    if (m_hotkeyService) {
        QString error;
        if (m_mode == Mode::Clicker && !m_captureActive)
            applyHotkeys(m_settings.hotkeys, &error);
        else
            applyHotkeys({}, &error);
        if (!error.isEmpty())
            setError(error);
    }
    if (m_startStopHotkeyService) {
        QString error;
        const QList<Hotkey::Key> keys = m_settings.startStopEnabled && !m_captureActive
                                            ? QList<Hotkey::Key>{m_settings.startStop}
                                            : QList<Hotkey::Key>{};
        if (!m_startStopHotkeyService->apply(keys, &error))
            setError(tr("Start/Stop shortcut registration failed: %1").arg(error));
    }
    if (m_emergencyHotkeyService) {
        QString error;
        const QList<Hotkey::Key> keys = m_settings.emergencyStopEnabled && !m_captureActive
                                            ? QList<Hotkey::Key>{m_settings.emergencyStop}
                                            : QList<Hotkey::Key>{};
        if (!m_emergencyHotkeyService->apply(keys, &error))
            setError(tr("Emergency Stop shortcut registration failed: %1").arg(error));
    }
}

void Backend::beginRun(int interval, int jitter, MouseButton button, bool doubleClick, int limit) {
    if (m_emergencyStopped)
        return;
    if (!m_sink->isOpen()) {
        QString openError;
        if (!m_sink->open(&openError)) {
            setError(tr("Cannot open /dev/uinput: %1").arg(openError));
            return;
        }
    }

    m_clicks = 0;
    emit clicksChanged();
    m_clicking = true;
    emit clickingChanged();
    emit runningChanged();

    if (m_settings.fixedPosition) {
        moveCursorToPosition();
        m_positionWatch.start();
    }

    m_loop->setFocusRequired(m_settings.clickTarget == QStringLiteral("sober"));
    m_loop->begin(interval, jitter, button, doubleClick, limit);
}

void Backend::updateLive() {
    if (m_loop && m_loop->clicking())
        m_loop->begin(m_settings.interval, m_settings.jitter, buttonFromName(m_settings.button),
                      m_settings.doubleClick, m_settings.limit);
}

void Backend::beginRunFromSettings() {
    beginRun(m_settings.interval, m_settings.jitter, buttonFromName(m_settings.button),
             m_settings.doubleClick, m_settings.limit);
}

QString Backend::mode() const {
    return m_mode == Mode::Clicker ? QStringLiteral("clicker") : QStringLiteral("key");
}

bool Backend::soberFocused() const {
    return m_focusFlag && m_focusFlag->load(std::memory_order_relaxed);
}

void Backend::setMode(const QString &mode) {
    const Mode next = mode == QStringLiteral("key") ? Mode::AutoKey : Mode::Clicker;
    if (next == m_mode)
        return;

    stopAll();
    m_mode = next;
    syncGlobalHotkeys();
    emit modeChanged();
}

void Backend::start() {
    m_emergencyStopped = false;
    if (m_mode == Mode::Clicker) {
        stopAutoKey();
        startClicker();
    } else {
        stopClicker();
        startAutoKey();
    }
}

void Backend::stop() {
    if (m_mode == Mode::Clicker)
        stopClicker();
    else
        stopAutoKey();
}

void Backend::toggle() {
    if (isRunning())
        stop();
    else
        start();
}

void Backend::quit() {
    stopAll();
    QCoreApplication::quit();
}

void Backend::startClicker() {
    if (m_mode != Mode::Clicker || m_clicking || m_starting || m_keying)
        return;

    // Give the user time to move to the target window or position. The
    // countdown is cancellable, and the click limit starts only once clicking
    // really begins.
    if (m_settings.delay > 0) {
        m_starting = true;
        m_countdown = m_settings.delay;
        emit startingChanged();
        emit countdownChanged();
        emit runningChanged();
        m_startTimer.start();
        return;
    }

    beginRunFromSettings();
}

void Backend::stopClicker() {
    if (m_starting) {
        m_startTimer.stop();
        m_starting = false;
        m_countdown = 0;
        emit startingChanged();
        emit countdownChanged();
        emit runningChanged();
        return;
    }

    if (!m_clicking)
        return;
    m_positionWatch.stop();
    m_loop->end();
    m_clicking = false;
    emit clickingChanged();
    emit runningChanged();
}

void Backend::startAutoKey() {
    if (m_mode != Mode::AutoKey || m_keying || m_clicking || m_starting)
        return;

    if (!m_autoKeyAvailable) {
        setError(tr("Auto Key needs Hyprland or X11 focus detection."));
        return;
    }

    QList<int> codes;
    for (const Hotkey::Key &key : m_settings.autoKeys) {
        if (!key.valid())
            continue;
        const int code = Hotkey::linuxKeyCode(key.key);
        if (code == 0) {
            setError(tr("%1 cannot be pressed by Auto Key.").arg(key.key));
            return;
        }
        codes.append(code);
    }
    if (codes.isEmpty()) {
        setError(tr("Add at least one Auto Key."));
        return;
    }

    if (!m_keySink->isOpen()) {
        QString openError;
        if (!m_keySink->open(&openError)) {
            setError(tr("Cannot open /dev/uinput: %1").arg(openError));
            return;
        }
    }

    clearError();
    m_keyPresses = 0;
    emit keyPressesChanged();
    m_keying = true;
    emit keyingChanged();
    emit runningChanged();

    // The focus monitor can establish its initial state before Auto Key is
    // started, before any active-window event arrives. The worker still reads
    // the live focus flag on every iteration, so it cannot type out of focus.
    if (soberFocused())
        beginAutoKeyLoop();
}

void Backend::beginAutoKeyLoop() {
    if (m_emergencyStopped || m_mode != Mode::AutoKey || !m_keying || m_keyLoop->isRunning())
        return;

    QList<int> codes;
    for (const Hotkey::Key &key : m_settings.autoKeys) {
        if (!key.valid())
            continue;
        const int code = Hotkey::linuxKeyCode(key.key);
        if (code != 0)
            codes.append(code);
    }
    if (codes.isEmpty())
        return;

    m_keyLoop->begin(codes, m_settings.keyInterval, m_keyPresses);
}

void Backend::stopAutoKey() {
    if (!m_keying)
        return;
    m_keyLoop->end();
    m_keying = false;
    emit keyingChanged();
    emit runningChanged();
}

void Backend::stopAll() {
    stopClicker();
    stopAutoKey();
}

void Backend::setInterval(int value) {
    value = qBound(1, value, 60000);
    if (value == m_settings.interval)
        return;
    m_settings.interval = value;
    save();
    emit intervalChanged();
    updateLive();
}

void Backend::setJitter(int value) {
    value = qBound(0, value, 60000);
    if (value == m_settings.jitter)
        return;
    m_settings.jitter = value;
    save();
    emit jitterChanged();
    updateLive();
}

void Backend::setButton(const QString &value) {
    if (value != "left" && value != "right" && value != "middle")
        return;
    if (value == m_settings.button)
        return;
    m_settings.button = value;
    save();
    emit buttonChanged();
    updateLive();
}

void Backend::setDoubleClick(bool value) {
    if (value == m_settings.doubleClick)
        return;
    m_settings.doubleClick = value;
    save();
    emit doubleClickChanged();
    updateLive();
}

void Backend::setLimit(int value) {
    value = qBound(0, value, 1000000000);
    if (value == m_settings.limit)
        return;
    m_settings.limit = value;
    save();
    emit limitChanged();
    updateLive();
}

void Backend::setDelay(int value) {
    value = qBound(0, value, 60);
    if (value == m_settings.delay)
        return;
    m_settings.delay = value;
    save();
    emit delayChanged();
}

void Backend::setFixedPosition(bool value) {
    if (value == m_settings.fixedPosition)
        return;
    m_settings.fixedPosition = value;
    if (m_clicking) {
        if (value) {
            moveCursorToPosition();
            m_positionWatch.start();
        } else {
            m_positionWatch.stop();
        }
    }
    save();
    emit positionChanged();
}

void Backend::setPosition(int x, int y) {
    x = qBound(-100000, x, 100000);
    y = qBound(-100000, y, 100000);
    if (x == m_settings.x && y == m_settings.y)
        return;
    m_settings.x = x;
    m_settings.y = y;
    save();
    emit positionChanged();
}

void Backend::setClickTarget(const QString &target) {
    const QString normalized = target == QStringLiteral("sober") ? QStringLiteral("sober")
                                                                  : QStringLiteral("any");
    if (normalized == QStringLiteral("sober") && !m_autoKeyAvailable) {
        setError(tr("Sober-only clicking needs Hyprland or X11 focus detection."));
        return;
    }
    if (normalized == m_settings.clickTarget)
        return;
    m_settings.clickTarget = normalized;
    save();
    emit clickTargetChanged();
    if (m_loop)
        m_loop->setFocusRequired(normalized == QStringLiteral("sober"));
}

bool Backend::moveCursorToPosition() {
    if (!m_hyprAvailable) {
        setError(tr("Fixed positions need Hyprland."));
        return false;
    }
    const QString code = QStringLiteral("hl.dsp.cursor.move({ x = %1, y = %2 })")
                             .arg(m_settings.x)
                             .arg(m_settings.y);
    QString error;
    if (!Hyprctl::run(m_hyprctl, {QStringLiteral("dispatch"), code}, nullptr, &error)) {
        setError(tr("Could not move the cursor: %1").arg(error));
        return false;
    }
    clearError();
    return true;
}

void Backend::captureCursor() {
    if (!m_hyprAvailable) {
        setError(tr("Fixed positions need Hyprland."));
        return;
    }

    QByteArray output;
    QString error;
    if (!Hyprctl::run(m_hyprctl, {QStringLiteral("cursorpos")}, &output, &error)) {
        setError(tr("Could not read the cursor position: %1").arg(error));
        return;
    }

    const QStringList parts = QString::fromUtf8(output).trimmed().split(',');
    bool okX = false, okY = false;
    const int x = parts.value(0).trimmed().toInt(&okX);
    const int y = parts.value(1).trimmed().toInt(&okY);
    if (parts.size() != 2 || !okX || !okY) {
        setError(tr("Could not read the cursor position."));
        return;
    }

    m_settings.x = x;
    m_settings.y = y;
    save();
    emit positionChanged();
    clearError();
}

int Backend::addBinding() {
    if (m_settings.hotkeys.size() >= 3) {
        setError(tr("You can add up to 3 shortcuts."));
        return -1;
    }
    m_settings.hotkeys.append(Hotkey::Key{});
    if (save())
        clearError();
    emit bindingsChanged();
    return m_settings.hotkeys.size() - 1;
}

void Backend::removeBinding(int index) {
    if (index < 0 || index >= m_settings.hotkeys.size())
        return;

    QList<Hotkey::Key> next = m_settings.hotkeys;
    next.removeAt(index);
    QString error;
    if (m_mode == Mode::Clicker && !applyHotkeys(next, &error)) {
        setError(error);
        return;
    }

    m_settings.hotkeys = next;
    if (save()) {
        clearError();
        setFeedback(tr("Binding removed."));
    }
    emit bindingsChanged();
}

bool Backend::setBindingKey(int index, int key) {
    if (index < 0 || index >= m_settings.hotkeys.size())
        return false;

    const Hotkey::Key candidate = Hotkey::fromQt(key);
    if (!candidate.valid()) {
        setError(tr("That key cannot be used as a shortcut."));
        return false;
    }
    if (candidate.key.compare(m_settings.emergencyStop.key, Qt::CaseInsensitive) == 0) {
        setError(tr("That key is reserved for Emergency Stop."));
        return false;
    }
    if (candidate.key.compare(m_settings.startStop.key, Qt::CaseInsensitive) == 0) {
        setError(tr("That key is reserved for the Start/Stop shortcut."));
        return false;
    }
    for (int i = 0; i < m_settings.hotkeys.size(); ++i) {
        if (i == index)
            continue;
        const Hotkey::Key &other = m_settings.hotkeys[i];
        if (other.valid() && other.key.compare(candidate.key, Qt::CaseInsensitive) == 0) {
        setError(tr("%1 is already used by another binding.").arg(candidate.key));
            return false;
        }
    }

    QList<Hotkey::Key> next = m_settings.hotkeys;
    next[index] = candidate;
    QString error;
    if (m_mode == Mode::Clicker && !applyHotkeys(next, &error)) {
        setError(error);
        return false;
    }

    m_settings.hotkeys = next;
    if (save()) {
        clearError();
        setFeedback(tr("Shortcut saved."));
    }
    emit bindingsChanged();
    return true;
}

QVariantList Backend::autoKeys() const {
    QVariantList list;
    for (const Hotkey::Key &key : m_settings.autoKeys) {
        QVariantMap item;
        item.insert(QStringLiteral("label"), key.valid() ? key.key : QString());
        item.insert(QStringLiteral("set"), key.valid());
        list.append(item);
    }
    return list;
}

void Backend::setKeyInterval(int value) {
    value = qBound(1, value, 60000);
    if (value == m_settings.keyInterval)
        return;
    m_settings.keyInterval = value;
    if (m_keying && m_keyLoop)
        m_keyLoop->setInterval(value);
    save();
    emit keyIntervalChanged();
}

int Backend::addAutoKey() {
    if (m_settings.autoKeys.size() >= 3) {
        setError(tr("You can add up to 3 Auto Keys."));
        return -1;
    }
    m_settings.autoKeys.append(Hotkey::Key{});
    if (save())
        clearError();
    emit autoKeysChanged();
    return m_settings.autoKeys.size() - 1;
}

void Backend::removeAutoKey(int index) {
    if (index < 0 || index >= m_settings.autoKeys.size())
        return;

    if (m_keying)
        stopAutoKey();
    m_settings.autoKeys.removeAt(index);
    if (save())
        setFeedback(tr("Auto Key removed."));
    emit autoKeysChanged();
}

bool Backend::setAutoKey(int index, int key) {
    if (index < 0 || index >= m_settings.autoKeys.size())
        return false;

    const Hotkey::Key candidate = Hotkey::fromQt(key);
    if (!candidate.valid()) {
        setError(tr("That key cannot be used by Auto Key."));
        return false;
    }
    if (Hotkey::linuxKeyCode(candidate.key) == 0) {
        setError(tr("%1 cannot be pressed by Auto Key.").arg(candidate.key));
        return false;
    }
    if (candidate.key.compare(m_settings.emergencyStop.key, Qt::CaseInsensitive) == 0) {
        setError(tr("That key is reserved for Emergency Stop."));
        return false;
    }
    if (candidate.key.compare(m_settings.startStop.key, Qt::CaseInsensitive) == 0) {
        setError(tr("That key is reserved for the Start/Stop shortcut."));
        return false;
    }
    for (int i = 0; i < m_settings.autoKeys.size(); ++i) {
        if (i == index)
            continue;
        const Hotkey::Key &other = m_settings.autoKeys[i];
        if (other.valid() && other.key.compare(candidate.key, Qt::CaseInsensitive) == 0) {
            setError(tr("%1 is already used by another Auto Key.").arg(candidate.key));
            return false;
        }
    }

    if (m_keying)
        stopAutoKey();
    m_settings.autoKeys[index] = candidate;
    if (save()) {
        clearError();
        setFeedback(tr("Auto Key saved."));
    }
    emit autoKeysChanged();
    return true;
}

void Backend::beginKeyCapture() {
    if (m_captureActive)
        return;
    m_captureActive = true;

    // A registered global key is consumed before the window sees it, so
    // suspend the shortcuts while the user presses the next key.
    QString error;
    if (!applyHotkeys({}, &error))
        setError(error);
    if (m_startStopHotkeyService)
        m_startStopHotkeyService->clear();
    if (m_emergencyHotkeyService)
        m_emergencyHotkeyService->clear();
}

void Backend::endKeyCapture() {
    if (!m_captureActive)
        return;
    m_captureActive = false;
    syncGlobalHotkeys();
}

void Backend::resetBindings() {
    const QList<Hotkey::Key> defaults = Settings().hotkeys;
    QString error;
    if (m_mode == Mode::Clicker && !applyHotkeys(defaults, &error)) {
        setError(error);
        return;
    }

    m_settings.hotkeys = defaults;
    if (save()) {
        clearError();
        setFeedback(tr("Shortcuts reset to default."));
    }
    emit bindingsChanged();
}
