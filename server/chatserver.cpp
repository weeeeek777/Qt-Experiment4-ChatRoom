#include "chatserver.h"

#include "chatprotocol.h"
#include "clientsession.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonObject>
#include <QMutexLocker>
#include <QTcpServer>
#include <QTcpSocket>

// 重写 incomingConnection：不创建主线程的 QTcpSocket，而是把原生描述符直接交给线程池。
class ChatTcpServer : public QTcpServer
{
public:
    explicit ChatTcpServer(ChatServer *owner)
        : m_owner(owner)
    {
    }

protected:
    void incomingConnection(qintptr socketDescriptor) override
    {
        m_owner->handleIncoming(socketDescriptor);
    }

private:
    ChatServer *m_owner;
};

ChatServer::ChatServer(QObject *parent)
    : QObject(parent)
{
    m_pool.setMaxThreadCount(32);
    m_pool.setExpiryTimeout(30000);
}

ChatServer::~ChatServer()
{
    if (m_running || m_server != nullptr || !m_sessions.isEmpty())
        stop();
    m_pool.waitForDone(3000);
    if (m_logFile.isOpen())
        m_logFile.close();
}

quint16 ChatServer::port() const
{
    return m_server ? m_server->serverPort() : 0;
}

void ChatServer::setMaxThreadCount(int count)
{
    m_pool.setMaxThreadCount(qBound(1, count, 128));
}

void ChatServer::setLogFilePath(const QString &path)
{
    if (m_logFile.isOpen())
        m_logFile.close();
    if (path.isEmpty())
        return;
    QDir().mkpath(QFileInfo(path).absolutePath());
    m_logFile.setFileName(path);
    if (!m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        emit logLine(QStringLiteral("[WARN] 无法写入日志文件：%1").arg(path));
    }
}

void ChatServer::appendLog(const QString &level, const QString &text)
{
    const QString line = QStringLiteral("[%1] [%2] %3")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")),
                                  level, text);
    m_logHistory.append(line);
    if (m_logHistory.size() > 2000)
        m_logHistory.removeFirst();
    if (m_logFile.isOpen()) {
        m_logFile.write(line.toUtf8());
        m_logFile.write("\n");
        m_logFile.flush();
    }
    emit logLine(line);
}

bool ChatServer::start(quint16 port, QString *errorOut)
{
    if (m_running)
        return true;
    if (m_server != nullptr) {
        m_server->close();
        delete m_server;
        m_server = nullptr;
    }
    auto *tcp = new ChatTcpServer(this);
    if (!tcp->listen(QHostAddress::AnyIPv4, port)) {
        const QString error = QStringLiteral("无法监听端口 %1：%2").arg(port).arg(tcp->errorString());
        appendLog(QStringLiteral("ERROR"), error);
        if (errorOut)
            *errorOut = error;
        delete tcp;
        return false;
    }
    m_server = tcp;
    m_running = true;
    appendLog(QStringLiteral("INFO"),
              QStringLiteral("服务器已启动，监听 0.0.0.0:%1（线程池最多 %2 个连接线程）")
                  .arg(m_server->serverPort())
                  .arg(m_pool.maxThreadCount()));
    emit runningChanged(true);
    return true;
}

void ChatServer::stop()
{
    if (m_server != nullptr) {
        m_server->close();
        delete m_server;
        m_server = nullptr;
    }
    const bool wasRunning = m_running;
    m_running = false;

    const QList<ClientSession *> sessions = m_sessions.values();
    for (ClientSession *session : sessions) {
        if (session->isLoggedIn()) {
            session->enqueueFrame(
                ChatProtocol::makeShutdown(QStringLiteral("服务器已停止，连接已断开")));
        }
    }
    for (ClientSession *session : sessions)
        session->requestStop(QStringLiteral("服务器停止"));

    bool finished = m_pool.waitForDone(3000);
    if (!finished) {
        // 工作线程里的阻塞调用都有超时上限，这里再等一次确保不会在析构后访问会话对象
        appendLog(QStringLiteral("WARN"), QStringLiteral("等待工作线程退出超过 3 秒，继续等待全部结束"));
        finished = m_pool.waitForDone();
    }
    for (ClientSession *session : sessions)
        session->deleteLater();
    m_sessions.clear();
    m_users.clear();
    m_userIds.clear();

    if (wasRunning || !sessions.isEmpty()) {
        appendLog(QStringLiteral("INFO"),
                  QStringLiteral("服务器已停止，断开 %1 个客户端连接，线程池清空=%2")
                      .arg(sessions.size())
                      .arg(finished ? QStringLiteral("是") : QStringLiteral("否")));
    }
    emit runningChanged(false);
    emit userCountChanged(0);
    emit sessionCountChanged(0);
}

void ChatServer::handleIncoming(qintptr socketDescriptor)
{
    if (!m_running) {
        // 极端竞态：监听套接字刚关闭时仍有描述符进来，直接关闭
        QTcpSocket socket;
        socket.setSocketDescriptor(socketDescriptor);
        socket.abort();
        return;
    }
    const qint64 id = ++m_nextId;
    auto *session = new ClientSession(id, socketDescriptor, this);
    connect(session, &ClientSession::loginRequested, this, &ChatServer::onLoginRequested,
            Qt::QueuedConnection);
    connect(session, &ClientSession::messageRequested, this, &ChatServer::onMessageRequested,
            Qt::QueuedConnection);
    connect(session, &ClientSession::privateRequested, this, &ChatServer::onPrivateRequested,
            Qt::QueuedConnection);
    connect(session, &ClientSession::logoutRequested, this, &ChatServer::onLogoutRequested,
            Qt::QueuedConnection);
    connect(session, &ClientSession::protocolError, this, &ChatServer::onProtocolError,
            Qt::QueuedConnection);
    connect(session, &ClientSession::disconnected, this, &ChatServer::onDisconnected,
            Qt::QueuedConnection);
    m_sessions.insert(id, session);
    appendLog(QStringLiteral("INFO"),
              QStringLiteral("新连接 #%1 已接入线程池（活动线程 %2/%3）")
                  .arg(id)
                  .arg(m_pool.activeThreadCount())
                  .arg(m_pool.maxThreadCount()));
    emit sessionCountChanged(m_sessions.size());
    m_pool.start(session);
}

ClientSession *ChatServer::sessionFor(const QString &nickname) const
{
    const qint64 id = m_userIds.value(nickname, -1);
    if (id < 0)
        return nullptr;
    ClientSession *session = m_sessions.value(id, nullptr);
    return (session && session->username() == nickname) ? session : nullptr;
}

void ChatServer::sendError(ClientSession *session, const QString &text)
{
    if (session != nullptr)
        session->enqueueFrame(ChatProtocol::makeError(text));
}

void ChatServer::broadcast(const QJsonObject &object, qint64 exceptId)
{
    if (object.isEmpty())
        return;
    for (const QString &name : m_users) {
        const qint64 id = m_userIds.value(name, -1);
        if (id < 0 || id == exceptId)
            continue;
        if (ClientSession *session = m_sessions.value(id, nullptr))
            session->enqueueFrame(object);
    }
}

void ChatServer::rejectLogin(ClientSession *session, const QString &reason)
{
    const qint64 id = session ? session->id() : -1;
    appendLog(QStringLiteral("WARN"), QStringLiteral("连接 #%1 登录被拒绝：%2").arg(id).arg(reason));
    if (session) {
        session->enqueueFrame(ChatProtocol::makeLoginError(reason));
        session->requestStop(QStringLiteral("登录被拒绝"));
    }
}

void ChatServer::onLoginRequested(qint64 id, const QString &nickname)
{
    ClientSession *session = m_sessions.value(id, nullptr);
    if (session == nullptr)
        return;
    if (session->isLoggedIn())
        return; // 重复登录帧直接忽略，权限不升级也不覆盖

    QString reason = ChatProtocol::validateNickname(nickname);
    const QString name = nickname.trimmed();
    if (reason.isEmpty() && m_userIds.contains(name))
        reason = QStringLiteral("昵称“%1”已被使用，请更换一个").arg(name);
    if (!reason.isEmpty()) {
        rejectLogin(session, reason);
        return;
    }

    session->setUsername(name);
    m_users.append(name);
    m_userIds.insert(name, id);
    appendLog(QStringLiteral("INFO"),
              QStringLiteral("用户 %1 登录成功（连接 #%2），当前在线 %3 人：%4")
                  .arg(name).arg(id).arg(m_users.size()).arg(m_users.join(QStringLiteral("、"))));

    session->enqueueFrame(ChatProtocol::makeLoginOk(name, m_users));
    broadcast(ChatProtocol::makeUserList(m_users));
    broadcast(ChatProtocol::makeUserJoined(name), id);
    broadcast(ChatProtocol::makeSystem(QStringLiteral("%1 加入聊天室").arg(name),
                                       ChatProtocol::timeText()));
    emit userCountChanged(m_users.size());
}

void ChatServer::onMessageRequested(qint64 id, const QString &text)
{
    ClientSession *session = m_sessions.value(id, nullptr);
    if (session == nullptr)
        return;
    if (!session->isLoggedIn()) {
        sendError(session, QStringLiteral("请先登录再发送消息"));
        appendLog(QStringLiteral("WARN"), QStringLiteral("连接 #%1 未登录就发送消息，已忽略").arg(id));
        return;
    }
    QString error = ChatProtocol::validateMessage(text);
    if (!error.isEmpty()) {
        sendError(session, error);
        appendLog(QStringLiteral("WARN"),
                  QStringLiteral("用户 %1 的消息被拒绝：%2").arg(session->username(), error));
        return;
    }
    const QString body = text.trimmed();
    const QString sender = session->username();
    // 发送者由服务器根据会话身份填写，不信任客户端自报的 sender
    const QJsonObject frame = ChatProtocol::makeBroadcast(sender, body, ChatProtocol::timeText());
    broadcast(frame);
    QString preview = body;
    preview.replace(QLatin1Char('\n'), QLatin1Char(' '));
    if (preview.size() > 80)
        preview = preview.left(80) + QStringLiteral("…");
    appendLog(QStringLiteral("INFO"),
              QStringLiteral("广播 %1 → %2 个客户端：%3")
                  .arg(sender).arg(m_users.size()).arg(preview));
}

void ChatServer::onPrivateRequested(qint64 id, const QString &to, const QString &text)
{
    ClientSession *session = m_sessions.value(id, nullptr);
    if (session == nullptr)
        return;
    if (!session->isLoggedIn()) {
        sendError(session, QStringLiteral("请先登录再发送消息"));
        appendLog(QStringLiteral("WARN"), QStringLiteral("连接 #%1 未登录就发送私聊，已忽略").arg(id));
        return;
    }
    const QString sender = session->username();
    const QString target = to.trimmed();

    QString error = ChatProtocol::validateMessage(text);
    if (!error.isEmpty()) {
        sendError(session, error);
        appendLog(QStringLiteral("WARN"),
                  QStringLiteral("用户 %1 的私聊消息被拒绝：%2").arg(sender, error));
        return;
    }
    if (target.isEmpty()) {
        sendError(session, QStringLiteral("私聊目标不能为空"));
        return;
    }
    if (target == sender) {
        sendError(session, QStringLiteral("不能给自己发送私聊"));
        appendLog(QStringLiteral("WARN"), QStringLiteral("用户 %1 试图给自己发私聊，已拒绝").arg(sender));
        return;
    }
    ClientSession *receiver = sessionFor(target);
    if (receiver == nullptr) {
        sendError(session, QStringLiteral("用户“%1”不在线，私聊未发送").arg(target));
        appendLog(QStringLiteral("WARN"),
                  QStringLiteral("私聊 %1 → %2 失败：目标不在线").arg(sender, target));
        return;
    }
    const QString body = text.trimmed();
    const QJsonObject frame =
        ChatProtocol::makePrivateMessage(sender, target, body, ChatProtocol::timeText());
    receiver->enqueueFrame(frame);
    session->enqueueFrame(frame); // 发送者回显一份，确认已送达服务器
    QString preview = body;
    preview.replace(QLatin1Char('\n'), QLatin1Char(' '));
    if (preview.size() > 80)
        preview = preview.left(80) + QStringLiteral("…");
    appendLog(QStringLiteral("INFO"),
              QStringLiteral("私聊 %1 → %2：%3").arg(sender, target, preview));
}

void ChatServer::onLogoutRequested(qint64 id)
{
    ClientSession *session = m_sessions.value(id, nullptr);
    if (session != nullptr)
        appendLog(QStringLiteral("INFO"),
                  QStringLiteral("用户 %1 请求退出聊天室").arg(session->username()));
}

void ChatServer::onProtocolError(qint64 id, const QString &reason)
{
    appendLog(QStringLiteral("WARN"), QStringLiteral("连接 #%1 协议错误：%2，已断开").arg(id).arg(reason));
}

void ChatServer::onDisconnected(qint64 id, const QString &reason)
{
    ClientSession *session = m_sessions.take(id);
    if (session == nullptr)
        return;
    const QString username = session->username();
    if (!username.isEmpty()) {
        m_users.removeAll(username);
        m_userIds.remove(username);
        appendLog(QStringLiteral("INFO"),
                  QStringLiteral("用户 %1 下线（%2），剩余在线 %3 人")
                      .arg(username, reason).arg(m_users.size()));
        broadcast(ChatProtocol::makeUserLeft(username));
        broadcast(ChatProtocol::makeUserList(m_users));
        broadcast(ChatProtocol::makeSystem(QStringLiteral("%1 离开聊天室").arg(username),
                                           ChatProtocol::timeText()));
        emit userCountChanged(m_users.size());
    } else {
        appendLog(QStringLiteral("INFO"),
                  QStringLiteral("连接 #%1 断开（%2），该连接尚未登录").arg(id).arg(reason));
    }
    emit sessionCountChanged(m_sessions.size());
    session->deleteLater();
}
