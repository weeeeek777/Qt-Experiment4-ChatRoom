#include "chatclient.h"

#include "chatprotocol.h"

#include <QAbstractSocket>
#include <QJsonValue>
#include <QTcpSocket>
#include <QTimer>

namespace {
// 把 Qt 的英文 socket 错误翻译成更适合直接展示给用户的中文提示
QString socketErrorText(QAbstractSocket::SocketError error, const QString &fallback)
{
    switch (error) {
    case QAbstractSocket::ConnectionRefusedError:
        return QStringLiteral("服务器拒绝连接（服务器可能未启动或端口填写错误）");
    case QAbstractSocket::HostNotFoundError:
        return QStringLiteral("找不到服务器地址，请检查 IP 地址或主机名");
    case QAbstractSocket::RemoteHostClosedError:
        return QStringLiteral("服务器主动关闭了连接");
    case QAbstractSocket::SocketTimeoutError:
        return QStringLiteral("网络连接超时");
    case QAbstractSocket::NetworkError:
        return QStringLiteral("网络不可用，请检查网络连接");
    default:
        break;
    }
    return fallback.isEmpty() ? QStringLiteral("未知网络错误") : fallback;
}
} // namespace

ChatClient::ChatClient(QObject *parent)
    : QObject(parent)
{
    m_socket = new QTcpSocket(this);
    m_timeout = new QTimer(this);
    m_timeout->setSingleShot(true);

    connect(m_socket, &QTcpSocket::connected, this, &ChatClient::onSocketConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ChatClient::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ChatClient::onSocketDisconnected);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &ChatClient::onSocketError);
    connect(m_timeout, &QTimer::timeout, this, &ChatClient::onTimeout);
}

ChatClient::~ChatClient()
{
    m_timeout->stop();
    m_ignoreSocketSignals = true;
    m_socket->abort();
}

void ChatClient::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged(state);
}

void ChatClient::clearSession()
{
    m_buffer.clear();
    m_users.clear();
    m_username.clear();
    m_pendingNickname.clear();
    m_shutdownText.clear();
    m_shutdownReceived = false;
}

bool ChatClient::connectToServer(const QString &host, quint16 port, const QString &nickname,
                                 QString *errorOut)
{
    const QString hostTrimmed = host.trimmed();
    if (hostTrimmed.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("服务器 IP 地址不能为空");
        return false;
    }
    if (port == 0) {
        if (errorOut)
            *errorOut = QStringLiteral("服务器端口必须大于 0");
        return false;
    }
    const QString nicknameError = ChatProtocol::validateNickname(nickname);
    if (!nicknameError.isEmpty()) {
        if (errorOut)
            *errorOut = nicknameError;
        return false;
    }

    // 清理上一次可能残留的连接（不触发对外信号）
    m_ignoreSocketSignals = true;
    m_timeout->stop();
    m_socket->abort();
    m_ignoreSocketSignals = false;

    clearSession();
    m_pendingNickname = nickname.trimmed();
    setState(State::Connecting);
    m_timeout->start(m_timeoutMs);
    m_socket->connectToHost(hostTrimmed, port);
    return true;
}

void ChatClient::disconnectFromServer()
{
    m_timeout->stop();
    const bool wasLoggedIn = (m_state == State::LoggedIn);
    if (m_state == State::LoggedIn && m_socket->state() == QAbstractSocket::ConnectedState) {
        m_socket->write(ChatProtocol::encode(ChatProtocol::makeLogout()));
        m_socket->flush();
    }
    // 先改状态再断开，保证 onSocketDisconnected 不会把主动退出当成异常掉线。
    setState(State::Disconnected);
    clearSession();
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        m_socket->disconnectFromHost();
    } else if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
    Q_UNUSED(wasLoggedIn);
}

void ChatClient::onSocketConnected()
{
    if (m_state != State::Connecting)
        return;
    setState(State::LoggingIn);
    m_timeout->start(m_timeoutMs);
    m_socket->write(ChatProtocol::encode(ChatProtocol::makeLogin(m_pendingNickname)));
    m_socket->flush();
}

void ChatClient::onReadyRead()
{
    if (m_state == State::Disconnected)
        return;
    m_buffer.append(m_socket->readAll());

    while (true) {
        const int newline = m_buffer.indexOf('\n');
        if (newline < 0) {
            if (m_buffer.size() > ChatProtocol::kMaxLineBytes) {
                handleProtocolFailure(QStringLiteral("服务器返回的数据过长，已断开连接"));
            }
            return;
        }
        if (newline > ChatProtocol::kMaxLineBytes) {
            handleProtocolFailure(QStringLiteral("服务器返回的数据过长，已断开连接"));
            return;
        }
        const QByteArray line = m_buffer.left(newline).trimmed();
        m_buffer.remove(0, newline + 1);
        if (line.isEmpty())
            continue;

        QJsonObject object;
        QString error;
        if (!ChatProtocol::parseLine(line, &object, &error)) {
            handleProtocolFailure(QStringLiteral("服务器协议错误：%1").arg(error));
            return;
        }
        handleFrame(object);
        if (m_state == State::Disconnected)
            return;
    }
}

void ChatClient::handleFrame(const QJsonObject &object)
{
    const QString type = object.value(QStringLiteral("type")).toString();

    if (type == QLatin1String("login_ok")) {
        if (m_state != State::LoggingIn)
            return;
        m_timeout->stop();
        const QString name = object.value(QStringLiteral("username")).toString().trimmed();
        m_username = name.isEmpty() ? m_pendingNickname : name;
        m_pendingNickname.clear();
        m_users = ChatProtocol::usersFromJson(object);
        setState(State::LoggedIn);
        emit loginSucceeded(m_username);
        emit userListChanged(m_users);
        return;
    }
    if (type == QLatin1String("login_error")) {
        if (m_state != State::LoggingIn)
            return;
        m_timeout->stop();
        const QString reason = object.value(QStringLiteral("reason")).toString();
        setState(State::Disconnected);
        clearSession();
        m_socket->disconnectFromHost();
        emit loginFailed(reason.isEmpty() ? QStringLiteral("登录失败") : reason);
        return;
    }
    if (type == QLatin1String("userlist")) {
        if (m_state != State::LoggedIn)
            return;
        m_users = ChatProtocol::usersFromJson(object);
        emit userListChanged(m_users);
        return;
    }
    if (type == QLatin1String("user_joined")) {
        if (m_state == State::LoggedIn)
            emit userJoined(object.value(QStringLiteral("username")).toString());
        return;
    }
    if (type == QLatin1String("user_left")) {
        if (m_state == State::LoggedIn)
            emit userLeft(object.value(QStringLiteral("username")).toString());
        return;
    }
    if (type == QLatin1String("message")) {
        if (m_state != State::LoggedIn)
            return;
        emit messageReceived(object.value(QStringLiteral("sender")).toString(),
                             object.value(QStringLiteral("text")).toString(),
                             object.value(QStringLiteral("time")).toString());
        return;
    }
    if (type == QLatin1String("private")) {
        if (m_state != State::LoggedIn)
            return;
        emit privateMessageReceived(object.value(QStringLiteral("sender")).toString(),
                                    object.value(QStringLiteral("to")).toString(),
                                    object.value(QStringLiteral("text")).toString(),
                                    object.value(QStringLiteral("time")).toString());
        return;
    }
    if (type == QLatin1String("system")) {
        if (m_state == State::LoggedIn) {
            emit systemMessage(object.value(QStringLiteral("text")).toString(),
                               object.value(QStringLiteral("time")).toString());
        }
        return;
    }
    if (type == QLatin1String("error")) {
        emit errorReceived(object.value(QStringLiteral("text")).toString());
        return;
    }
    if (type == QLatin1String("shutdown")) {
        m_shutdownReceived = true;
        m_shutdownText = object.value(QStringLiteral("text")).toString();
        if (m_state == State::LoggedIn) {
            emit systemMessage(m_shutdownText.isEmpty() ? QStringLiteral("服务器已停止")
                                                        : m_shutdownText,
                               ChatProtocol::timeText());
        }
        return;
    }
    // 未知类型直接忽略，保持向前兼容
}

void ChatClient::handleProtocolFailure(const QString &reason)
{
    const State oldState = m_state;
    if (oldState == State::Disconnected)
        return;
    m_timeout->stop();
    setState(State::Disconnected);
    clearSession();
    m_ignoreSocketSignals = true;
    m_socket->abort();
    m_ignoreSocketSignals = false;
    if (oldState == State::LoggingIn)
        emit loginFailed(reason);
    else if (oldState == State::LoggedIn)
        emit disconnectedFromServer(reason);
    else
        emit connectionFailed(reason);
}

void ChatClient::onSocketDisconnected()
{
    if (m_ignoreSocketSignals)
        return;
    const State oldState = m_state;
    if (oldState == State::Disconnected)
        return;

    m_timeout->stop();
    QString reason;
    if (oldState == State::LoggingIn) {
        reason = QStringLiteral("与服务器的连接在登录完成前断开");
    } else if (oldState == State::LoggedIn) {
        if (m_shutdownReceived && !m_shutdownText.isEmpty())
            reason = m_shutdownText;
        else {
            const QString socketError = m_socket->errorString();
            reason = socketError.isEmpty()
                         ? QStringLiteral("服务器已断开连接")
                         : QStringLiteral("服务器已断开连接（%1）").arg(socketError);
        }
    } else {
        reason = QStringLiteral("无法连接到服务器");
    }

    setState(State::Disconnected);
    clearSession();
    if (oldState == State::LoggingIn)
        emit loginFailed(reason);
    else if (oldState == State::LoggedIn)
        emit disconnectedFromServer(reason);
    else
        emit connectionFailed(reason);
}

void ChatClient::onSocketError(QAbstractSocket::SocketError socketError)
{
    if (m_ignoreSocketSignals)
        return;
    if (m_state == State::Connecting) {
        const QString reason = QStringLiteral("无法连接服务器：%1")
                                   .arg(socketErrorText(socketError, m_socket->errorString()));
        m_timeout->stop();
        setState(State::Disconnected);
        clearSession();
        m_ignoreSocketSignals = true;
        m_socket->abort();
        m_ignoreSocketSignals = false;
        emit connectionFailed(reason);
    } else if (m_state == State::LoggingIn) {
        const QString reason = QStringLiteral("登录失败：%1")
                                   .arg(socketErrorText(socketError, m_socket->errorString()));
        m_timeout->stop();
        setState(State::Disconnected);
        clearSession();
        m_ignoreSocketSignals = true;
        m_socket->abort();
        m_ignoreSocketSignals = false;
        emit loginFailed(reason);
    }
    // LoggedIn 状态下的 socket 错误由 disconnected 统一处理，避免重复提示
}

void ChatClient::onTimeout()
{
    if (m_state == State::Connecting) {
        const QString reason =
            QStringLiteral("连接服务器超时（%1 秒），请检查 IP 和端口").arg(m_timeoutMs / 1000.0);
        setState(State::Disconnected);
        clearSession();
        m_ignoreSocketSignals = true;
        m_socket->abort();
        m_ignoreSocketSignals = false;
        emit connectionFailed(reason);
    } else if (m_state == State::LoggingIn) {
        const QString reason =
            QStringLiteral("登录超时（%1 秒），服务器没有响应").arg(m_timeoutMs / 1000.0);
        setState(State::Disconnected);
        clearSession();
        m_ignoreSocketSignals = true;
        m_socket->abort();
        m_ignoreSocketSignals = false;
        emit loginFailed(reason);
    }
}

bool ChatClient::sendMessage(const QString &text)
{
    if (m_state != State::LoggedIn)
        return false;
    if (!ChatProtocol::validateMessage(text).isEmpty())
        return false;
    m_socket->write(ChatProtocol::encode(ChatProtocol::makeMessage(text)));
    m_socket->flush();
    return true;
}

bool ChatClient::sendPrivateMessage(const QString &to, const QString &text)
{
    if (m_state != State::LoggedIn)
        return false;
    const QString target = to.trimmed();
    if (target.isEmpty() || !ChatProtocol::validateMessage(text).isEmpty())
        return false;
    m_socket->write(ChatProtocol::encode(ChatProtocol::makePrivate(target, text)));
    m_socket->flush();
    return true;
}
