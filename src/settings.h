#pragma once

#include "hotkey.h"

#include <QList>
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
    QList<Hotkey::Key> hotkeys = {{Hotkey::Super | Hotkey::Shift, QStringLiteral("F9")}};

    static QString defaultPath();
    static Settings load(const QString &path);
    bool save(const QString &path, QString *error = nullptr) const;
};
