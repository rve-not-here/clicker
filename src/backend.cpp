#include "backend.h"

#include <QCoreApplication>
#include <QProcess>
#include <QStandardPaths>

Backend::Backend()
    : Backend(Options()) {}

Backend::Backend(const Options &options, QObject *parent)
    : QObject(parent),
      m_configPath(options.configPath.isEmpty() ? Settings::defaultPath() : options.configPath),
      m_globalHotkeysEnabled(options.globalHotkeys) {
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

    m_loop = std::make_unique<ClickLoop>(m_sink, this);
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
        m_autoKeyOverride = true;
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

    m_hyprAvailable = m_globalHotkeysEnabled &&
                      !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") &&
                      !QStandardPaths::findExecutable("hyprctl").isEmpty();

    if (m_globalHotkeysEnabled) {
        m_hotkeyService = std::make_unique<GlobalHotkeys>(this);
        connect(m_hotkeyService.get(), &GlobalHotkeys::triggered, this, &Backend::toggle);

        QString hotkeyError;
        if (!applyHotkeys(m_settings.hotkeys, &hotkeyError))
            setError(hotkeyError);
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
}

Backend::~Backend() {
    m_startTimer.stop();
    m_feedbackTimer.stop();
    m_positionWatch.stop();
    stopAll();
    if (m_keyLoop)
        m_keyLoop->end();
    m_hotkeyService.reset();

    if (m_windowRuleAdded && m_hyprAvailable) {
        const QString disable = QStringLiteral(
            "hl.window_rule({ name = \"clicker-window\", enabled = false })");
        runHypr({"eval", disable});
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
    m_windowRuleAdded = runHypr({"eval", code});
}

void Backend::resizeFloatingWindow(int width, int height) {
    if (!m_hyprAvailable || width <= 0 || height <= 0)
        return;

    const QString code = QStringLiteral(
        "hl.dispatch(hl.dsp.window.resize({ x = %1, y = %2, relative = false, "
        "window = \"class:clicker\" }))").arg(width).arg(height);
    runHypr({"eval", code});
}

bool Backend::save() {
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
        item.insert(QStringLiteral("label"), key.valid() ? Hotkey::label(key) : QString());
        item.insert(QStringLiteral("set"), key.valid());
        list.append(item);
    }
    return list;
}

bool Backend::singleKeyBinding() const {
    for (const Hotkey::Key &key : m_settings.hotkeys)
        if (key.single())
            return true;
    return false;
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
    if (!m_hotkeyService)
        return;

    QString error;
    if (m_mode == Mode::Clicker && !m_captureActive)
        applyHotkeys(m_settings.hotkeys, &error);
    else
        applyHotkeys({}, &error);
    if (!error.isEmpty())
        setError(error);
}

void Backend::beginRun(int interval, int jitter, MouseButton button, bool doubleClick, int limit) {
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
            setError(tr("%1 cannot be pressed by Auto Key.").arg(Hotkey::label(key)));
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

    // Start pressing only when a real focus event confirms Sober, or when a
    // test provides its own focus flag. This avoids a stale focus state
    // sending a key to the wrong window at startup.
    if (m_autoKeyOverride && soberFocused())
        beginAutoKeyLoop();
}

void Backend::beginAutoKeyLoop() {
    if (m_mode != Mode::AutoKey || !m_keying || m_keyLoop->isRunning())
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
    if (x == m_settings.x && y == m_settings.y)
        return;
    m_settings.x = x;
    m_settings.y = y;
    save();
    emit positionChanged();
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
    if (!runHypr({"dispatch", code}, nullptr, &error)) {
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
    if (!runHypr({"cursorpos"}, &output, &error)) {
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

bool Backend::runHypr(const QStringList &arguments, QByteArray *output, QString *error) {
    QProcess process;
    process.start(QStringLiteral("hyprctl"), arguments);
    if (!process.waitForStarted(1000)) {
        if (error)
            *error = tr("hyprctl is not available.");
        return false;
    }
    if (!process.waitForFinished(2000)) {
        process.kill();
        process.waitForFinished(200);
        if (error)
            *error = tr("hyprctl timed out.");
        return false;
    }
    if (output)
        *output = process.readAllStandardOutput();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (error) {
            const QString text = QString::fromUtf8(process.readAllStandardError()).trimmed();
            *error = text.isEmpty() ? tr("hyprctl failed.") : text;
        }
        return false;
    }
    return true;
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
    for (int i = 0; i < m_settings.hotkeys.size(); ++i) {
        if (i == index)
            continue;
        const Hotkey::Key &other = m_settings.hotkeys[i];
        if (other.valid() && other.key.compare(candidate.key, Qt::CaseInsensitive) == 0) {
            setError(tr("%1 is already used by another binding.").arg(Hotkey::label(candidate)));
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
        item.insert(QStringLiteral("label"), key.valid() ? Hotkey::label(key) : QString());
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
        setError(tr("%1 cannot be pressed by Auto Key.").arg(Hotkey::label(candidate)));
        return false;
    }
    for (int i = 0; i < m_settings.autoKeys.size(); ++i) {
        if (i == index)
            continue;
        const Hotkey::Key &other = m_settings.autoKeys[i];
        if (other.valid() && other.key.compare(candidate.key, Qt::CaseInsensitive) == 0) {
            setError(tr("%1 is already used by another Auto Key.").arg(Hotkey::label(candidate)));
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
