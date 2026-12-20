#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// A single keyboard key shared by the Hyprland and X11 hotkey backends. The
// key is stored as an xkb keysym name (for example C, F12, space, or left),
// which Hyprland binds directly and the X11 backend translates with
// XStringToKeysym.
namespace Hotkey {

struct Key {
    QString key; // an xkb keysym name, such as C, F12, space, or left

    bool valid() const { return !key.isEmpty(); }
    bool operator==(const Key &other) const { return key == other.key; }
    bool operator!=(const Key &other) const { return !(*this == other); }
};

Key fromQt(int key);

// Linux evdev key code used by the Auto Key virtual keyboard. Returns 0 when
// the key has no mapping.
int linuxKeyCode(const QString &name);
QList<int> linuxKeyCodes();

QString luaString(const QString &value);
QString shellQuote(const QString &value);
// Builds the Lua binding. The executable and each argument are quoted
// separately so paths with spaces and arguments both survive the shell.
QString bindCode(const Key &key, const QString &executable, const QStringList &arguments,
                 const QString &description);
QString unbindCode(const Key &key);

// The first binding that would take this key, ignoring our own. Returns an
// empty string when the key is free.
QString conflict(const QByteArray &bindsJson, const Key &key);
bool hasBind(const QByteArray &bindsJson, const Key &key, const QString &description);

}
