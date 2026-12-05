#include "settings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

QString Settings::defaultPath() {
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return directory + "/config.json";
}

Settings Settings::load(const QString &path) {
    Settings settings;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return settings;

    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    if (object.isEmpty())
        return settings;

    const int interval = object.value("interval").toInt(settings.interval);
    settings.interval = qBound(1, interval, 60000);
    const int jitter = object.value("jitter").toInt(settings.jitter);
    settings.jitter = qBound(0, jitter, 60000);

    const QString button = object.value("button").toString(settings.button);
    if (button == "left" || button == "right" || button == "middle")
        settings.button = button;

    settings.doubleClick = object.value("doubleClick").toBool(settings.doubleClick);
    settings.limit = qBound(0, object.value("limit").toInt(settings.limit), 1000000000);
    settings.delay = qBound(0, object.value("delay").toInt(settings.delay), 60);
    settings.keyInterval = qBound(1, object.value("keyInterval").toInt(settings.keyInterval), 60000);
    settings.fixedPosition = object.value("fixedPosition").toBool(settings.fixedPosition);
    settings.x = object.value("x").toInt(settings.x);
    settings.y = object.value("y").toInt(settings.y);

    // Configs from older versions have one "hotkey" object. Newer ones have a
    // "hotkeys" array; an empty array means the user removed every binding.
    if (object.contains("hotkeys")) {
        settings.hotkeys.clear();
        QSet<QString> seen;
        const QJsonArray array = object.value("hotkeys").toArray();
        for (const QJsonValue &value : array) {
            if (settings.hotkeys.size() >= 3)
                break;
            const QJsonObject hotkey = value.toObject();
            // Custom bindings are single keys now. Older configs may carry a
            // modifier mask; keep the key and drop the modifiers.
            const Hotkey::Key key{0u, hotkey.value("key").toString()};
            if (key.valid()) {
                const QString id = key.key.toLower();
                if (seen.contains(id))
                    continue;
                seen.insert(id);
            }
            settings.hotkeys.append(key);
        }
    } else if (object.contains("hotkey")) {
        settings.hotkeys.clear();
        const QJsonObject hotkey = object.value("hotkey").toObject();
        const Hotkey::Key key{0u, hotkey.value("key").toString()};
        if (key.valid())
            settings.hotkeys.append(key);
    }

    if (object.contains("autoKeys")) {
        settings.autoKeys.clear();
        QSet<QString> seen;
        const QJsonArray array = object.value("autoKeys").toArray();
        for (const QJsonValue &value : array) {
            if (settings.autoKeys.size() >= 3)
                break;
            const QJsonObject keyObject = value.toObject();
            const Hotkey::Key key{0u, keyObject.value("key").toString()};
            if (key.valid()) {
                const QString id = key.key.toLower();
                if (seen.contains(id))
                    continue;
                seen.insert(id);
            }
            settings.autoKeys.append(key);
        }
    }
    return settings;
}

bool Settings::save(const QString &path, QString *error) const {
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = QStringLiteral("Could not create %1").arg(info.absolutePath());
        return false;
    }

    QJsonObject object;
    object.insert("interval", interval);
    object.insert("jitter", jitter);
    object.insert("button", button);
    object.insert("doubleClick", doubleClick);
    object.insert("limit", limit);
    object.insert("delay", delay);
    object.insert("keyInterval", keyInterval);
    object.insert("fixedPosition", fixedPosition);
    object.insert("x", x);
    object.insert("y", y);
    QJsonArray hotkeyArray;
    for (const Hotkey::Key &key : hotkeys) {
        QJsonObject hotkeyObject;
        hotkeyObject.insert("mods", static_cast<int>(key.mods));
        hotkeyObject.insert("key", key.key);
        hotkeyArray.append(hotkeyObject);
    }
    object.insert("hotkeys", hotkeyArray);

    QJsonArray autoKeyArray;
    for (const Hotkey::Key &key : autoKeys) {
        QJsonObject keyObject;
        keyObject.insert("key", key.key);
        autoKeyArray.append(keyObject);
    }
    object.insert("autoKeys", autoKeyArray);

    // Written beside the target and renamed, so a crash never leaves half a
    // config behind.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
