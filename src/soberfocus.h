#pragma once

#include <QByteArray>
#include <QLocalSocket>
#include <QObject>
#include <QString>
#include <QTimer>

#include <memory>

struct X11Focus;

// Tracks whether Sober's window is the active window. Hyprland is watched
// through its event socket, which is event-driven and does not grab keys.
// Native X11 sessions are polled with XGetInputFocus.
class SoberFocusMonitor : public QObject {
    Q_OBJECT

public:
    explicit SoberFocusMonitor(QObject *parent = nullptr);
    ~SoberFocusMonitor() override;

    static bool isSoberIdentifier(const QString &name);
    static bool isSoberX11Window(const QString &resClass, const QString &resName);

    bool available() const { return m_available; }
    bool focused() const { return m_focused; }

signals:
    void focusedChanged();

private:
    void setFocused(bool focused);
    void connectHyprland();
    void readHyprland();
    void refreshHyprland();
    bool setupX11();
    void pollX11();

    QLocalSocket m_socket;
    QTimer m_retry;
    QTimer m_poll;
    QByteArray m_buffer;
    QString m_socketPath;
    bool m_available = false;
    bool m_focused = false;
    std::unique_ptr<X11Focus> m_x11;
};
