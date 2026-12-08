#pragma once

#include <QLocalServer>
#include <QByteArray>
#include <QString>

// Owns the per-user local control endpoint and safely recovers stale sockets.
class LocalIpcServer {
public:
    explicit LocalIpcServer(const QString &name);

    bool listen(QString *error = nullptr);
    bool isListening() const { return m_server.isListening(); }
    QLocalServer::SocketOptions socketOptions() const { return m_server.socketOptions(); }
    QLocalServer *server() { return &m_server; }

private:
    QString m_name;
    QLocalServer m_server;
};

// Sends one newline-delimited command and requires an acknowledgement from
// the listening instance. Status replies are validated by the caller.
class LocalIpcClient {
public:
    static bool sendCommand(const QString &name, const QString &command,
                            QByteArray *reply = nullptr, QString *error = nullptr);
    static bool validStatusReply(const QByteArray &reply);
};

// Appends a stream chunk and extracts one complete newline-terminated
// command. Returns false until a full frame is available.
bool takeIpcCommand(QByteArray &buffer, const QByteArray &chunk, QString *command);
