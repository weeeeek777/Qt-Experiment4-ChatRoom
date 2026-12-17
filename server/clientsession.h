#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QMutex>
#include <QObject>
#include <QQueue>
#include <QRunnable>
#include <QString>
#include <atomic>

class QTcpSocket;

// 一个客户端连接对应一个 ClientSession。
// 它既是 QObject（用来发信号给主线程的 ChatServer），又是 QRunnable（在线程池里阻塞收发）。
// QTcpSocket 只在 run() 所在的线程池线程里创建和使用，绝不跨线程直接调用。
class ClientSession : public QObject, public QRunnable
{
    Q_OBJECT
public:
    ClientSession(qint64 id, qintptr socketDescriptor, QObject *parent = nullptr);
    ~ClientSession() override;

    void run() override;

    qint64 id() const { return m_id; }

    // 线程安全：主线程把要发送的帧放进队列，工作线程在循环里取走写出
    void enqueueFrame(const QJsonObject &object);

    // 线程安全：请求结束会话。工作线程会先写完队列里的帧再断开
    void requestStop(const QString &reason);
    bool isStopRequested() const { return m_stop.load(); }

    // 只在主线程调用
    void setUsername(const QString &username) { m_username = username; }
    QString username() const { return m_username; }
    bool isLoggedIn() const { return !m_username.isEmpty(); }

signals:
    void loginRequested(qint64 sessionId, const QString &nickname);
    void messageRequested(qint64 sessionId, const QString &text);
    void privateRequested(qint64 sessionId, const QString &to, const QString &text);
    void logoutRequested(qint64 sessionId);
    void protocolError(qint64 sessionId, const QString &reason);
    void disconnected(qint64 sessionId, const QString &reason);

private:
    void writePending(QTcpSocket *socket);
    void handleLine(const QByteArray &line);
    void failProtocol(const QString &reason);

    qint64 m_id;
    qintptr m_socketDescriptor;
    QByteArray m_buffer;
    bool m_loginSent = false;

    mutable QMutex m_outMutex;
    QQueue<QByteArray> m_outQueue;
    QString m_stopReason;
    std::atomic<bool> m_stop{false};

    QString m_username; // 只由主线程读写
};
