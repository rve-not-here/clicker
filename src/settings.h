#pragma once

#include "hotkey.h"

#include <QList>
#include <QMap>
#include <QJsonObject>
#include <QString>

// One step of a click sequence. Exactly one of the fields matters, depending
// on `type`: "click" uses button (and an optional position), "key" uses key,
// and "wait" uses waitMs.
struct SequenceStep {
    QString type = QStringLiteral("click");
    QString button = QStringLiteral("left");
    QString key;
    int waitMs = 100;
    int x = 0;
    int y = 0;
    bool hasPosition = false;
};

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
    QList<SequenceStep> sequence;
    int sequenceRepeat = 0; // whole-sequence repetitions; 0 means forever
    bool feedbackSound = false; // app-wide, not per profile
    bool feedbackNotify = false; // app-wide, not per profile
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
