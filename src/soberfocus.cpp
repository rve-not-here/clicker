#include "soberfocus.h"

#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

#ifdef HAVE_X11
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

bool SoberFocusMonitor::isSoberIdentifier(const QString &name) {
    // README.md documents this Hyprland app_id for Sober's native Wayland
    // window. Keep the same exact allowlist for X11 class/name fields rather
    // than accepting unverified aliases or window-title lookalikes.
    return name == QStringLiteral("org.vinegarhq.Sober");
}

bool SoberFocusMonitor::isSoberX11Window(const QString &resClass, const QString &resName) {
    return isSoberIdentifier(resClass) || isSoberIdentifier(resName);
}

#ifdef HAVE_X11
struct X11Focus {
    ~X11Focus() {
        if (display)
            XCloseDisplay(display);
    }

    bool open() {
        display = XOpenDisplay(nullptr);
        return display != nullptr;
    }

    bool focused() const {
        if (!display)
            return false;
        Window window = None;
        int revert = RevertToNone;
        XGetInputFocus(display, &window, &revert);
        if (window == None || window == PointerRoot)
            return false;

        // The window manager may put focus on a child without WM_CLASS (or
        // with a different one). Walk up toward the root, bounded, so the
        // toplevel that owns the application is still checked.
        for (int depth = 0; depth < 8 && window != None; ++depth) {
            XClassHint hint {};
            const bool hasHint = XGetClassHint(display, window, &hint);
            const bool match = hasHint && SoberFocusMonitor::isSoberX11Window(
                QString::fromLocal8Bit(hint.res_class ? hint.res_class : ""),
                QString::fromLocal8Bit(hint.res_name ? hint.res_name : ""));
            if (hint.res_name)
                XFree(hint.res_name);
            if (hint.res_class)
                XFree(hint.res_class);
            if (match)
                return true;

            Window rootReturn = None;
            Window parent = None;
            Window *children = nullptr;
            unsigned int childCount = 0;
            if (!XQueryTree(display, window, &rootReturn, &parent, &children, &childCount))
                break;
            if (children)
                XFree(children);
            if (parent == None || parent == rootReturn || parent == window)
                break;
            window = parent;
        }
        return false;
    }

    Display *display = nullptr;
};
#else
struct X11Focus {};
#endif

SoberFocusMonitor::SoberFocusMonitor(QObject *parent) : QObject(parent) {
    m_retry.setSingleShot(true);
    m_retry.setInterval(1000);
    connect(&m_retry, &QTimer::timeout, this, &SoberFocusMonitor::connectHyprland);

    const QString signature = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (!signature.isEmpty()) {
        QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
        if (runtime.isEmpty())
            runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        m_socketPath = runtime + "/hypr/" + signature + "/.socket2.sock";
        m_available = QFileInfo::exists(m_socketPath);
        if (m_available) {
            connect(&m_socket, &QLocalSocket::readyRead, this, &SoberFocusMonitor::readHyprland);
            connect(&m_socket, &QLocalSocket::disconnected, this, [this] {
                setFocused(false);
                m_socket.abort();
                m_retry.start();
            });
            connectHyprland();
        }
        return;
    }

#ifdef HAVE_X11
    const bool waylandSession = !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") ||
                                qEnvironmentVariable("XDG_SESSION_TYPE") == QStringLiteral("wayland");
    if (QGuiApplication::platformName() == QStringLiteral("xcb") && !waylandSession &&
        !qEnvironmentVariableIsEmpty("DISPLAY") && setupX11()) {
        m_available = true;
        m_poll.setInterval(150);
        connect(&m_poll, &QTimer::timeout, this, &SoberFocusMonitor::pollX11);
        m_poll.start();
        pollX11();
    }
#endif
}

SoberFocusMonitor::~SoberFocusMonitor() {
    m_retry.stop();
    m_poll.stop();
    m_socket.abort();
}

void SoberFocusMonitor::setFocused(bool focused) {
    if (m_focused == focused)
        return;
    m_focused = focused;
    emit focusedChanged();
}

void SoberFocusMonitor::connectHyprland() {
    if (!m_available || m_socket.state() != QLocalSocket::UnconnectedState)
        return;

    m_socket.connectToServer(m_socketPath);
    if (!m_socket.waitForConnected(100)) {
        m_retry.start();
        return;
    }
    m_buffer.clear();
    refreshHyprland();
}

void SoberFocusMonitor::readHyprland() {
    m_buffer += m_socket.readAll();
    while (true) {
        const int newline = m_buffer.indexOf('\n');
        if (newline < 0)
            break;
        const QByteArray line = m_buffer.left(newline).trimmed();
        m_buffer.remove(0, newline + 1);

        static const QByteArray prefix("activewindow>>");
        if (line.startsWith(prefix)) {
            const QByteArray className = line.mid(prefix.size()).split(',').value(0);
            setFocused(isSoberIdentifier(QString::fromUtf8(className)));
        }
    }
}

void SoberFocusMonitor::refreshHyprland() {
    const QString hyprctl = QStandardPaths::findExecutable(QStringLiteral("hyprctl"));
    if (hyprctl.isEmpty())
        return;
    QProcess process;
    process.start(hyprctl, {QStringLiteral("-j"), QStringLiteral("activewindow")});
    if (!process.waitForStarted(500))
        return;
    if (!process.waitForFinished(800)) {
        process.kill();
        process.waitForFinished(100);
        return;
    }
    const QJsonObject object = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
    setFocused(isSoberIdentifier(object.value(QStringLiteral("class")).toString()));
}

bool SoberFocusMonitor::setupX11() {
#ifdef HAVE_X11
    m_x11 = std::make_unique<X11Focus>();
    return m_x11->open();
#else
    return false;
#endif
}

void SoberFocusMonitor::pollX11() {
#ifdef HAVE_X11
    if (m_x11)
        setFocused(m_x11->focused());
#endif
}
