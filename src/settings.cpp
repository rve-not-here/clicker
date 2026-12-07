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
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        Settings settings;
        settings.profiles.insert(settings.activeProfile, settings.toJson());
        return settings;
    }

    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    if (root.isEmpty()) {
        Settings settings;
        settings.profiles.insert(settings.activeProfile, settings.toJson());
        return settings;
    }

    Settings settings = fromJson(root);
    const QJsonObject storedProfiles = root.value("profiles").toObject();
    if (!storedProfiles.isEmpty()) {
        QMap<QString, QJsonObject> profiles;
        for (auto it = storedProfiles.begin(); it != storedProfiles.end(); ++it) {
            if (it.key().trimmed().isEmpty() || !it.value().isObject())
                continue;
            profiles.insert(it.key(), it.value().toObject());
        }
        if (profiles.isEmpty())
            profiles.insert(QStringLiteral("Default"), settings.toJson());
        const QString wanted = root.value("activeProfile").toString();
        const QString active = profiles.contains(wanted) ? wanted : profiles.firstKey();
        const Hotkey::Key emergency = settings.emergencyStop;
        const bool emergencyEnabled = settings.emergencyStopEnabled;
        settings = fromJson(profiles.value(active));
        settings.profiles = profiles;
        settings.activeProfile = active;
        settings.emergencyStop = emergency;
        settings.emergencyStopEnabled = emergencyEnabled;
    } else {
        settings.activeProfile = QStringLiteral("Default");
        settings.profiles.insert(settings.activeProfile, settings.toJson());
    }
    settings.emergencyStop = Hotkey::Key{0u, root.value("emergencyStopKey").toString(QStringLiteral("F12"))};
    if (!settings.emergencyStop.valid())
        settings.emergencyStop = Hotkey::Key{0u, QStringLiteral("F12")};
    settings.emergencyStopEnabled = root.value("emergencyStopEnabled").toBool(true);
    return settings;
}

Settings Settings::fromJson(const QJsonObject &object) {
    Settings settings;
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

    // Newer configs can restrict Auto Clicker to Sober. Anything unknown, and
    // every config written before this option existed, stays on "any".
    const QString target = object.value("clickTarget").toString(settings.clickTarget);
    settings.clickTarget = target == "sober" ? "sober" : "any";
    settings.iconX = object.value("iconX").toInt(settings.iconX);
    settings.iconY = object.value("iconY").toInt(settings.iconY);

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

QJsonObject Settings::toJson() const {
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
    object.insert("clickTarget", clickTarget);
    object.insert("iconX", iconX);
    object.insert("iconY", iconY);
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
    return object;
}

bool Settings::save(const QString &path, QString *error) const {
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error)
            *error = QStringLiteral("Could not create %1").arg(info.absolutePath());
        return false;
    }

    QJsonObject object = toJson();
    QJsonObject storedProfiles;
    for (auto it = profiles.begin(); it != profiles.end(); ++it)
        storedProfiles.insert(it.key(), it.value());
    if (storedProfiles.isEmpty())
        storedProfiles.insert(activeProfile, toJson());
    storedProfiles.insert(activeProfile, toJson());
    object.insert("profiles", storedProfiles);
    object.insert("activeProfile", activeProfile);
    object.insert("emergencyStopKey", emergencyStop.key);
    object.insert("emergencyStopEnabled", emergencyStopEnabled);

    // Written beside the target and renamed, so a crash never leaves half a
    // config behind.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray payload = QJsonDocument(object).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
