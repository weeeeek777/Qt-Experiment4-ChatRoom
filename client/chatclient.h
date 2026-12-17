#pragma once

#include <QAbstractSocket>
#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QStringList>

class QTcpSocket;
class QTimer;

// 客户端网络核心：非阻塞 QTcpSocket，所有读写都由事件循环驱动，界面线程不会卡死。
class ChatClient : public QObject
{
    Q_OBJECT
public:
    enum class State {
        Disconnected,
        Connecting,
        LoggingIn,
        LoggedIn,
    };
    Q_ENUM(State)

    explicit ChatClient(QObject *parent = nullptr);
    ~ChatClient() override;

    State state() const { return m_state; }
    QString username() const { return m_username; }
    QStringList users() const { return m_users; }
    QString pendingNickname() const { return m_pendingNickname; }

    // 返回 false 表示参数不合法，原因写入 errorOut；真正的连接结果通过信号通知。
    bool connectToServer(const QString &host, quint16 port, const QString &nickname,
                         QString *errorOut = nullptr);
    bool sendMessage(const QString &text);
    bool sendPrivateMessage(const QString &to, const QString &text);
    void disconnectFromServer();

    void setTimeoutMs(int ms) { m_timeoutMs = qMax(100, ms); }
    int timeoutMs() const { return m_timeoutMs; }

signals:
    void stateChanged(ChatClient::State state);
    void loginSucceeded(const QString &username);
    void loginFailed(const QString &reason);
    void connectionFailed(const QString &reason);
    void disconnectedFromServer(const QString &reason);
    void messageReceived(const QString &sender, const QString &text, const QString &time);
    void privateMessageReceived(const QString &sender, const QString &to, const QString &text,
                                const QString &time);
    void userListChanged(const QStringList &users);
    void userJoined(const QString &username);
    void userLeft(const QString &username);
    void systemMessage(const QString &text, const QString &time);
    void errorReceived(const QString &text);

private slots:
    void onSocketConnected();
    void onReadyRead();
    void onSocketDisconnected();
    void onSocketError(QAbstractSocket::SocketError socketError);
    void onTimeout();

private:
    void setState(State state);
    void handleFrame(const QJsonObject &object);
    void handleProtocolFailure(const QString &reason);
    void clearSession();

    QTcpSocket *m_socket = nullptr;
    QTimer *m_timeout = nullptr;
    int m_timeoutMs = 5000;
    State m_state = State::Disconnected;
    QByteArray m_buffer;
    QString m_pendingNickname;
    QString m_username;
    QStringList m_users;
    QString m_shutdownText;
    bool m_shutdownReceived = false;
    bool m_ignoreSocketSignals = false;
};
