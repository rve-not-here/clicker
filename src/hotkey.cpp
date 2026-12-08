#include "hotkey.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <Qt>

#include <linux/input-event-codes.h>

namespace {

QString keyName(int key) {
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return QString(QChar('A' + key - Qt::Key_A));
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return QString(QChar('0' + key - Qt::Key_0));
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
        return QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);

    switch (key) {
    case Qt::Key_Space: return QStringLiteral("space");
    case Qt::Key_Return:
    case Qt::Key_Enter: return QStringLiteral("Return");
    case Qt::Key_Tab: return QStringLiteral("Tab");
    case Qt::Key_Backspace: return QStringLiteral("BackSpace");
    case Qt::Key_Escape: return QStringLiteral("Escape");
    case Qt::Key_Delete: return QStringLiteral("Delete");
    case Qt::Key_Insert: return QStringLiteral("Insert");
    case Qt::Key_Home: return QStringLiteral("Home");
    case Qt::Key_End: return QStringLiteral("End");
    case Qt::Key_PageUp: return QStringLiteral("Prior");
    case Qt::Key_PageDown: return QStringLiteral("Next");
    case Qt::Key_Left: return QStringLiteral("left");
    case Qt::Key_Right: return QStringLiteral("right");
    case Qt::Key_Up: return QStringLiteral("up");
    case Qt::Key_Down: return QStringLiteral("down");
    case Qt::Key_Print: return QStringLiteral("Print");
    case Qt::Key_Menu: return QStringLiteral("Menu");
    case Qt::Key_Minus: return QStringLiteral("minus");
    case Qt::Key_Equal: return QStringLiteral("equal");
    case Qt::Key_BracketLeft: return QStringLiteral("bracketleft");
    case Qt::Key_BracketRight: return QStringLiteral("bracketright");
    case Qt::Key_Backslash: return QStringLiteral("backslash");
    case Qt::Key_Semicolon: return QStringLiteral("semicolon");
    case Qt::Key_Apostrophe: return QStringLiteral("apostrophe");
    case Qt::Key_Comma: return QStringLiteral("comma");
    case Qt::Key_Period: return QStringLiteral("period");
    case Qt::Key_Slash: return QStringLiteral("slash");
    case Qt::Key_QuoteLeft: return QStringLiteral("grave");

    // Shifted punctuation arrives as its own Qt key; the physical key behind
    // it is what Hyprland wants.
    case Qt::Key_Exclam: return QStringLiteral("1");
    case Qt::Key_At: return QStringLiteral("2");
    case Qt::Key_NumberSign: return QStringLiteral("3");
    case Qt::Key_Dollar: return QStringLiteral("4");
    case Qt::Key_Percent: return QStringLiteral("5");
    case Qt::Key_AsciiCircum: return QStringLiteral("6");
    case Qt::Key_Ampersand: return QStringLiteral("7");
    case Qt::Key_Asterisk: return QStringLiteral("8");
    case Qt::Key_ParenLeft: return QStringLiteral("9");
    case Qt::Key_ParenRight: return QStringLiteral("0");
    case Qt::Key_Underscore: return QStringLiteral("minus");
    case Qt::Key_Plus: return QStringLiteral("equal");
    case Qt::Key_BraceLeft: return QStringLiteral("bracketleft");
    case Qt::Key_BraceRight: return QStringLiteral("bracketright");
    case Qt::Key_Bar: return QStringLiteral("backslash");
    case Qt::Key_Colon: return QStringLiteral("semicolon");
    case Qt::Key_QuoteDbl: return QStringLiteral("apostrophe");
    case Qt::Key_Less: return QStringLiteral("comma");
    case Qt::Key_Greater: return QStringLiteral("period");
    case Qt::Key_Question: return QStringLiteral("slash");
    case Qt::Key_AsciiTilde: return QStringLiteral("grave");
    default: return {};
    }
}

bool isModifierKey(int key) {
    switch (key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
    case Qt::Key_AltGr:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_Hyper_L:
    case Qt::Key_Hyper_R:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
        return true;
    default:
        return false;
    }
}

} // namespace

Hotkey::Key Hotkey::fromQt(int key) {
    Key result;
    if (isModifierKey(key))
        return result;

    result.key = keyName(key);
    return result;
}

QString Hotkey::hyprKeys(const Key &key) {
    QStringList parts;
    if (key.mods & Super)
        parts << QStringLiteral("SUPER");
    if (key.mods & Ctrl)
        parts << QStringLiteral("CTRL");
    if (key.mods & Alt)
        parts << QStringLiteral("ALT");
    if (key.mods & Shift)
        parts << QStringLiteral("SHIFT");
    if (!key.key.isEmpty())
        parts << key.key;
    return parts.join(QStringLiteral(" + "));
}

QString Hotkey::label(const Key &key) {
    return key.key;
}

namespace {

const int letterLinuxKeyCodes[26] = {
    KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I,
    KEY_J, KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R,
    KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
};

// Linux does not number the F-keys contiguously: F1-F10 are 59-68, F11 and
// F12 are 87 and 88, and F13-F24 are 183-194.
int functionLinuxKeyCode(int number) {
    if (number >= 1 && number <= 10)
        return KEY_F1 + number - 1;
    if (number == 11)
        return KEY_F11;
    if (number == 12)
        return KEY_F12;
    if (number >= 13 && number <= 24)
        return KEY_F13 + number - 13;
    return 0;
}

const QHash<QString, int> &namedLinuxKeyCodes() {
    static const QHash<QString, int> codes = {
        {QStringLiteral("space"), KEY_SPACE},
        {QStringLiteral("Return"), KEY_ENTER},
        {QStringLiteral("Tab"), KEY_TAB},
        {QStringLiteral("BackSpace"), KEY_BACKSPACE},
        {QStringLiteral("Escape"), KEY_ESC},
        {QStringLiteral("Delete"), KEY_DELETE},
        {QStringLiteral("Insert"), KEY_INSERT},
        {QStringLiteral("Home"), KEY_HOME},
        {QStringLiteral("End"), KEY_END},
        {QStringLiteral("Prior"), KEY_PAGEUP},
        {QStringLiteral("Next"), KEY_PAGEDOWN},
        {QStringLiteral("left"), KEY_LEFT},
        {QStringLiteral("right"), KEY_RIGHT},
        {QStringLiteral("up"), KEY_UP},
        {QStringLiteral("down"), KEY_DOWN},
        {QStringLiteral("Print"), KEY_SYSRQ},
        {QStringLiteral("Menu"), KEY_MENU},
        {QStringLiteral("minus"), KEY_MINUS},
        {QStringLiteral("equal"), KEY_EQUAL},
        {QStringLiteral("bracketleft"), KEY_LEFTBRACE},
        {QStringLiteral("bracketright"), KEY_RIGHTBRACE},
        {QStringLiteral("backslash"), KEY_BACKSLASH},
        {QStringLiteral("semicolon"), KEY_SEMICOLON},
        {QStringLiteral("apostrophe"), KEY_APOSTROPHE},
        {QStringLiteral("comma"), KEY_COMMA},
        {QStringLiteral("period"), KEY_DOT},
        {QStringLiteral("slash"), KEY_SLASH},
        {QStringLiteral("grave"), KEY_GRAVE},
    };
    return codes;
}

} // namespace

int Hotkey::linuxKeyCode(const QString &name) {
    if (name.isEmpty())
        return 0;

    if (name.size() == 1) {
        const QChar character = name.at(0).toUpper();
        if (character >= QLatin1Char('A') && character <= QLatin1Char('Z'))
            return letterLinuxKeyCodes[character.unicode() - QLatin1Char('A').unicode()];
        if (character >= QLatin1Char('0') && character <= QLatin1Char('9')) {
            return character == QLatin1Char('0')
                       ? KEY_0
                       : KEY_1 + (character.unicode() - QLatin1Char('1').unicode());
        }
    }

    if (name.size() > 1 && name.at(0) == QLatin1Char('F')) {
        bool ok = false;
        const int number = name.mid(1).toInt(&ok);
        if (ok)
            return functionLinuxKeyCode(number);
    }

    return namedLinuxKeyCodes().value(name, 0);
}

QList<int> Hotkey::linuxKeyCodes() {
    QList<int> codes;
    for (int code : letterLinuxKeyCodes)
        codes.append(code);
    // Linux numbers the digit keys 1..9 then 0 contiguously, so this range
    // already ends on KEY_0.
    for (int i = 0; i < 10; ++i)
        codes.append(KEY_1 + i);
    for (int number = 1; number <= 24; ++number)
        codes.append(functionLinuxKeyCode(number));
    for (int code : namedLinuxKeyCodes())
        codes.append(code);
    return codes;
}

QString Hotkey::luaString(const QString &value) {
    QString escaped = value;
    escaped.replace('\\', QStringLiteral("\\\\"));
    escaped.replace('"', QStringLiteral("\\\""));
    escaped.replace('\n', QStringLiteral("\\n"));
    escaped.replace('\r', QString());
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString Hotkey::shellQuote(const QString &value) {
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

QString Hotkey::bindCode(const Key &key, const QString &executable, const QStringList &arguments,
                        const QString &description) {
    // exec_cmd runs through sh, so every word is quoted on its own. Quoting the
    // whole command line would turn the arguments into part of the file name.
    QString command = shellQuote(executable);
    for (const QString &argument : arguments)
        command += QLatin1Char(' ') + shellQuote(argument);

    // The description is how the app later recognizes its own binding in
    // `hyprctl binds`.
    // repeating=false is what stops a held key from firing the action again.
    return QStringLiteral("hl.bind(%1, hl.dsp.exec_cmd(%2), "
                          "{description = %3, repeating = false})")
        .arg(luaString(hyprKeys(key)), luaString(command), luaString(description));
}

QString Hotkey::unbindCode(const Key &key) {
    return QStringLiteral("hl.unbind(%1)").arg(luaString(hyprKeys(key)));
}

QString Hotkey::conflict(const QByteArray &bindsJson, const Key &key) {
    const QJsonArray binds = QJsonDocument::fromJson(bindsJson).array();
    for (const auto &value : binds) {
        const QJsonObject object = value.toObject();
        if (object.value("mouse").toBool())
            continue;
        if (!object.value("submap").toString().isEmpty())
            continue;
        if (object.value("modmask").toInt() != static_cast<int>(key.mods))
            continue;
        if (object.value("key").toString().compare(key.key, Qt::CaseInsensitive) != 0)
            continue;

        const QString description = object.value("description").toString();
        if (description == QStringLiteral("Clicker"))
            continue;

        if (!description.isEmpty())
            return description;
        const QString dispatcher = object.value("dispatcher").toString();
        const QString argument = object.value("arg").toString();
        const QString text = (dispatcher + QLatin1Char(' ') + argument).trimmed();
        return text.isEmpty() ? QStringLiteral("Hyprland") : text;
    }
    return {};
}

bool Hotkey::hasBind(const QByteArray &bindsJson, const Key &key, const QString &description) {
    const QJsonArray binds = QJsonDocument::fromJson(bindsJson).array();
    for (const auto &value : binds) {
        const QJsonObject object = value.toObject();
        if (object.value("modmask").toInt() != static_cast<int>(key.mods))
            continue;
        if (object.value("key").toString().compare(key.key, Qt::CaseInsensitive) != 0)
            continue;
        if (object.value("description").toString() == description)
            return true;
    }
    return false;
}