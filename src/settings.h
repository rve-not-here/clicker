#pragma once

#include <QString>

// Everything the app remembers between runs, stored as one small JSON file.
// A missing or damaged file simply falls back to the defaults.
struct Settings {
    int interval = 100;
    int jitter = 0;
    QString button = "left";
    bool doubleClick = false;
    int limit = 0;
    bool fixedPosition = false;
    int x = 0;
    int y = 0;
    unsigned hotkeyMods = 0;
    QString hotkeyKey;

    static QString defaultPath();
    static Settings load(const QString &path);
    bool save(const QString &path, QString *error = nullptr) const;
};
