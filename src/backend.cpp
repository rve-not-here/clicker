#include "backend.h"

#include <QCoreApplication>
#include <QProcess>
#include <QStandardPaths>

Backend::Backend()
    : Backend(Options()) {}

Backend::Backend(const Options &options, QObject *parent)
    : QObject(parent),
      m_configPath(options.configPath.isEmpty() ? Settings::defaultPath() : options.configPath),
      m_globalHotkeys(options.globalHotkeys) {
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

    m_hotkey = {m_settings.hotkeyMods, m_settings.hotkeyKey};
    if (!m_hotkey.usable())
        m_hotkey = {};

    m_hyprAvailable = m_globalHotkeys && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") &&
                      !QStandardPaths::findExecutable("hyprctl").isEmpty();

    m_positionWatch.setInterval(750);
    connect(&m_positionWatch, &QTimer::timeout, this, [this] {
        if (m_clicking && m_settings.fixedPosition)
            moveCursorToPosition();
    });

    // Hyprland drops runtime bindings when its config reloads (Omarchy does
    // that on theme changes), so put ours back when it goes missing.
    m_hotkeyWatch.setInterval(8000);
    connect(&m_hotkeyWatch, &QTimer::timeout, this, [this] {
        if (!m_hyprAvailable || !m_hotkey.usable())
            return;
        QByteArray binds;
        if (!runHypr({"-j", "binds"}, &binds))
            return;
        if (!Hotkey::hasBind(binds, m_hotkey, QStringLiteral("Clicker")))
            registerHotkey(m_hotkey, false);
    });

    if (m_hyprAvailable) {
        if (m_hotkey.valid())
            registerHotkey(m_hotkey, true);
        m_hotkeyWatch.start();
    }
}

Backend::~Backend() {
    m_hotkeyWatch.stop();
    m_positionWatch.stop();
    if (m_loop)
        m_loop->end();
    if (m_hyprAvailable && m_hotkey.valid())
        unbindHotkey(m_hotkey);
}

void Backend::save() {
    QString error;
    if (!m_settings.save(m_configPath, &error))
        setError(tr("Could not save settings: %1").arg(error));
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

void Backend::start() {
    if (m_clicking)
        return;
    beginRun(m_settings.interval, m_settings.jitter, buttonFromName(m_settings.button),
             m_settings.doubleClick, m_settings.limit);
}

void Backend::stop() {
    if (!m_clicking)
        return;
    m_positionWatch.stop();
    m_loop->end();
    m_clicking = false;
    emit clickingChanged();
}

void Backend::toggle() {
    if (m_clicking)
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

bool Backend::registerHotkey(const Hotkey::Key &key, bool report) {
    QByteArray binds;
    QString error;
    if (!runHypr({"-j", "binds"}, &binds, &error)) {
        if (report)
            setError(tr("Could not ask Hyprland for its shortcuts: %1").arg(error));
        return false;
    }

    if (Hotkey::hasBind(binds, key, QStringLiteral("Clicker")))
        return true;

    const QString conflict = Hotkey::conflict(binds, key);
    if (!conflict.isEmpty()) {
        if (report)
            setError(tr("%1 is already bound to %2 in Hyprland.").arg(Hotkey::label(key), conflict));
        return false;
    }

    const QString code = Hotkey::bindCode(key, QCoreApplication::applicationFilePath(),
                                          {QStringLiteral("--toggle")}, QStringLiteral("Clicker"));
    if (!runHypr({"eval", code}, nullptr, &error)) {
        if (report)
            setError(tr("Hyprland did not accept the shortcut: %1").arg(error));
        return false;
    }
    return true;
}

void Backend::unbindHotkey(const Hotkey::Key &key) {
    if (!m_hyprAvailable || !key.valid())
        return;
    QByteArray binds;
    if (!runHypr({"-j", "binds"}, &binds))
        return;
    if (!Hotkey::hasBind(binds, key, QStringLiteral("Clicker")))
        return;
    runHypr({"eval", Hotkey::unbindCode(key)});
}

bool Backend::setHotkey(int key, int modifiers) {
    const Hotkey::Key candidate = Hotkey::fromQt(key, modifiers);
    if (!candidate.valid()) {
        setError(tr("That key cannot be used in a shortcut."));
        return false;
    }
    if (!candidate.usable()) {
        setError(tr("Add Ctrl, Alt, or Super to the shortcut."));
        return false;
    }
    if (!m_hyprAvailable) {
        setError(tr("Global shortcuts need Hyprland."));
        return false;
    }

    if (candidate == m_hotkey) {
        if (registerHotkey(candidate, true)) {
            clearError();
            return true;
        }
        return false;
    }

    // Free the old chord first so the same key never ends up bound twice.
    const Hotkey::Key previous = m_hotkey;
    if (previous.valid())
        unbindHotkey(previous);

    if (!registerHotkey(candidate, true)) {
        if (previous.valid())
            registerHotkey(previous, false);
        return false;
    }

    m_hotkey = candidate;
    m_settings.hotkeyMods = candidate.mods;
    m_settings.hotkeyKey = candidate.key;
    save();
    emit hotkeyChanged();
    clearError();
    return true;
}

void Backend::clearHotkey() {
    if (m_hotkey.valid())
        unbindHotkey(m_hotkey);
    m_hotkey = {};
    m_settings.hotkeyMods = 0;
    m_settings.hotkeyKey.clear();
    save();
    emit hotkeyChanged();
    clearError();
}
