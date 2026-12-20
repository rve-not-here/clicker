#pragma once

#include "hotkey.h"

#include <QList>
#include <QMap>
#include <QJsonObject>
#include <QString>

// Everything the app remembers between runs, stored as one small JSON file.
// A missing or damaged file simply falls back to the defaults.
struct Settings {
    int interval = 100;
    int jitter = 0;
    QString button = "left";
    bool doubleClick = false;
    int limit = 0;
    int delay = 0; // seconds to wait before clicking starts
    bool fixedPosition = false;
    int x = 0;
    int y = 0;
    QString clickTarget = "any"; // "any" or "sober"
    QList<Hotkey::Key> hotkeys = {{QStringLiteral("F9")}};
    QList<Hotkey::Key> autoKeys;
    int keyInterval = 200; // milliseconds between Auto Key presses
    Hotkey::Key startStop{QStringLiteral("F11")};
    bool startStopEnabled = true;
    Hotkey::Key emergencyStop{QStringLiteral("F12")};
    bool emergencyStopEnabled = true;
    QString activeProfile = QStringLiteral("Default");
    QMap<QString, QJsonObject> profiles;

    static QString defaultPath();
    static Settings load(const QString &path);
    static Settings fromJson(const QJsonObject &object);
    QJsonObject toJson() const;
    bool save(const QString &path, QString *error = nullptr) const;
};
