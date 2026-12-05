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
        }
    });
    connect(m_loop.get(), &ClickLoop::failed, this, [this] {
        setError(tr("Clicking stopped: the virtual mouse is no longer writable."));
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
    if (m_loop)
        m_loop->end();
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

void Backend::start() {
    if (m_clicking || m_starting)
        return;

    // Give the user time to move to the target window or position. The
    // countdown is cancellable, and the click limit starts only once clicking
    // really begins.
    if (m_settings.delay > 0) {
        m_starting = true;
        m_countdown = m_settings.delay;
        emit startingChanged();
        emit countdownChanged();
        m_startTimer.start();
        return;
    }

    beginRunFromSettings();
}

void Backend::stop() {
    if (m_starting) {
        m_startTimer.stop();
        m_starting = false;
        m_countdown = 0;
        emit startingChanged();
        emit countdownChanged();
        return;
    }

    if (!m_clicking)
        return;
    m_positionWatch.stop();
    m_loop->end();
    m_clicking = false;
    emit clickingChanged();
}

void Backend::toggle() {
    if (m_clicking || m_starting)
        stop();
    else
        start();
}

void Backend::quit() {
    stop();
    QCoreApplication::quit();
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
    if (!applyHotkeys(next, &error)) {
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
    if (!applyHotkeys(next, &error)) {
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

    QString error;
    if (!applyHotkeys(m_settings.hotkeys, &error))
        setError(error);
}

void Backend::resetBindings() {
    const QList<Hotkey::Key> defaults = Settings().hotkeys;
    QString error;
    if (!applyHotkeys(defaults, &error)) {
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
