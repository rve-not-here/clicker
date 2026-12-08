#include "localipc.h"

#include <QFileInfo>
#include <QLockFile>
#include <QLocalSocket>
#include <QJsonDocument>
#include <QJsonObject>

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

bool LocalIpcClient::sendCommand(const QString &name, const QString &command,
                                 QByteArray *reply, QString *error) {
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (name.isEmpty())
        return fail(QStringLiteral("The Clicker runtime socket path is unavailable"));

    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(400))
        return fail(socket.errorString());

    const QByteArray payload = command.toUtf8() + '\n';
    if (socket.write(payload) != payload.size() || !socket.waitForBytesWritten(400))
        return fail(socket.errorString());

    QByteArray response;
    while (!response.contains('\n')) {
        if (!socket.waitForReadyRead(800))
            return fail(QStringLiteral("The Clicker instance did not acknowledge the command"));
        response += socket.readAll();
    }
    response = response.left(response.indexOf('\n')).trimmed();
    if (response.isEmpty())
        return fail(QStringLiteral("The Clicker instance returned an empty response"));
    if (command == QStringLiteral("status")) {
        if (!validStatusReply(response))
            return fail(QStringLiteral("The Clicker instance returned invalid status JSON"));
    } else if (response != QByteArrayLiteral("ok")) {
        return fail(QStringLiteral("The Clicker instance rejected the command"));
    }
    if (reply)
        *reply = response;
    return true;
}

bool LocalIpcClient::validStatusReply(const QByteArray &reply) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(reply, &parseError);
    return parseError.error == QJsonParseError::NoError && document.isObject() &&
           document.object().value(QStringLiteral("running")).toBool();
}

bool takeIpcCommand(QByteArray &buffer, const QByteArray &chunk, QString *command) {
    buffer += chunk;
    const qsizetype newline = buffer.indexOf('\n');
    if (newline < 0)
        return false;
    if (command)
        *command = QString::fromUtf8(buffer.left(newline)).trimmed();
    buffer.clear();
    return true;
}
