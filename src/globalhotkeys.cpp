#include "globalhotkeys.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QHash>
#include <QProcess>
#include <QStandardPaths>

#ifdef HAVE_X11
#include <QElapsedTimer>
#include <QSet>
#include <QSocketNotifier>

#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>

namespace {

int x11Error = 0;

int x11ErrorHandler(Display *, XErrorEvent *event) {
    if (x11Error == 0)
        x11Error = event->error_code;
    return 0;
}

QList<unsigned> lockVariants() {
    return {0u, LockMask, Mod2Mask, LockMask | Mod2Mask};
}

} // namespace

// A separate Xlib connection keeps XGrabKey independent from Qt's own xcb
// connection. QSocketNotifier drives the event pump from the main thread.
struct X11Hotkeys {
    explicit X11Hotkeys(GlobalHotkeys *owner) : owner(owner) {}

    ~X11Hotkeys() { close(); }

    bool open(QString *error) {
        if (display)
            return true;
        display = XOpenDisplay(nullptr);
        if (!display) {
            if (error)
                *error = QStringLiteral("Cannot open the X display.");
            return false;
        }
        root = DefaultRootWindow(display);
        Bool supported = False;
        XkbSetDetectableAutoRepeat(display, True, &supported);
        clock.start();
        lastTrigger.clear();
        notifier = new QSocketNotifier(ConnectionNumber(display), QSocketNotifier::Read);
        QObject::connect(notifier, &QSocketNotifier::activated, notifier, [this] { process(); });
        return true;
    }

    void close() {
        if (!display)
            return;
        ungrab(keys);
        keys.clear();
        if (notifier) {
            delete notifier;
            notifier = nullptr;
        }
        XCloseDisplay(display);
        display = nullptr;
        root = 0;
    }

    bool apply(const QList<Hotkey::Key> &wanted, QString *error) {
        if (!open(error))
            return false;

        const QList<Hotkey::Key> previous = keys;
        ungrab(previous);
        if (!grab(wanted, error)) {
            ungrab(wanted);
            QString ignored;
            grab(previous, &ignored);
            return false;
        }
        keys = wanted;
        return true;
    }

    void clear() {
        if (!display)
            return;
        ungrab(keys);
        keys.clear();
    }

    static KeySym toKeySym(const QString &name) {
        // Qt's arrow key names are lower case; X11's keysym names are not.
        static const QHash<QString, QString> aliases = {
            {QStringLiteral("left"), QStringLiteral("Left")},
            {QStringLiteral("right"), QStringLiteral("Right")},
            {QStringLiteral("up"), QStringLiteral("Up")},
            {QStringLiteral("down"), QStringLiteral("Down")},
        };
        QString canonical = aliases.value(name, name);
        if (canonical.size() == 1)
            canonical = canonical.toUpper();
        return XStringToKeysym(canonical.toLatin1().constData());
    }

    void ungrab(const QList<Hotkey::Key> &wanted) {
        if (!display)
            return;
        for (const Hotkey::Key &key : wanted) {
            if (!key.valid())
                continue;
            const KeySym symbol = toKeySym(key.key);
            if (symbol == NoSymbol)
                continue;
            for (unsigned variant : lockVariants())
                XUngrabKey(display, symbol, key.mods | variant, root);
        }
        XFlush(display);
        pressed.clear();
        lastTrigger.clear();
    }

    bool grab(const QList<Hotkey::Key> &wanted, QString *error) {
        if (!display)
            return false;

        x11Error = 0;
        XErrorHandler previousHandler = XSetErrorHandler(x11ErrorHandler);
        for (const Hotkey::Key &key : wanted) {
            if (!key.valid())
                continue;
            const KeySym symbol = toKeySym(key.key);
            if (symbol == NoSymbol) {
                if (error)
                    *error = QStringLiteral("X11 does not know the key %1.").arg(key.key);
                XSetErrorHandler(previousHandler);
                return false;
            }
            // owner_events=False keeps delivery on the root grab even when the
            // focused window belongs to another X client.
            for (unsigned variant : lockVariants())
                XGrabKey(display, symbol, key.mods | variant, root, False,
                         GrabModeAsync, GrabModeAsync);
        }
        XSync(display, False);
        XSetErrorHandler(previousHandler);

        if (x11Error != 0) {
            if (error) {
                *error = x11Error == BadAccess
                             ? QStringLiteral("A shortcut is already in use by another program.")
                             : QStringLiteral("X11 refused the shortcut (error %1).").arg(x11Error);
            }
            return false;
        }
        return true;
    }

    void process() {
        if (!display)
            return;
        while (XPending(display) > 0) {
            XEvent event;
            XNextEvent(display, &event);
            if (event.type == KeyPress) {
                const int keycode = event.xkey.keycode;
                if (pressed.contains(keycode))
                    continue;
                pressed.insert(keycode);
                // Also covers X servers that cannot report auto-repeat. Keep
                // the debounce per key: a different shortcut pressed within
                // the window must still fire.
                const qint64 now = clock.elapsed();
                const qint64 previous = lastTrigger.value(keycode, -1000000);
                if (now - previous >= 220) {
                    lastTrigger.insert(keycode, now);
                    emit owner->triggered();
                }
            } else if (event.type == KeyRelease) {
                pressed.remove(event.xkey.keycode);
            }
        }
    }

    Display *display = nullptr;
    Window root = 0;
    QSocketNotifier *notifier = nullptr;
    QList<Hotkey::Key> keys;
    QSet<int> pressed;
    QHash<int, qint64> lastTrigger;
    QElapsedTimer clock;
    GlobalHotkeys *owner = nullptr;
};

#else
struct X11Hotkeys {};
#endif // HAVE_X11

GlobalHotkeys::GlobalHotkeys(QObject *parent, const QString &description,
                             const QStringList &arguments)
    : QObject(parent), m_description(description), m_arguments(arguments) {
    const QString hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
    if (!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") && !hyprctl.isEmpty()) {
        m_environment = Environment::Hyprland;
        m_hyprctl = hyprctl;
        m_hyprWatch.setInterval(8000);
        connect(&m_hyprWatch, &QTimer::timeout, this, &GlobalHotkeys::watchHyprland);
        m_hyprWatch.start();
        return;
    }

#ifdef HAVE_X11
    // Under XWayland an X grab only reaches X11 clients, so it is not a
    // system-wide shortcut. Only claim X11 support in a real X11 session.
    const bool waylandSession = !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") ||
                                qEnvironmentVariable("XDG_SESSION_TYPE") == QStringLiteral("wayland");
    if (QGuiApplication::platformName() == QStringLiteral("xcb") && !waylandSession &&
        !qEnvironmentVariableIsEmpty("DISPLAY")) {
        m_environment = Environment::X11;
        m_x11 = std::make_unique<X11Hotkeys>(this);
    }
#endif
}

GlobalHotkeys::~GlobalHotkeys() {
    m_hyprWatch.stop();
    clear();
}

QString GlobalHotkeys::description() const {
    switch (m_environment) {
    case Environment::Hyprland: return QStringLiteral("Hyprland");
    case Environment::X11: return QStringLiteral("X11");
    case Environment::Unsupported: break;
    }
    return {};
}

bool GlobalHotkeys::apply(const QList<Hotkey::Key> &keys, QString *error) {
    if (!available()) {
        m_keys = keys;
        return true;
    }
    if (m_keys == keys)
        return true;

    switch (m_environment) {
    case Environment::Hyprland: return applyHyprland(keys, error);
    case Environment::X11:
#ifdef HAVE_X11
        return m_x11->apply(keys, error);
#else
        break;
#endif
    case Environment::Unsupported: break;
    }
    m_keys = keys;
    return true;
}

void GlobalHotkeys::clear() {
    if (m_environment == Environment::Hyprland) {
        QString ignored;
        unbindHyprland(m_keys, &ignored);
    }
#ifdef HAVE_X11
    else if (m_environment == Environment::X11 && m_x11) {
        m_x11->clear();
    }
#endif
    m_keys.clear();
}

bool GlobalHotkeys::applyHyprland(const QList<Hotkey::Key> &keys, QString *error) {
    const QList<Hotkey::Key> previous = m_keys;

    if (!unbindHyprland(previous, error))
        return false;

    if (!bindHyprland(keys, error)) {
        QString ignored;
        unbindHyprland(keys, &ignored);
        bindHyprland(previous, &ignored);
        return false;
    }

    m_keys = keys;
    return true;
}

bool GlobalHotkeys::bindHyprland(const QList<Hotkey::Key> &keys, QString *error) {
    QByteArray binds;
    if (!runHypr({QStringLiteral("-j"), QStringLiteral("binds")}, &binds, error))
        return false;

    QSet<QString> seen;
    for (const Hotkey::Key &key : keys) {
        if (!key.valid())
            continue;
        const QString id = QString::number(key.mods) + QLatin1Char(':') + key.key.toLower();
        if (seen.contains(id))
            continue;
        seen.insert(id);

        if (Hotkey::hasBind(binds, key, m_description))
            continue;
        const QString conflict = Hotkey::conflict(binds, key);
        if (!conflict.isEmpty()) {
            if (error)
                *error = tr("%1 is already bound to %2 in Hyprland.")
                             .arg(Hotkey::label(key), conflict);
            return false;
        }

        const QString code = Hotkey::bindCode(key, QCoreApplication::applicationFilePath(),
                                              m_arguments, m_description);
        if (!runHypr({QStringLiteral("eval"), code}, nullptr, error))
            return false;
    }
    return true;
}

bool GlobalHotkeys::unbindHyprland(const QList<Hotkey::Key> &keys, QString *error) {
    bool any = false;
    for (const Hotkey::Key &key : keys)
        any = any || key.valid();
    if (!any)
        return true;

    QByteArray binds;
    if (!runHypr({QStringLiteral("-j"), QStringLiteral("binds")}, &binds, error))
        return false;

    for (const Hotkey::Key &key : keys) {
        if (!key.valid() || !Hotkey::hasBind(binds, key, m_description))
            continue;
        if (!runHypr({QStringLiteral("eval"), Hotkey::unbindCode(key)}, nullptr, error))
            return false;
    }
    return true;
}

void GlobalHotkeys::watchHyprland() {
    if (m_environment != Environment::Hyprland || m_keys.isEmpty())
        return;

    QByteArray binds;
    if (!runHypr({QStringLiteral("-j"), QStringLiteral("binds")}, &binds))
        return;

    QSet<QString> seen;
    for (const Hotkey::Key &key : m_keys) {
        if (!key.valid())
            continue;
        const QString id = QString::number(key.mods) + QLatin1Char(':') + key.key.toLower();
        if (seen.contains(id))
            continue;
        seen.insert(id);
        if (Hotkey::hasBind(binds, key, m_description))
            continue;
        if (!Hotkey::conflict(binds, key).isEmpty())
            continue;
        const QString code = Hotkey::bindCode(key, QCoreApplication::applicationFilePath(),
                                              m_arguments, m_description);
        runHypr({QStringLiteral("eval"), code});
    }
}

bool GlobalHotkeys::runHypr(const QStringList &arguments, QByteArray *output, QString *error) {
    QProcess process;
    process.start(m_hyprctl, arguments);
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
