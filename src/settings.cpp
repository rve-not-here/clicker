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

#include <algorithm>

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
        const Hotkey::Key startStop = settings.startStop;
        const bool startStopEnabled = settings.startStopEnabled;
        const Hotkey::Key emergency = settings.emergencyStop;
        const bool emergencyEnabled = settings.emergencyStopEnabled;
        settings = fromJson(profiles.value(active));
        settings.profiles = profiles;
        settings.activeProfile = active;
        settings.startStop = startStop;
        settings.startStopEnabled = startStopEnabled;
        settings.emergencyStop = emergency;
        settings.emergencyStopEnabled = emergencyEnabled;
    } else {
        settings.activeProfile = QStringLiteral("Default");
        settings.profiles.insert(settings.activeProfile, settings.toJson());
    }
    settings.startStop = Hotkey::Key{root.value("startStopKey").toString(QStringLiteral("F11"))};
    if (!settings.startStop.valid())
        settings.startStop = Hotkey::Key{QStringLiteral("F11")};
    bool startStopEnabledDefault = true;
    if (!root.contains("startStopKey")) {
        const QString emergencyKey = root.value("emergencyStopKey").toString(QStringLiteral("F12"));
        const auto conflictsWithDefault = [](const Hotkey::Key &key) {
            return key.valid() && key.key.compare(QStringLiteral("F11"), Qt::CaseInsensitive) == 0;
        };
        startStopEnabledDefault = emergencyKey.compare(QStringLiteral("F11"), Qt::CaseInsensitive) != 0 &&
                                  !std::any_of(settings.hotkeys.cbegin(), settings.hotkeys.cend(), conflictsWithDefault) &&
                                  !std::any_of(settings.autoKeys.cbegin(), settings.autoKeys.cend(), conflictsWithDefault);
    }
    settings.startStopEnabled = root.value("startStopEnabled").toBool(startStopEnabledDefault);
    settings.emergencyStop = Hotkey::Key{root.value("emergencyStopKey").toString(QStringLiteral("F12"))};
    if (!settings.emergencyStop.valid())
        settings.emergencyStop = Hotkey::Key{QStringLiteral("F12")};
    settings.emergencyStopEnabled = root.value("emergencyStopEnabled").toBool(true);
    settings.feedbackSound = root.value("feedbackSound").toBool(settings.feedbackSound);
    settings.feedbackNotify = root.value("feedbackNotify").toBool(settings.feedbackNotify);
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
    settings.x = qBound(-100000, object.value("x").toInt(settings.x), 100000);
    settings.y = qBound(-100000, object.value("y").toInt(settings.y), 100000);

    // Newer configs can restrict Auto Clicker to Sober. Anything unknown, and
    // every config written before this option existed, stays on "any".
    const QString target = object.value("clickTarget").toString(settings.clickTarget);
    settings.clickTarget = target == "sober" ? "sober" : "any";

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
            const Hotkey::Key key{hotkey.value("key").toString()};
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
        const Hotkey::Key key{hotkey.value("key").toString()};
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
            const Hotkey::Key key{keyObject.value("key").toString()};
            if (key.valid()) {
                const QString id = key.key.toLower();
                if (seen.contains(id))
                    continue;
                seen.insert(id);
            }
            settings.autoKeys.append(key);
        }
    }

    settings.sequenceRepeat = qBound(0, object.value("sequenceRepeat").toInt(settings.sequenceRepeat), 1000000);
    if (object.contains("sequence")) {
        settings.sequence.clear();
        const QJsonArray array = object.value("sequence").toArray();
        for (const QJsonValue &value : array) {
            if (settings.sequence.size() >= 50)
                break;
            const QJsonObject stepObject = value.toObject();
            SequenceStep step;
            const QString type = stepObject.value("type").toString(step.type);
            step.type = (type == "click" || type == "key" || type == "wait") ? type : QStringLiteral("click");
            const QString button = stepObject.value("button").toString(step.button);
            if (button == "left" || button == "right" || button == "middle")
                step.button = button;
            step.key = stepObject.value("key").toString();
            step.waitMs = qBound(0, stepObject.value("waitMs").toInt(step.waitMs), 60000);
            step.x = qBound(-100000, stepObject.value("x").toInt(step.x), 100000);
            step.y = qBound(-100000, stepObject.value("y").toInt(step.y), 100000);
            step.hasPosition = stepObject.value("hasPosition").toBool(step.hasPosition);
            settings.sequence.append(step);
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
    QJsonArray hotkeyArray;
    for (const Hotkey::Key &key : hotkeys) {
        QJsonObject hotkeyObject;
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
    QJsonArray sequenceArray;
    for (const SequenceStep &step : sequence) {
        QJsonObject stepObject;
        stepObject.insert("type", step.type);
        stepObject.insert("button", step.button);
        stepObject.insert("key", step.key);
        stepObject.insert("waitMs", step.waitMs);
        stepObject.insert("x", step.x);
        stepObject.insert("y", step.y);
        stepObject.insert("hasPosition", step.hasPosition);
        sequenceArray.append(stepObject);
    }
    object.insert("sequence", sequenceArray);
    object.insert("sequenceRepeat", sequenceRepeat);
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
    object.insert("startStopKey", startStop.key);
    object.insert("startStopEnabled", startStopEnabled);
    object.insert("emergencyStopKey", emergencyStop.key);
    object.insert("emergencyStopEnabled", emergencyStopEnabled);
    object.insert("feedbackSound", feedbackSound);
    object.insert("feedbackNotify", feedbackNotify);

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
