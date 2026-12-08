#pragma once

#include <QLocalServer>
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
