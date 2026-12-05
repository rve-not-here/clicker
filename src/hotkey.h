#pragma once

#include <QString>
#include <QStringList>

// A keyboard chord that can be handed to Hyprland. Hyprland owns global keys
// on Wayland, so the app does not listen for the hotkey itself: it registers a
// binding that runs `clicker --toggle`, and drops it again on exit.
namespace Hotkey {

// Hyprland's modmask bits.
enum Modifier : unsigned {
    Shift = 1,
    Ctrl = 4,
    Alt = 8,
    Super = 64
};

struct Key {
    unsigned mods = 0;
    QString key; // an xkb keysym name, such as C, F12, space, or left

    bool valid() const { return !key.isEmpty(); }
    // A bare key (or Shift plus a key) would swallow normal typing, so a
    // global shortcut needs at least one of Ctrl, Alt, or Super.
    bool usable() const { return valid() && (mods & (Ctrl | Alt | Super)); }

    bool operator==(const Key &other) const { return mods == other.mods && key == other.key; }
    bool operator!=(const Key &other) const { return !(*this == other); }
};

Key fromQt(int key, int modifiers);
QString label(const Key &key);
QString hyprKeys(const Key &key);

QString luaString(const QString &value);
QString shellQuote(const QString &value);
// Builds the Lua binding. The executable and each argument are quoted
// separately so paths with spaces and arguments both survive the shell.
QString bindCode(const Key &key, const QString &executable, const QStringList &arguments,
                 const QString &description);
QString unbindCode(const Key &key);

// The first binding that would take this chord, ignoring our own. Returns an
// empty string when the chord is free.
QString conflict(const QByteArray &bindsJson, const Key &key);
bool hasBind(const QByteArray &bindsJson, const Key &key, const QString &description);

}
