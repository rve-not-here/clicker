#include "localipc.h"

#include <QFileInfo>
#include <QLockFile>
#include <QLocalSocket>

LocalIpcServer::LocalIpcServer(const QString &name) : m_name(name) {}

bool LocalIpcServer::listen(QString *error) {
    if (m_name.isEmpty()) {
        if (error)
            *error = QStringLiteral("The Clicker runtime socket path is unavailable");
        return false;
    }

    // Serialize stale-path cleanup and bind between simultaneous launches.
    // The lock is released after listen succeeds; the socket itself then
    // arbitrates later launches.
    QLockFile startupLock(m_name + QStringLiteral(".lock"));
    startupLock.setStaleLockTime(0);
    if (!startupLock.tryLock(1000)) {
        if (error)
            *error = QStringLiteral("Could not acquire the Clicker startup lock: %1")
                         .arg(startupLock.error());
        return false;
    }

    m_server.setSocketOptions(QLocalServer::UserAccessOption);

    // Never let listen() encounter an existing live socket path: some Qt
    // platform implementations may clean up a stale endpoint while binding.
    if (QFileInfo::exists(m_name)) {
        QLocalSocket probe;
        probe.connectToServer(m_name);
        if (probe.waitForConnected(250)) {
            if (error)
                *error = QStringLiteral("A Clicker instance is already listening at %1").arg(m_name);
            return false;
        }
        QLocalServer::removeServer(m_name);
    }

    if (m_server.listen(m_name))
        return true;

    const QString firstError = m_server.errorString();
    if (m_server.serverError() != QAbstractSocket::AddressInUseError) {
        if (error)
            *error = QStringLiteral("Could not listen on %1: %2").arg(m_name, firstError);
        return false;
    }

    QLocalSocket probe;
    probe.connectToServer(m_name);
    if (probe.waitForConnected(250)) {
        if (error)
            *error = QStringLiteral("A Clicker instance is already listening at %1").arg(m_name);
        return false;
    }

    // AddressInUse with an unconnectable path is stale. Recheck immediately
    // before removal in case another instance became live after the first
    // probe.
    QLocalSocket retryProbe;
    retryProbe.connectToServer(m_name);
    if (retryProbe.waitForConnected(250)) {
        if (error)
            *error = QStringLiteral("A Clicker instance is already listening at %1").arg(m_name);
        return false;
    }
    QLocalServer::removeServer(m_name);
    if (m_server.listen(m_name))
        return true;

    if (error)
        *error = QStringLiteral("Could not listen on %1: %2 (initial error: %3)")
                     .arg(m_name, m_server.errorString(), firstError);
    return false;
}
