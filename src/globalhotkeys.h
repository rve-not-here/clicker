#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

#include <memory>

#include "hotkey.h"

struct X11Hotkeys;

// Registers the configured shortcuts with whatever owns global keys on this
// session. Hyprland (Wayland) gets runtime bindings through `hyprctl`;
// plain X11 gets XGrabKey grabs on the root window. Other compositors are
// reported as unsupported instead of pretending the bindings work.
class GlobalHotkeys : public QObject {
    Q_OBJECT

public:
    enum class Environment {
        Unsupported,
        Hyprland,
        X11
    };

    explicit GlobalHotkeys(QObject *parent = nullptr,
                           const QString &description = QStringLiteral("Clicker"),
                           const QStringList &arguments = {QStringLiteral("--toggle")});
    ~GlobalHotkeys() override;

    Environment environment() const { return m_environment; }
    bool available() const { return m_environment != Environment::Unsupported; }
    QString description() const;

    // Replaces the registered shortcuts. Empty keys are ignored. On failure
    // the previous shortcuts stay registered and `error` explains why.
    bool apply(const QList<Hotkey::Key> &keys, QString *error);
    void clear();

signals:
    void triggered();

private:
    bool applyHyprland(const QList<Hotkey::Key> &keys, QString *error);
    bool bindHyprland(const QList<Hotkey::Key> &keys, QString *error);
    bool unbindHyprland(const QList<Hotkey::Key> &keys, QString *error);
    void watchHyprland();
    bool runHypr(const QStringList &arguments, QByteArray *output = nullptr, QString *error = nullptr);

    Environment m_environment = Environment::Unsupported;
    QString m_hyprctl;
    QString m_description;
    QStringList m_arguments;
    QList<Hotkey::Key> m_keys; // the shortcuts currently registered
    QTimer m_hyprWatch;
    std::unique_ptr<X11Hotkeys> m_x11;
};
