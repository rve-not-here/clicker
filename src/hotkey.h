#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// A keyboard chord shared by the Hyprland and X11 hotkey backends. The key is
// stored as an xkb keysym name (for example C, F12, space, or left), which
// Hyprland binds directly and the X11 backend translates with XStringToKeysym.
namespace Hotkey {

// These match Hyprland's modmask bits and X11's ShiftMask, ControlMask,
// Mod1Mask, and Mod4Mask, so both backends can share the stored chord.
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
