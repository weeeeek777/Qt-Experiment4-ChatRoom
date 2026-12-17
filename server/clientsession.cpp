#include "clientsession.h"

#include "chatprotocol.h"

#include <QAbstractSocket>
#include <QJsonValue>
#include <QMutexLocker>
#include <QTcpSocket>

ClientSession::ClientSession(qint64 id, qintptr socketDescriptor, QObject *parent)
    : QObject(parent)
    , m_id(id)
    , m_socketDescriptor(socketDescriptor)
{
    // 生命周期由 ChatServer 管理：线程池线程结束时不能自动 delete，
    // 否则主线程里排队的信号可能落到已销毁的对象上。
    setAutoDelete(false);
}

ClientSession::~ClientSession() = default;

void ClientSession::enqueueFrame(const QJsonObject &object)
{
    QMutexLocker locker(&m_outMutex);
    m_outQueue.enqueue(ChatProtocol::encode(object));
}

void ClientSession::requestStop(const QString &reason)
{
    QMutexLocker locker(&m_outMutex);
    if (m_stop.exchange(true))
        return;
    m_stopReason = reason;
}

void ClientSession::writePending(QTcpSocket *socket)
{
    QQueue<QByteArray> frames;
    {
        QMutexLocker locker(&m_outMutex);
        frames.swap(m_outQueue);
    }
    if (frames.isEmpty())
        return;
    for (const QByteArray &frame : frames)
        socket->write(frame);
    socket->flush();
    if (socket->bytesToWrite() > 0)
        socket->waitForBytesWritten(500);
}

void ClientSession::failProtocol(const QString &reason)
{
    {
        QMutexLocker locker(&m_outMutex);
        if (m_stop.exchange(true))
            return;
        m_stopReason = QStringLiteral("协议错误：%1").arg(reason);
        m_outQueue.enqueue(ChatProtocol::encode(ChatProtocol::makeError(reason)));
    }
    emit protocolError(m_id, reason);
}

void ClientSession::run()
{
    QTcpSocket socket;
    if (!socket.setSocketDescriptor(m_socketDescriptor)) {
        emit disconnected(m_id, QStringLiteral("无法接管套接字：%1").arg(socket.errorString()));
        return;
    }
    socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);

    QString remoteReason;
    for (;;) {
        writePending(&socket);
        if (m_stop.load())
            break;
        if (socket.state() != QAbstractSocket::ConnectedState) {
            remoteReason = QStringLiteral("对端关闭连接");
            break;
        }
        if (socket.bytesAvailable() == 0) {
            if (!socket.waitForReadyRead(40)) {
                if (socket.state() != QAbstractSocket::ConnectedState) {
                    remoteReason = socket.errorString().isEmpty()
                                       ? QStringLiteral("对端关闭连接")
                                       : socket.errorString();
                    break;
                }
                continue;
            }
        }
        m_buffer += socket.readAll();
        int newline = -1;
        while ((newline = m_buffer.indexOf('\n')) >= 0) {
            QByteArray line = m_buffer.left(newline);
            m_buffer.remove(0, newline + 1);
            if (line.endsWith('\r'))
                line.chop(1);
            if (line.isEmpty())
                continue;
            handleLine(line);
            if (m_stop.load())
                break;
        }
        if (m_stop.load())
            break;
        if (m_buffer.size() > ChatProtocol::kMaxLineBytes) {
            // 一条超长帧没有换行：直接拒绝，避免缓冲区无限增长
            failProtocol(QStringLiteral("单条消息超过 64KB 上限"));
            break;
        }
    }

    // 先把队列里的帧写完（例如登录被拒绝的原因、服务器关闭通知），再断开连接
    writePending(&socket);
    if (socket.bytesToWrite() > 0) {
        socket.flush();
        if (socket.bytesToWrite() > 0)
            socket.waitForBytesWritten(800);
    }
    if (socket.state() == QAbstractSocket::ConnectedState)
        socket.disconnectFromHost();
    if (socket.state() != QAbstractSocket::UnconnectedState)
        socket.waitForDisconnected(500);

    QString reason;
    {
        QMutexLocker locker(&m_outMutex);
        reason = m_stopReason;
    }
    if (reason.isEmpty())
        reason = remoteReason.isEmpty() ? QStringLiteral("连接断开") : remoteReason;
    emit disconnected(m_id, reason);
}

void ClientSession::handleLine(const QByteArray &line)
{
    QJsonObject object;
    QString error;
    if (!ChatProtocol::parseLine(line, &object, &error)) {
        failProtocol(error);
        return;
    }
    const QString type = object.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("login")) {
        if (!m_loginSent) {
            m_loginSent = true;
            emit loginRequested(m_id, object.value(QStringLiteral("username")).toString());
        }
    } else if (type == QLatin1String("message")) {
        if (!object.value(QStringLiteral("text")).isString()) {
            failProtocol(QStringLiteral("message 消息缺少 text 字段"));
            return;
        }
        emit messageRequested(m_id, object.value(QStringLiteral("text")).toString());
    } else if (type == QLatin1String("private")) {
        if (!object.value(QStringLiteral("text")).isString()
            || !object.value(QStringLiteral("to")).isString()) {
            failProtocol(QStringLiteral("private 消息缺少 to 或 text 字段"));
            return;
        }
        emit privateRequested(m_id, object.value(QStringLiteral("to")).toString(),
                              object.value(QStringLiteral("text")).toString());
    } else if (type == QLatin1String("logout")) {
        emit logoutRequested(m_id);
        requestStop(QStringLiteral("客户端主动退出"));
    } else {
        failProtocol(QStringLiteral("未知的消息类型：%1").arg(type));
    }
}
