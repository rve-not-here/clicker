#include "settings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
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
    settings.limit = qMax(0, object.value("limit").toInt(settings.limit));
    settings.fixedPosition = object.value("fixedPosition").toBool(settings.fixedPosition);
    settings.x = object.value("x").toInt(settings.x);
    settings.y = object.value("y").toInt(settings.y);

    const QJsonObject hotkey = object.value("hotkey").toObject();
    settings.hotkeyMods = static_cast<unsigned>(hotkey.value("mods").toInt());
    settings.hotkeyKey = hotkey.value("key").toString();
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
    object.insert("fixedPosition", fixedPosition);
    object.insert("x", x);
    object.insert("y", y);
    QJsonObject hotkeyObject;
    hotkeyObject.insert("mods", static_cast<int>(hotkeyMods));
    hotkeyObject.insert("key", hotkeyKey);
    object.insert("hotkey", hotkeyObject);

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
