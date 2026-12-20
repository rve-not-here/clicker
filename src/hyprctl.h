#pragma once

#include <QByteArray>
#include <QProcess>
#include <QString>
#include <QStringList>

namespace Hyprctl {

inline bool run(const QString &executable, const QStringList &arguments,
                QByteArray *output = nullptr, QString *error = nullptr,
                int startTimeoutMs = 1000, int finishTimeoutMs = 2000,
                int killTimeoutMs = 200) {
    QProcess process;
    process.start(executable, arguments);
    if (!process.waitForStarted(startTimeoutMs)) {
        if (error)
            *error = QStringLiteral("hyprctl is not available.");
        return false;
    }
    if (!process.waitForFinished(finishTimeoutMs)) {
        process.kill();
        process.waitForFinished(killTimeoutMs);
        if (error)
            *error = QStringLiteral("hyprctl timed out.");
        return false;
    }
    if (output)
        *output = process.readAllStandardOutput();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        if (error) {
            const QString text = QString::fromUtf8(process.readAllStandardError()).trimmed();
            *error = text.isEmpty() ? QStringLiteral("hyprctl failed.") : text;
        }
        return false;
    }
    return true;
}

} // namespace Hyprctl
