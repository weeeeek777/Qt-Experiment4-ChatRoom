#pragma once

#include <QFile>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QThreadPool>

class ClientSession;
class QTcpServer;
class QJsonObject;

// 聊天室服务器核心：运行在主线程。
// 主线程只做三件事：accept 新连接、维护在线用户表、把消息交给各会话的发送队列。
// 真正的阻塞 socket 读写和 JSON 解析都跑在 QThreadPool 的工作线程里。
class ChatServer : public QObject
{
    Q_OBJECT
public:
    explicit ChatServer(QObject *parent = nullptr);
    ~ChatServer() override;

    bool start(quint16 port, QString *errorOut = nullptr);
    void stop();

    bool isRunning() const { return m_running; }
    quint16 port() const;
    int userCount() const { return m_users.size(); }
    int sessionCount() const { return m_sessions.size(); }
    QStringList users() const { return m_users; }
    int activeThreadCount() const { return m_pool.activeThreadCount(); }
    int maxThreadCount() const { return m_pool.maxThreadCount(); }
    void setMaxThreadCount(int count);

    void setLogFilePath(const QString &path);
    QStringList logHistory() const { return m_logHistory; }

signals:
    void logLine(const QString &line);
    void runningChanged(bool running);
    void userCountChanged(int count);
    void sessionCountChanged(int count);

private slots:
    void handleIncoming(qintptr socketDescriptor);
    void onLoginRequested(qint64 id, const QString &nickname);
    void onMessageRequested(qint64 id, const QString &text);
    void onPrivateRequested(qint64 id, const QString &to, const QString &text);
    void onLogoutRequested(qint64 id);
    void onProtocolError(qint64 id, const QString &reason);
    void onDisconnected(qint64 id, const QString &reason);

private:
    friend class ChatTcpServer;
    void appendLog(const QString &level, const QString &text);
    void sendError(ClientSession *session, const QString &text);
    void broadcast(const QJsonObject &object, qint64 exceptId = -1);
    ClientSession *sessionFor(const QString &nickname) const;
    void rejectLogin(ClientSession *session, const QString &reason);

    QTcpServer *m_server = nullptr;
    QThreadPool m_pool;
    QHash<qint64, ClientSession *> m_sessions;
    QStringList m_users;                 // 按加入顺序保存，保证所有客户端看到的列表一致
    QHash<QString, qint64> m_userIds;
    qint64 m_nextId = 0;
    bool m_running = false;

    QFile m_logFile;
    QStringList m_logHistory;
};
