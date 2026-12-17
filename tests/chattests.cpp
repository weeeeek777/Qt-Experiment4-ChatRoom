#include <QtTest>
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QHash>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSet>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextBrowser>
#include <QTimer>

#include <functional>
#include <memory>
#include <vector>

#include "chatclient.h"
#include "chatprotocol.h"
#include "chatserver.h"
#include "clientwindow.h"
#include "serverwindow.h"

// 轮询等待某个条件成立；期间持续驱动 Qt 事件循环，让服务器线程池与客户端 socket 都能工作。
static bool waitFor(const std::function<bool()> &condition, int timeoutMs = 3000)
{
    QElapsedTimer timer;
    timer.start();
    for (;;) {
        if (condition())
            return true;
        if (timer.elapsed() >= timeoutMs)
            return false;
        QTest::qWait(5);
    }
}

static QStringList users(std::initializer_list<QString> list)
{
    return QStringList(list);
}

static quint16 startServer(ChatServer &server, QString *errorOut = nullptr)
{
    QString error;
    if (!server.start(0, &error)) {
        if (errorOut)
            *errorOut = error;
        return 0;
    }
    return server.port();
}

// 测试用“原始客户端”：直接走协议，不经过 ChatClient / 界面，方便制造异常帧。
class RawClient
{
public:
    QTcpSocket socket;
    QByteArray buffer;
    QList<QJsonObject> frames;
    bool sawDisconnect = false;

    RawClient()
    {
        QObject::connect(&socket, &QTcpSocket::readyRead, &socket, [this] { onReadyRead(); });
        QObject::connect(&socket, &QTcpSocket::disconnected, &socket,
                         [this] { sawDisconnect = true; });
    }

    bool connectTo(quint16 port, int timeoutMs = 3000)
    {
        socket.connectToHost(QHostAddress::LocalHost, port);
        return waitFor([this] { return socket.state() == QAbstractSocket::ConnectedState; },
                       timeoutMs);
    }

    void startLogin(const QString &nickname)
    {
        sendFrame(ChatProtocol::makeLogin(nickname));
    }

    bool login(const QString &nickname, quint16 port, int timeoutMs = 3000)
    {
        if (!connectTo(port, timeoutMs))
            return false;
        startLogin(nickname);
        return waitForType(QStringLiteral("login_ok"), timeoutMs);
    }

    void sendFrame(const QJsonObject &object)
    {
        sendRaw(ChatProtocol::encode(object));
    }

    void sendRaw(const QByteArray &data)
    {
        if (socket.state() != QAbstractSocket::ConnectedState)
            return;
        socket.write(data);
        socket.flush();
    }

    QList<QJsonObject> framesOfType(const QString &type) const
    {
        QList<QJsonObject> result;
        for (const QJsonObject &frame : frames) {
            if (frame.value(QStringLiteral("type")).toString() == type)
                result.append(frame);
        }
        return result;
    }

    int countType(const QString &type) const
    {
        return framesOfType(type).size();
    }

    bool waitForCount(const QString &type, int count, int timeoutMs = 3000)
    {
        return waitFor([this, &type, count] { return countType(type) >= count; }, timeoutMs);
    }

    bool waitForType(const QString &type, int timeoutMs = 3000, QJsonObject *out = nullptr)
    {
        const bool ok = waitFor([this, &type] { return countType(type) > 0; }, timeoutMs);
        if (ok && out)
            *out = framesOfType(type).first();
        return ok;
    }

    bool waitForDisconnected(int timeoutMs = 3000)
    {
        return waitFor(
            [this] {
                return sawDisconnect || socket.state() == QAbstractSocket::UnconnectedState;
            },
            timeoutMs);
    }

    void clearFrames()
    {
        frames.clear();
    }

    QStringList lastUserList() const
    {
        const QList<QJsonObject> lists = framesOfType(QStringLiteral("userlist"));
        return lists.isEmpty() ? QStringList() : ChatProtocol::usersFromJson(lists.last());
    }

private:
    void onReadyRead()
    {
        buffer += socket.readAll();
        int newline = -1;
        while ((newline = buffer.indexOf('\n')) >= 0) {
            const QByteArray line = buffer.left(newline);
            buffer.remove(0, newline + 1);
            if (line.trimmed().isEmpty())
                continue;
            QJsonObject object;
            QString error;
            if (!ChatProtocol::parseLine(line, &object, &error)) {
                qWarning() << "RawClient 解析服务器帧失败:" << error;
                continue;
            }
            frames.append(object);
        }
    }
};

static bool waitForUserList(RawClient &client, const QStringList &expected, int timeoutMs = 3000)
{
    return waitFor(
        [&client, expected] {
            const QList<QJsonObject> lists = client.framesOfType(QStringLiteral("userlist"));
            return !lists.isEmpty()
                   && ChatProtocol::usersFromJson(lists.last()) == expected;
        },
        timeoutMs);
}

class ChatTests : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void testProtocolValidation();
    void testBroadcastToThreeClients();
    void testPrivateMessageRouting();
    void testNicknameRejection();
    void testActiveLogout();
    void testAbnormalDisconnect();
    void testRapidMessages();
    void testMalformedFrames();
    void testStopAndRestart();
    void testTwelveClients();
    void testChatClientCore();
    void testChatClientConnectionFailureAndTimeout();
    void testGuiClientSmoke();
    void cleanupTestCase();
};

void ChatTests::initTestCase()
{
    qInfo() << "Qt 版本:" << qVersion() << " 平台插件:" << QGuiApplication::platformName();
}

void ChatTests::cleanupTestCase()
{
}

void ChatTests::testProtocolValidation()
{
    QVERIFY(ChatProtocol::validateNickname(QStringLiteral("alice")).isEmpty());
    QVERIFY(ChatProtocol::validateNickname(QStringLiteral("  郭靖  ")).isEmpty());
    QVERIFY(!ChatProtocol::validateNickname(QString()).isEmpty());
    QVERIFY(!ChatProtocol::validateNickname(QStringLiteral("   ")).isEmpty());
    QVERIFY(!ChatProtocol::validateNickname(QStringLiteral("a b")).isEmpty());
    QVERIFY(!ChatProtocol::validateNickname(QStringLiteral("a\nb")).isEmpty());
    QVERIFY(!ChatProtocol::validateNickname(QStringLiteral("a\"b")).isEmpty());
    QVERIFY(!ChatProtocol::validateNickname(QString(21, QLatin1Char('a'))).isEmpty());
    QVERIFY(ChatProtocol::validateNickname(QString(20, QLatin1Char('a'))).isEmpty());

    QVERIFY(ChatProtocol::validateMessage(QStringLiteral("你好，世界")).isEmpty());
    QVERIFY(!ChatProtocol::validateMessage(QStringLiteral("   ")).isEmpty());
    QVERIFY(!ChatProtocol::validateMessage(QString(2001, QLatin1Char('x'))).isEmpty());
    QVERIFY(ChatProtocol::validateMessage(QString(2000, QLatin1Char('x'))).isEmpty());

    QJsonObject object;
    QString error;
    QVERIFY(ChatProtocol::parseLine(
        ChatProtocol::encode(ChatProtocol::makeLogin(QStringLiteral("alice"))), &object, &error));
    QCOMPARE(object.value(QStringLiteral("type")).toString(), QStringLiteral("login"));
    QCOMPARE(object.value(QStringLiteral("username")).toString(), QStringLiteral("alice"));

    QVERIFY(!ChatProtocol::parseLine(QByteArray("not json"), &object, &error));
    QVERIFY(error.contains(QStringLiteral("JSON 解析失败")));
    QVERIFY(!ChatProtocol::parseLine(QByteArray("[1,2,3]"), &object, &error));
    QVERIFY(!ChatProtocol::parseLine(QByteArray("{\"username\":\"alice\"}"), &object, &error));
    QVERIFY(!ChatProtocol::parseLine(QByteArray(ChatProtocol::kMaxLineBytes + 1, 'x'), &object,
                                     &error));
    QVERIFY(error.contains(QStringLiteral("64KB")));

    const QStringList expected = users({QStringLiteral("alice"), QStringLiteral("bob")});
    QCOMPARE(ChatProtocol::usersFromJson(ChatProtocol::makeUserList(expected)), expected);
    QCOMPARE(ChatProtocol::usersFromJson(ChatProtocol::makeLogin(QStringLiteral("x"))),
             QStringList());

    // 编码结果必须是一行紧凑 JSON，正文里的换行只能出现在 JSON 字符串转义中
    const QByteArray frame = ChatProtocol::encode(ChatProtocol::makeMessage(QStringLiteral("a\nb")));
    QVERIFY(frame.endsWith('\n'));
    QCOMPARE(frame.count('\n'), 1);
    QCOMPARE(QJsonDocument::fromJson(frame).object().value(QStringLiteral("type")).toString(),
             QStringLiteral("message"));
}

void ChatTests::testBroadcastToThreeClients()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    RawClient a;
    RawClient b;
    RawClient c;
    QVERIFY(a.login(QStringLiteral("alice"), port));
    QVERIFY(b.login(QStringLiteral("bob"), port));
    QVERIFY(c.login(QStringLiteral("carol"), port));
    QVERIFY(waitFor([&server] { return server.userCount() == 3; }));

    const QStringList all = users({QStringLiteral("alice"), QStringLiteral("bob"),
                                   QStringLiteral("carol")});
    QVERIFY(waitForUserList(a, all));
    QVERIFY(waitForUserList(b, all));
    QVERIFY(waitForUserList(c, all));
    a.clearFrames();
    b.clearFrames();
    c.clearFrames();

    // 故意在客户端帧里伪造 sender，服务器必须用会话身份覆盖
    QJsonObject forged = ChatProtocol::makeMessage(QStringLiteral("大家好，这是一条广播"));
    forged.insert(QStringLiteral("sender"), QStringLiteral("hacker"));
    forged.insert(QStringLiteral("time"), QStringLiteral("00:00:00"));
    a.sendFrame(forged);

    QVERIFY(a.waitForCount(QStringLiteral("message"), 1));
    QVERIFY(b.waitForCount(QStringLiteral("message"), 1));
    QVERIFY(c.waitForCount(QStringLiteral("message"), 1));
    QTest::qWait(150);

    for (RawClient *client : {&a, &b, &c}) {
        QCOMPARE(client->countType(QStringLiteral("message")), 1);
        const QJsonObject frame = client->framesOfType(QStringLiteral("message")).first();
        QCOMPARE(frame.value(QStringLiteral("sender")).toString(), QStringLiteral("alice"));
        QCOMPARE(frame.value(QStringLiteral("text")).toString(),
                 QStringLiteral("大家好，这是一条广播"));
        QVERIFY(!frame.value(QStringLiteral("time")).toString().isEmpty());
        QVERIFY(frame.value(QStringLiteral("time")).toString() != QStringLiteral("00:00:00"));
    }
    QCOMPARE(server.userCount(), 3);
    QCOMPARE(server.sessionCount(), 3);
    QVERIFY(server.logHistory().join(QStringLiteral("\n")).contains(QStringLiteral("广播 alice → 3 个客户端")));
}

void ChatTests::testPrivateMessageRouting()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    RawClient a;
    RawClient b;
    RawClient c;
    QVERIFY(a.login(QStringLiteral("alice"), port));
    QVERIFY(b.login(QStringLiteral("bob"), port));
    QVERIFY(c.login(QStringLiteral("carol"), port));
    const QStringList all = users({QStringLiteral("alice"), QStringLiteral("bob"),
                                   QStringLiteral("carol")});
    QVERIFY(waitForUserList(a, all));
    QVERIFY(waitForUserList(c, all));
    QTest::qWait(100);
    a.clearFrames();
    b.clearFrames();
    c.clearFrames();

    // 私聊只发给目标，并给发送者回显；第三个客户端不应收到
    a.sendFrame(ChatProtocol::makePrivate(QStringLiteral("bob"), QStringLiteral("这是一条私聊")));
    QVERIFY(a.waitForCount(QStringLiteral("private"), 1));
    QVERIFY(b.waitForCount(QStringLiteral("private"), 1));
    QTest::qWait(150);
    QCOMPARE(a.countType(QStringLiteral("private")), 1);
    QCOMPARE(b.countType(QStringLiteral("private")), 1);
    QCOMPARE(c.countType(QStringLiteral("private")), 0);
    for (RawClient *client : {&a, &b}) {
        const QJsonObject frame = client->framesOfType(QStringLiteral("private")).first();
        QCOMPARE(frame.value(QStringLiteral("sender")).toString(), QStringLiteral("alice"));
        QCOMPARE(frame.value(QStringLiteral("to")).toString(), QStringLiteral("bob"));
        QCOMPARE(frame.value(QStringLiteral("text")).toString(), QStringLiteral("这是一条私聊"));
        QVERIFY(!frame.value(QStringLiteral("time")).toString().isEmpty());
    }
    QCOMPARE(c.countType(QStringLiteral("message")), 0);

    // 给自己发私聊应被拒绝
    a.clearFrames();
    b.clearFrames();
    c.clearFrames();
    QJsonObject response;
    a.sendFrame(ChatProtocol::makePrivate(QStringLiteral("alice"), QStringLiteral("自言自语")));
    QVERIFY(a.waitForType(QStringLiteral("error"), 3000, &response));
    QVERIFY(response.value(QStringLiteral("text")).toString().contains(QStringLiteral("不能给自己")));
    QTest::qWait(150);
    QCOMPARE(a.countType(QStringLiteral("private")), 0);
    QCOMPARE(b.countType(QStringLiteral("private")), 0);
    QCOMPARE(c.countType(QStringLiteral("private")), 0);

    // 给离线用户发私聊，发送者收到 error
    a.clearFrames();
    a.sendFrame(ChatProtocol::makePrivate(QStringLiteral("nobody"), QStringLiteral("在吗")));
    QVERIFY(a.waitForType(QStringLiteral("error"), 3000, &response));
    QVERIFY(response.value(QStringLiteral("text")).toString().contains(QStringLiteral("不在线")));
    QTest::qWait(150);
    QCOMPARE(a.countType(QStringLiteral("private")), 0);
    QCOMPARE(b.countType(QStringLiteral("private")), 0);

    // 另一个方向：carol -> alice，bob 依然收不到
    a.clearFrames();
    b.clearFrames();
    c.clearFrames();
    c.sendFrame(ChatProtocol::makePrivate(QStringLiteral("alice"), QStringLiteral("来自 carol 的私聊")));
    QVERIFY(c.waitForCount(QStringLiteral("private"), 1));
    QVERIFY(a.waitForCount(QStringLiteral("private"), 1));
    QTest::qWait(150);
    QCOMPARE(b.countType(QStringLiteral("private")), 0);
    const QJsonObject incoming = a.framesOfType(QStringLiteral("private")).first();
    QCOMPARE(incoming.value(QStringLiteral("sender")).toString(), QStringLiteral("carol"));
    QCOMPARE(incoming.value(QStringLiteral("to")).toString(), QStringLiteral("alice"));
    QCOMPARE(incoming.value(QStringLiteral("text")).toString(), QStringLiteral("来自 carol 的私聊"));

    const QString log = server.logHistory().join(QStringLiteral("\n"));
    QVERIFY(log.contains(QStringLiteral("私聊 alice → bob：这是一条私聊")));
    QVERIFY(log.contains(QStringLiteral("试图给自己发私聊")));
    QCOMPARE(server.userCount(), 3);
}

void ChatTests::testNicknameRejection()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    RawClient alice;
    QVERIFY(alice.login(QStringLiteral("alice"), port));
    QVERIFY(waitFor([&server] { return server.userCount() == 1; }));

    auto expectRejected = [port](const QString &nickname, const QString &textPart) {
        RawClient candidate;
        if (!candidate.connectTo(port))
            return false;
        candidate.startLogin(nickname);
        QJsonObject response;
        if (!candidate.waitForType(QStringLiteral("login_error"), 3000, &response))
            return false;
        if (!response.value(QStringLiteral("reason")).toString().contains(textPart))
            return false;
        return candidate.waitForDisconnected(3000);
    };

    QVERIFY(expectRejected(QStringLiteral("alice"), QStringLiteral("已被使用")));
    QTest::qWait(100);
    QCOMPARE(server.userCount(), 1);

    QVERIFY(expectRejected(QStringLiteral("   "), QStringLiteral("昵称")));
    QVERIFY(expectRejected(QStringLiteral("bad name"), QStringLiteral("昵称")));
    QVERIFY(expectRejected(QString(21, QLatin1Char('a')), QStringLiteral("昵称")));
    QVERIFY(expectRejected(QStringLiteral("quo\"te"), QStringLiteral("昵称")));
    QTest::qWait(100);
    QCOMPARE(server.userCount(), 1);

    // 原有 alice 的会话不受影响，仍可正常接收新用户
    alice.clearFrames();
    RawClient bob;
    QVERIFY(bob.login(QStringLiteral("bob"), port));
    const QStringList expected = users({QStringLiteral("alice"), QStringLiteral("bob")});
    QVERIFY(waitForUserList(alice, expected));
    QVERIFY(waitForUserList(bob, expected));
    QCOMPARE(server.userCount(), 2);
    QVERIFY(server.logHistory().join(QStringLiteral("\n")).contains(QStringLiteral("登录被拒绝")));

    // 被拒绝的昵称没有进入在线用户表
    alice.sendFrame(ChatProtocol::makeMessage(QStringLiteral("alice 仍在聊天室")));
    QJsonObject message;
    QVERIFY(bob.waitForType(QStringLiteral("message"), 3000, &message));
    QCOMPARE(message.value(QStringLiteral("sender")).toString(), QStringLiteral("alice"));
}

void ChatTests::testActiveLogout()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    RawClient a;
    RawClient b;
    RawClient c;
    QVERIFY(a.login(QStringLiteral("alice"), port));
    QVERIFY(b.login(QStringLiteral("bob"), port));
    QVERIFY(c.login(QStringLiteral("carol"), port));
    const QStringList all = users({QStringLiteral("alice"), QStringLiteral("bob"),
                                   QStringLiteral("carol")});
    QVERIFY(waitFor([&server] { return server.userCount() == 3; }));
    QVERIFY(waitForUserList(a, all));
    QVERIFY(waitForUserList(b, all));
    QVERIFY(waitForUserList(c, all));
    QTest::qWait(100);
    a.clearFrames();
    b.clearFrames();
    c.clearFrames();

    // 正常退出：服务器关闭连接并广播 user_left + 新的 userlist
    b.sendFrame(ChatProtocol::makeLogout());
    QVERIFY(b.waitForDisconnected());
    QJsonObject left;
    QVERIFY(a.waitForType(QStringLiteral("user_left"), 3000, &left));
    QCOMPARE(left.value(QStringLiteral("username")).toString(), QStringLiteral("bob"));
    QVERIFY(c.waitForType(QStringLiteral("user_left"), 3000, &left));
    QCOMPARE(left.value(QStringLiteral("username")).toString(), QStringLiteral("bob"));

    const QStringList remaining = users({QStringLiteral("alice"), QStringLiteral("carol")});
    QVERIFY(waitForUserList(a, remaining));
    QVERIFY(waitForUserList(c, remaining));
    QVERIFY(waitFor([&server] {
        return server.userCount() == 2 && server.sessionCount() == 2;
    }));
    QTest::qWait(150);
    QCOMPARE(a.countType(QStringLiteral("user_left")), 1);
    QCOMPARE(c.countType(QStringLiteral("user_left")), 1);
    QVERIFY(server.logHistory().join(QStringLiteral("\n")).contains(QStringLiteral("客户端主动退出")));

    // 退出后同名用户可以重新登录；服务器按加入顺序重建列表：alice, carol, bob
    RawClient bobAgain;
    QVERIFY(bobAgain.login(QStringLiteral("bob"), port));
    const QStringList rejoined = users({QStringLiteral("alice"), QStringLiteral("carol"),
                                        QStringLiteral("bob")});
    QVERIFY(waitForUserList(a, rejoined));
    QVERIFY(waitForUserList(c, rejoined));
    bobAgain.sendFrame(ChatProtocol::makeMessage(QStringLiteral("bob 重新连接成功")));
    QJsonObject message;
    QVERIFY(a.waitForType(QStringLiteral("message"), 3000, &message));
    QCOMPARE(message.value(QStringLiteral("sender")).toString(), QStringLiteral("bob"));
    QVERIFY(c.waitForType(QStringLiteral("message"), 3000, &message));
    QCOMPARE(message.value(QStringLiteral("text")).toString(),
             QStringLiteral("bob 重新连接成功"));
    QCOMPARE(server.userCount(), 3);
}

void ChatTests::testAbnormalDisconnect()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    RawClient a;
    RawClient b;
    RawClient c;
    QVERIFY(a.login(QStringLiteral("alice"), port));
    QVERIFY(b.login(QStringLiteral("bob"), port));
    QVERIFY(c.login(QStringLiteral("carol"), port));
    const QStringList all = users({QStringLiteral("alice"), QStringLiteral("bob"),
                                   QStringLiteral("carol")});
    QVERIFY(waitForUserList(a, all));
    QVERIFY(waitForUserList(c, all));
    QTest::qWait(100);
    a.clearFrames();
    b.clearFrames();
    c.clearFrames();

    // 不发 logout、直接强行关闭 TCP（模拟崩溃/拔网线类异常）
    b.socket.abort();
    QJsonObject left;
    QVERIFY(a.waitForType(QStringLiteral("user_left"), 3000, &left));
    QCOMPARE(left.value(QStringLiteral("username")).toString(), QStringLiteral("bob"));
    QVERIFY(c.waitForType(QStringLiteral("user_left"), 3000, &left));
    const QStringList remaining = users({QStringLiteral("alice"), QStringLiteral("carol")});
    QVERIFY(waitForUserList(a, remaining));
    QVERIFY(waitForUserList(c, remaining));
    QVERIFY(waitFor([&server] {
        return server.userCount() == 2 && server.sessionCount() == 2;
    }));
    QTest::qWait(150);
    QCOMPARE(a.countType(QStringLiteral("user_left")), 1);
    QCOMPARE(c.countType(QStringLiteral("user_left")), 1);

    // 一个从未登录的“幽灵连接”异常断开：不应误删用户或向其他客户端广播
    a.clearFrames();
    c.clearFrames();
    RawClient ghost;
    QVERIFY(ghost.connectTo(port));
    QVERIFY(waitFor([&server] { return server.sessionCount() == 3; }));
    ghost.socket.abort();
    QVERIFY(waitFor([&server] { return server.sessionCount() == 2; }));
    QTest::qWait(200);
    QCOMPARE(a.countType(QStringLiteral("user_left")), 0);
    QCOMPARE(a.countType(QStringLiteral("userlist")), 0);
    QCOMPARE(c.countType(QStringLiteral("user_left")), 0);
    QCOMPARE(c.countType(QStringLiteral("userlist")), 0);
    QCOMPARE(server.userCount(), 2);
    QVERIFY(server.logHistory().join(QStringLiteral("\n")).contains(QStringLiteral("该连接尚未登录")));

    // 异常断开后服务器仍可正常广播
    a.sendFrame(ChatProtocol::makeMessage(QStringLiteral("abort 之后仍然可用")));
    QJsonObject message;
    QVERIFY(c.waitForType(QStringLiteral("message"), 3000, &message));
    QCOMPARE(message.value(QStringLiteral("sender")).toString(), QStringLiteral("alice"));
    QCOMPARE(message.value(QStringLiteral("text")).toString(),
             QStringLiteral("abort 之后仍然可用"));
    QCOMPARE(server.userCount(), 2);
}

void ChatTests::testRapidMessages()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    RawClient a;
    RawClient b;
    RawClient c;
    QVERIFY(a.login(QStringLiteral("alice"), port));
    QVERIFY(b.login(QStringLiteral("bob"), port));
    QVERIFY(c.login(QStringLiteral("carol"), port));
    const QStringList all = users({QStringLiteral("alice"), QStringLiteral("bob"),
                                   QStringLiteral("carol")});
    QVERIFY(waitForUserList(a, all));
    QVERIFY(waitForUserList(b, all));
    QVERIFY(waitForUserList(c, all));
    QTest::qWait(100);
    a.clearFrames();
    b.clearFrames();
    c.clearFrames();

    // 三个客户端各自一次性连续写入 100 条消息（粘包/拆包压力）
    const QStringList names = users({QStringLiteral("alice"), QStringLiteral("bob"),
                                     QStringLiteral("carol")});
    std::vector<QByteArray> payloads;
    for (const QString &name : names) {
        QByteArray payload;
        for (int i = 0; i < 100; ++i) {
            payload += ChatProtocol::encode(
                ChatProtocol::makeMessage(QStringLiteral("%1-%2").arg(name).arg(i)));
        }
        payloads.push_back(payload);
    }
    a.sendRaw(payloads[0]);
    b.sendRaw(payloads[1]);
    c.sendRaw(payloads[2]);

    QVERIFY(a.waitForCount(QStringLiteral("message"), 300, 15000));
    QVERIFY(b.waitForCount(QStringLiteral("message"), 300, 15000));
    QVERIFY(c.waitForCount(QStringLiteral("message"), 300, 15000));
    QTest::qWait(300);

    QSet<QString> expectedTexts;
    for (const QString &name : names) {
        for (int i = 0; i < 100; ++i)
            expectedTexts.insert(QStringLiteral("%1-%2").arg(name).arg(i));
    }

    for (RawClient *client : {&a, &b, &c}) {
        const QList<QJsonObject> messages = client->framesOfType(QStringLiteral("message"));
        QCOMPARE(messages.size(), 300);
        QHash<QString, int> textCounts;
        QHash<QString, int> senderCounts;
        QSet<QString> actualTexts;
        for (const QJsonObject &frame : messages) {
            const QString text = frame.value(QStringLiteral("text")).toString();
            const QString sender = frame.value(QStringLiteral("sender")).toString();
            QVERIFY2(!text.isEmpty(), "收到空消息");
            QVERIFY2(text.startsWith(sender + QLatin1Char('-')), "sender 与正文前缀不一致");
            ++textCounts[text];
            ++senderCounts[sender];
            actualTexts.insert(text);
        }
        QCOMPARE(textCounts.size(), 300);
        for (auto it = textCounts.cbegin(); it != textCounts.cend(); ++it)
            QCOMPARE(it.value(), 1);
        QCOMPARE(actualTexts, expectedTexts);
        QCOMPARE(senderCounts.value(QStringLiteral("alice")), 100);
        QCOMPARE(senderCounts.value(QStringLiteral("bob")), 100);
        QCOMPARE(senderCounts.value(QStringLiteral("carol")), 100);
    }

    const QString log = server.logHistory().join(QStringLiteral("\n"));
    QCOMPARE(log.count(QStringLiteral("广播 alice → 3 个客户端：")), 100);
    QCOMPARE(log.count(QStringLiteral("广播 bob → 3 个客户端：")), 100);
    QCOMPARE(log.count(QStringLiteral("广播 carol → 3 个客户端：")), 100);
    QVERIFY(!log.contains(QStringLiteral("协议错误")));
    QCOMPARE(server.userCount(), 3);
}

void ChatTests::testMalformedFrames()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    RawClient a;
    RawClient b;
    QVERIFY(a.login(QStringLiteral("alice"), port));
    QVERIFY(b.login(QStringLiteral("bob"), port));
    QVERIFY(waitFor([&server] { return server.userCount() == 2; }));
    QVERIFY(waitForUserList(b, users({QStringLiteral("alice"), QStringLiteral("bob")})));
    QTest::qWait(100);
    a.clearFrames();
    b.clearFrames();

    // 1) 非法 JSON：返回 error 后断开，其他客户端收到 user_left 与新的 userlist
    a.sendRaw(QByteArray("this is not json\n"));
    QJsonObject response;
    QVERIFY(a.waitForType(QStringLiteral("error"), 3000, &response));
    QVERIFY(response.value(QStringLiteral("text")).toString().contains(QStringLiteral("JSON 解析失败")));
    QVERIFY(a.waitForDisconnected());
    QVERIFY(b.waitForType(QStringLiteral("user_left"), 3000, &response));
    QCOMPARE(response.value(QStringLiteral("username")).toString(), QStringLiteral("alice"));
    QVERIFY(waitForUserList(b, users({QStringLiteral("bob")})));
    QVERIFY(waitFor([&server] {
        return server.userCount() == 1 && server.sessionCount() == 1;
    }));
    b.clearFrames();

    // 2) 未知消息类型：断开该客户端，但不影响在线用户列表
    RawClient unknown;
    QVERIFY(unknown.connectTo(port));
    unknown.sendFrame(QJsonObject{{QStringLiteral("type"), QStringLiteral("nonsense")}});
    QVERIFY(unknown.waitForType(QStringLiteral("error"), 3000, &response));
    QVERIFY(response.value(QStringLiteral("text")).toString().contains(QStringLiteral("未知的消息类型")));
    QVERIFY(unknown.waitForDisconnected());
    QVERIFY(waitFor([&server] { return server.sessionCount() == 1; }));
    QTest::qWait(150);
    QVERIFY(b.framesOfType(QStringLiteral("user_left")).isEmpty());
    QVERIFY(b.framesOfType(QStringLiteral("userlist")).isEmpty());
    QCOMPARE(server.userCount(), 1);

    // 3) 超过单行 64KB 上限且没有换行符：必须被拒绝，防止内存被撑爆
    RawClient oversize;
    QVERIFY(oversize.connectTo(port));
    oversize.sendRaw(QByteArray(ChatProtocol::kMaxLineBytes + 100, 'x'));
    QVERIFY(oversize.waitForType(QStringLiteral("error"), 3000, &response));
    QVERIFY(response.value(QStringLiteral("text")).toString().contains(QStringLiteral("64KB")));
    QVERIFY(oversize.waitForDisconnected());
    QVERIFY(waitFor([&server] { return server.sessionCount() == 1; }));

    // 4) 字段类型错误：断开该客户端并清理其用户项
    RawClient eve;
    QVERIFY(eve.connectTo(port));
    eve.startLogin(QStringLiteral("eve"));
    QVERIFY(eve.waitForType(QStringLiteral("login_ok"), 3000));
    QVERIFY(waitForUserList(b, users({QStringLiteral("bob"), QStringLiteral("eve")})));
    b.clearFrames();
    eve.sendFrame(QJsonObject{{QStringLiteral("type"), QStringLiteral("message")},
                              {QStringLiteral("text"), 123}});
    QVERIFY(eve.waitForType(QStringLiteral("error"), 3000, &response));
    QVERIFY(response.value(QStringLiteral("text")).toString().contains(QStringLiteral("text")));
    QVERIFY(eve.waitForDisconnected());
    QVERIFY(b.waitForType(QStringLiteral("user_left"), 3000, &response));
    QCOMPARE(response.value(QStringLiteral("username")).toString(), QStringLiteral("eve"));
    QVERIFY(waitForUserList(b, users({QStringLiteral("bob")})));
    QVERIFY(waitFor([&server] {
        return server.userCount() == 1 && server.sessionCount() == 1;
    }));

    // 5) 未登录就发消息：返回 error 但不立即断开；随后登录同一连接仍可正常使用
    RawClient frank;
    QVERIFY(frank.connectTo(port));
    frank.sendFrame(ChatProtocol::makeMessage(QStringLiteral("未登录尝试")));
    QVERIFY(frank.waitForType(QStringLiteral("error"), 3000, &response));
    QVERIFY(response.value(QStringLiteral("text")).toString().contains(QStringLiteral("请先登录")));
    QTest::qWait(120);
    QCOMPARE(frank.socket.state(), QAbstractSocket::ConnectedState);
    frank.startLogin(QStringLiteral("frank"));
    QVERIFY(frank.waitForType(QStringLiteral("login_ok"), 3000));
    QVERIFY(waitForUserList(b, users({QStringLiteral("bob"), QStringLiteral("frank")})));
    b.clearFrames();
    frank.sendFrame(ChatProtocol::makeMessage(QStringLiteral("服务器仍然正常")));
    QJsonObject message;
    QVERIFY(b.waitForType(QStringLiteral("message"), 3000, &message));
    QCOMPARE(message.value(QStringLiteral("sender")).toString(), QStringLiteral("frank"));
    QCOMPARE(message.value(QStringLiteral("text")).toString(),
             QStringLiteral("服务器仍然正常"));
    QCOMPARE(server.userCount(), 2);

    const QString log = server.logHistory().join(QStringLiteral("\n"));
    QVERIFY(log.count(QStringLiteral("协议错误")) >= 4);
    QVERIFY(log.contains(QStringLiteral("未登录就发送消息")));
}

void ChatTests::testStopAndRestart()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    RawClient a;
    RawClient b;
    QVERIFY(a.login(QStringLiteral("alice"), port));
    QVERIFY(b.login(QStringLiteral("bob"), port));
    QVERIFY(waitFor([&server] { return server.userCount() == 2; }));
    QVERIFY(waitForUserList(a, users({QStringLiteral("alice"), QStringLiteral("bob")})));
    QTest::qWait(100);

    // 停服：在线客户端先收到 shutdown，再断开连接，服务器状态清零
    server.stop();
    QVERIFY(!server.isRunning());
    QJsonObject shutdown;
    QVERIFY(a.waitForType(QStringLiteral("shutdown"), 3000, &shutdown));
    QVERIFY(shutdown.value(QStringLiteral("text")).toString().contains(QStringLiteral("服务器已停止")));
    QVERIFY(b.waitForType(QStringLiteral("shutdown"), 3000, &shutdown));
    QVERIFY(a.waitForDisconnected());
    QVERIFY(b.waitForDisconnected());
    QVERIFY(waitFor([&server] {
        return server.userCount() == 0 && server.sessionCount() == 0;
    }));
    const QString stopLog = server.logHistory().join(QStringLiteral("\n"));
    QVERIFY(stopLog.contains(QStringLiteral("服务器已停止，断开 2 个客户端连接")));
    QVERIFY(stopLog.contains(QStringLiteral("线程池清空=是")));

    // 同一端口重启并重新连接
    QVERIFY2(server.start(port, &error), qPrintable(error));
    QVERIFY(server.isRunning());
    RawClient a2;
    RawClient b2;
    QVERIFY(a2.login(QStringLiteral("alice"), port));
    QVERIFY(b2.login(QStringLiteral("bob"), port));
    QVERIFY(waitFor([&server] { return server.userCount() == 2; }));
    QVERIFY(waitForUserList(a2, users({QStringLiteral("alice"), QStringLiteral("bob")})));
    QTest::qWait(100);
    a2.clearFrames();
    b2.clearFrames();
    a2.sendFrame(ChatProtocol::makeMessage(QStringLiteral("停服后重新连接成功")));
    QJsonObject message;
    QVERIFY(b2.waitForType(QStringLiteral("message"), 3000, &message));
    QCOMPARE(message.value(QStringLiteral("sender")).toString(), QStringLiteral("alice"));
    QCOMPARE(message.value(QStringLiteral("text")).toString(),
             QStringLiteral("停服后重新连接成功"));
}

void ChatTests::testTwelveClients()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    const int count = 12;
    std::vector<std::unique_ptr<RawClient>> clients;
    for (int i = 0; i < count; ++i) {
        clients.push_back(std::make_unique<RawClient>());
        QVERIFY2(clients.back()->connectTo(port),
                 qPrintable(QStringLiteral("第 %1 个客户端连接失败").arg(i)));
    }
    QStringList expected;
    for (int i = 0; i < count; ++i)
        expected.append(QStringLiteral("user%1").arg(i));
    for (int i = 0; i < count; ++i)
        clients[i]->startLogin(expected.at(i));
    for (int i = 0; i < count; ++i) {
        QVERIFY2(clients[i]->waitForType(QStringLiteral("login_ok"), 8000),
                 qPrintable(QStringLiteral("第 %1 个客户端登录超时").arg(i)));
    }
    QVERIFY(waitFor([&server] { return server.userCount() == count; }, 5000));
    // 并发登录时各登录帧到达服务器的先后不固定，因此顺序以服务器当前用户表为准；
    // 关键不变量是：所有客户端最终看到的 userlist 与服务器完全一致。
    const QStringList joinOrder = server.users();
    QCOMPARE(joinOrder.size(), count);
    for (const QString &name : expected)
        QVERIFY(joinOrder.contains(name));
    for (auto &client : clients)
        QVERIFY(waitForUserList(*client, joinOrder, 5000));
    QTest::qWait(150);
    for (auto &client : clients)
        client->clearFrames();

    for (int i = 0; i < count; ++i)
        clients[i]->sendFrame(ChatProtocol::makeMessage(QStringLiteral("来自 user%1").arg(i)));
    for (int i = 0; i < count; ++i) {
        QVERIFY2(clients[i]->waitForCount(QStringLiteral("message"), count, 10000),
                 qPrintable(QStringLiteral("第 %1 个客户端未收到完整广播").arg(i)));
    }
    QTest::qWait(300);

    for (int i = 0; i < count; ++i) {
        const QList<QJsonObject> messages = clients[i]->framesOfType(QStringLiteral("message"));
        QCOMPARE(messages.size(), count);
        QSet<QString> senders;
        int selfMessages = 0;
        for (const QJsonObject &frame : messages) {
            const QString sender = frame.value(QStringLiteral("sender")).toString();
            senders.insert(sender);
            if (sender == expected.at(i))
                ++selfMessages;
            QVERIFY(frame.value(QStringLiteral("text")).toString().startsWith(QStringLiteral("来自 ")));
        }
        QCOMPARE(senders.size(), count);
        QCOMPARE(selfMessages, 1);
    }
    QCOMPARE(server.userCount(), count);
    QVERIFY(server.activeThreadCount() >= 1);
    QVERIFY(server.activeThreadCount() <= server.maxThreadCount());
    qInfo() << "12 客户端并发时线程池: active =" << server.activeThreadCount()
            << ", max =" << server.maxThreadCount();
}

void ChatTests::testChatClientCore()
{
    ChatServer server;
    QString error;
    const quint16 port = startServer(server, &error);
    QVERIFY2(port != 0, qPrintable(error));

    ChatClient alice;
    QSignalSpy loginSpy(&alice, &ChatClient::loginSucceeded);
    QSignalSpy listSpy(&alice, &ChatClient::userListChanged);
    QSignalSpy messageSpy(&alice, &ChatClient::messageReceived);
    QSignalSpy privateSpy(&alice, &ChatClient::privateMessageReceived);
    QSignalSpy disconnectSpy(&alice, &ChatClient::disconnectedFromServer);
    QSignalSpy errorSpy(&alice, &ChatClient::errorReceived);

    QVERIFY2(alice.connectToServer(QStringLiteral("127.0.0.1"), port, QStringLiteral("alice"),
                                   &error),
             qPrintable(error));
    QVERIFY(waitFor([&alice] { return alice.state() == ChatClient::State::LoggedIn; }));
    QCOMPARE(alice.username(), QStringLiteral("alice"));
    QCOMPARE(loginSpy.count(), 1);
    QCOMPARE(loginSpy.at(0).at(0).toString(), QStringLiteral("alice"));
    QVERIFY(waitFor([&alice] {
        return alice.users() == users({QStringLiteral("alice")});
    }));

    RawClient bob;
    QVERIFY(bob.login(QStringLiteral("bob"), port));
    QVERIFY(waitFor([&alice] {
        return alice.users() == users({QStringLiteral("alice"), QStringLiteral("bob")});
    }));
    QVERIFY(listSpy.count() >= 2);
    QVERIFY(messageSpy.isEmpty());

    // 收到广播
    bob.sendFrame(ChatProtocol::makeMessage(QStringLiteral("你好，alice")));
    QVERIFY(waitFor([&messageSpy] { return messageSpy.count() == 1; }));
    QCOMPARE(messageSpy.at(0).at(0).toString(), QStringLiteral("bob"));
    QCOMPARE(messageSpy.at(0).at(1).toString(), QStringLiteral("你好，alice"));
    QVERIFY(!messageSpy.at(0).at(2).toString().isEmpty());

    // 发送私聊：发送者回显也走 privateMessageReceived，而不是 messageReceived
    QVERIFY(alice.sendPrivateMessage(QStringLiteral("bob"), QStringLiteral("悄悄话")));
    QVERIFY(waitFor([&privateSpy] { return privateSpy.count() == 1; }));
    QCOMPARE(privateSpy.at(0).at(0).toString(), QStringLiteral("alice"));
    QCOMPARE(privateSpy.at(0).at(1).toString(), QStringLiteral("bob"));
    QCOMPARE(privateSpy.at(0).at(2).toString(), QStringLiteral("悄悄话"));
    QJsonObject bobPrivate;
    QVERIFY(bob.waitForType(QStringLiteral("private"), 3000, &bobPrivate));
    QCOMPARE(bobPrivate.value(QStringLiteral("sender")).toString(), QStringLiteral("alice"));
    QCOMPARE(bobPrivate.value(QStringLiteral("to")).toString(), QStringLiteral("bob"));
    QCOMPARE(bobPrivate.value(QStringLiteral("text")).toString(), QStringLiteral("悄悄话"));
    QTest::qWait(120);
    QCOMPARE(messageSpy.count(), 1);

    // 本地参数校验
    QVERIFY(!alice.sendMessage(QStringLiteral("   ")));
    QVERIFY(!alice.sendPrivateMessage(QStringLiteral("bob"), QStringLiteral("   ")));
    QVERIFY(alice.sendPrivateMessage(QStringLiteral("nobody"), QStringLiteral("在吗")));
    QVERIFY(waitFor([&errorSpy] { return errorSpy.count() == 1; }));
    QVERIFY(errorSpy.at(0).at(0).toString().contains(QStringLiteral("不在线")));

    // 主动退出：不触发 disconnectedFromServer；对端收到 USER_LEFT
    alice.disconnectFromServer();
    QCOMPARE(alice.state(), ChatClient::State::Disconnected);
    QJsonObject left;
    QVERIFY(bob.waitForType(QStringLiteral("user_left"), 3000, &left));
    QCOMPARE(left.value(QStringLiteral("username")).toString(), QStringLiteral("alice"));
    QTest::qWait(120);
    QCOMPARE(disconnectSpy.count(), 0);

    // 重新连接
    QVERIFY(alice.connectToServer(QStringLiteral("127.0.0.1"), port, QStringLiteral("alice"), &error));
    QVERIFY(waitFor([&alice] { return alice.state() == ChatClient::State::LoggedIn; }));
    QCOMPARE(loginSpy.count(), 2);
    QVERIFY(waitFor([&alice] { return alice.users().size() == 2; }));
    QVERIFY(bob.waitForType(QStringLiteral("user_joined"), 3000, &left));
    QCOMPARE(left.value(QStringLiteral("username")).toString(), QStringLiteral("alice"));

    // 非法参数在本地就被拒绝，不进入 Connecting
    ChatClient invalid;
    QVERIFY(!invalid.connectToServer(QStringLiteral("127.0.0.1"), port, QStringLiteral("bad name"),
                                     &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(invalid.state(), ChatClient::State::Disconnected);
    QVERIFY(!invalid.connectToServer(QString(), port, QStringLiteral("smart"), &error));

    // 服务器关闭：ChatClient 带着 shutdown 文本进入 Disconnected
    server.stop();
    QVERIFY(waitFor([&alice] { return alice.state() == ChatClient::State::Disconnected; }));
    QCOMPARE(disconnectSpy.count(), 1);
    QVERIFY(disconnectSpy.at(0).at(0).toString().contains(QStringLiteral("服务器已停止")));
}

void ChatTests::testChatClientConnectionFailureAndTimeout()
{
    QString error;

    // 1) 连接被拒绝（端口已关闭）
    {
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        const quint16 deadPort = probe.serverPort();
        probe.close();

        ChatClient client;
        QSignalSpy failed(&client, &ChatClient::connectionFailed);
        QSignalSpy loginFailed(&client, &ChatClient::loginFailed);
        QVERIFY(client.connectToServer(QStringLiteral("127.0.0.1"), deadPort,
                                       QStringLiteral("alice"), &error));
        QVERIFY(waitFor([&failed] { return failed.count() == 1; }, 5000));
        QVERIFY(failed.at(0).at(0).toString().contains(QStringLiteral("无法连接")));
        QCOMPARE(loginFailed.count(), 0);
        QCOMPARE(client.state(), ChatClient::State::Disconnected);
    }

    // 2) 服务器接受 TCP 但一直不回应登录：触发登录超时
    {
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost, 0));
        const quint16 silentPort = silent.serverPort();
        QList<QTcpSocket *> accepted;
        QObject::connect(&silent, &QTcpServer::newConnection, &silent, [&silent, &accepted] {
            while (QTcpSocket *socket = silent.nextPendingConnection())
                accepted.append(socket);
        });

        ChatClient client;
        client.setTimeoutMs(350);
        QSignalSpy failed(&client, &ChatClient::loginFailed);
        QSignalSpy connFailed(&client, &ChatClient::connectionFailed);
        QVERIFY(client.connectToServer(QStringLiteral("127.0.0.1"), silentPort,
                                       QStringLiteral("alice"), &error));
        QVERIFY(waitFor([&failed] { return failed.count() == 1; }, 3000));
        QVERIFY(failed.at(0).at(0).toString().contains(QStringLiteral("超时")));
        QCOMPARE(connFailed.count(), 0);
        QCOMPARE(client.state(), ChatClient::State::Disconnected);
        qDeleteAll(accepted);
        accepted.clear();
    }
}

void ChatTests::testGuiClientSmoke()
{
    ServerWindow serverWindow;
    QString error;
    QVERIFY2(serverWindow.chatServer()->start(0, &error), qPrintable(error));
    const quint16 port = serverWindow.chatServer()->port();
    serverWindow.show();

    ClientWindow c1;
    ClientWindow c2;
    ClientWindow c3;
    c1.show();
    c2.show();
    c3.show();

    // 事件循环心跳：整个交互过程中 QTimer 应持续触发，证明界面线程没有被网络操作阻塞
    int ticks = 0;
    QTimer ticker;
    ticker.setInterval(10);
    QObject::connect(&ticker, &QTimer::timeout, &ticker, [&ticks] { ++ticks; });
    ticker.start();

    QVERIFY(c1.beginLogin(QStringLiteral("127.0.0.1"), port, QStringLiteral("alice")));
    QVERIFY(c2.beginLogin(QStringLiteral("127.0.0.1"), port, QStringLiteral("bob")));
    QVERIFY(waitFor([&c1, &c2] {
        return c1.client()->state() == ChatClient::State::LoggedIn
               && c2.client()->state() == ChatClient::State::LoggedIn;
    }, 4000));

    auto *stack1 = c1.findChild<QStackedWidget *>(QStringLiteral("stack"));
    auto *stack2 = c2.findChild<QStackedWidget *>(QStringLiteral("stack"));
    auto *stack3 = c3.findChild<QStackedWidget *>(QStringLiteral("stack"));
    auto *status1 = c1.findChild<QLabel *>(QStringLiteral("loginStatus"));
    auto *status2 = c2.findChild<QLabel *>(QStringLiteral("loginStatus"));
    auto *status3 = c3.findChild<QLabel *>(QStringLiteral("loginStatus"));
    auto *list1 = c1.findChild<QListWidget *>(QStringLiteral("userList"));
    auto *list2 = c2.findChild<QListWidget *>(QStringLiteral("userList"));
    auto *msg1 = c1.findChild<QTextBrowser *>(QStringLiteral("messageView"));
    auto *msg2 = c2.findChild<QTextBrowser *>(QStringLiteral("messageView"));
    auto *combo1 = c1.findChild<QComboBox *>(QStringLiteral("targetCombo"));
    auto *exit2 = c2.findChild<QPushButton *>(QStringLiteral("exitButton"));
    auto *loginButton3 = c3.findChild<QPushButton *>(QStringLiteral("loginButton"));
    QVERIFY(stack1 && stack2 && stack3 && status1 && status2 && status3);
    QVERIFY(list1 && list2 && msg1 && msg2 && combo1 && exit2 && loginButton3);
    QCOMPARE(stack1->currentWidget()->objectName(), QStringLiteral("chatPage"));
    QCOMPARE(stack2->currentWidget()->objectName(), QStringLiteral("chatPage"));
    QCOMPARE(c1.findChild<QLabel *>(QStringLiteral("titleLabel"))->text(),
             QStringLiteral("罗彬的聊天室（2024414290324）"));

    QVERIFY(waitFor([list1, list2] { return list1->count() == 2 && list2->count() == 2; }));
    QVERIFY(waitFor([combo1] { return combo1->findData(QStringLiteral("bob")) >= 0; }));

    // 界面广播：两端都能看到，发送者显示为 alice
    c1.sendFromUi(QStringLiteral("界面广播测试"));
    QVERIFY(waitFor([msg1, msg2] {
        return msg1->toPlainText().contains(QStringLiteral("界面广播测试"))
               && msg2->toPlainText().contains(QStringLiteral("界面广播测试"));
    }));
    QVERIFY(msg2->toPlainText().contains(QStringLiteral("alice")));
    QVERIFY(msg1->toPlainText().contains(QStringLiteral("alice")));

    // 界面私聊：只有 bob 收到，标签区分我发给对方与对方发给我
    c1.sendFromUi(QStringLiteral("界面私聊测试"), QStringLiteral("bob"));
    QVERIFY(waitFor([msg1, msg2] {
        return msg1->toPlainText().contains(QStringLiteral("私聊（我 → bob）"))
               && msg2->toPlainText().contains(QStringLiteral("私聊（alice → 我）"));
    }));
    QVERIFY(msg1->toPlainText().contains(QStringLiteral("界面私聊测试")));
    QVERIFY(msg2->toPlainText().contains(QStringLiteral("界面私聊测试")));

    // HTML 转义：尖括号消息按普通文字显示，不会变成富文本标签
    c1.sendFromUi(QStringLiteral("<b>不加粗</b> & <script>alert(1)</script>"));
    QVERIFY(waitFor([msg1, msg2] {
        const QString plain = msg1->toPlainText();
        return plain.contains(QStringLiteral("<b>不加粗</b> & <script>alert(1)</script>"))
               && msg2->toPlainText().contains(
                   QStringLiteral("<b>不加粗</b> & <script>alert(1)</script>"));
    }));
    QVERIFY(!msg2->toHtml().contains(QStringLiteral("font-weight:600\">不加粗")));

    // 第三个窗口用重复昵称登录：留在登录页并内联显示“已被使用”
    QVERIFY(c3.beginLogin(QStringLiteral("127.0.0.1"), port, QStringLiteral("alice")));
    QVERIFY(waitFor([status3] { return status3->text().contains(QStringLiteral("已被使用")); }));
    QCOMPARE(stack3->currentWidget()->objectName(), QStringLiteral("loginPage"));
    QVERIFY(loginButton3->isEnabled());
    QCOMPARE(c3.client()->state(), ChatClient::State::Disconnected);
    QVERIFY(waitFor([list1] { return list1->count() == 2; }));

    // 客户端点击“退出”：回到登录页，另一个客户端的列表同步减少
    exit2->click();
    QCOMPARE(c2.client()->state(), ChatClient::State::Disconnected);
    QCOMPARE(stack2->currentWidget()->objectName(), QStringLiteral("loginPage"));
    QCOMPARE(status2->text(), QStringLiteral("已退出聊天室"));
    QVERIFY(waitFor([list1] { return list1->count() == 1; }));
    QCOMPARE(list1->item(0)->text(), QStringLiteral("alice（我）"));
    QCOMPARE(stack1->currentWidget()->objectName(), QStringLiteral("chatPage"));

    // 服务器状态栏
    auto *serverStatus = serverWindow.findChild<QLabel *>(QStringLiteral("statusLabel"));
    QVERIFY(serverStatus);
    QVERIFY(serverStatus->text().contains(QStringLiteral("运行中")));

    // 停止服务器：c1 自动回到登录页并显示原因，服务器状态变为已停止
    serverWindow.chatServer()->stop();
    QVERIFY(waitFor([&c1] { return c1.client()->state() == ChatClient::State::Disconnected; }));
    QCOMPARE(stack1->currentWidget()->objectName(), QStringLiteral("loginPage"));
    QVERIFY(status1->text().contains(QStringLiteral("服务器已停止")));
    QVERIFY(serverStatus->text().contains(QStringLiteral("已停止")));

    ticker.stop();
    qInfo() << "GUI 测试期间事件循环心跳触发次数:" << ticks;
    QVERIFY2(ticks > 10, "界面线程在网络交互期间没有持续处理事件循环");
}

int main(int argc, char **argv)
{
    // 自动化测试一律使用 offscreen，不弹出真实窗口
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    ChatTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "chattests.moc"
