#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPixmap>
#include <QPushButton>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextBrowser>
#include <QThread>
#include <QTimer>
#include <QWidget>

#include <functional>

#include "chatclient.h"
#include "chatprotocol.h"
#include "clientwindow.h"
#include "serverwindow.h"

namespace {

bool waitFor(const std::function<bool()> &predicate, int timeoutMs = 6000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return true;
}

void settle(int milliseconds = 180)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
}

quint16 reserveFreePort()
{
    QTcpServer probe;
    if (!probe.listen(QHostAddress::LocalHost, 0))
        return 0;
    const quint16 port = probe.serverPort();
    probe.close();
    return port;
}

class ScreenshotSaver
{
public:
    explicit ScreenshotSaver(const QString &directory)
        : m_directory(directory)
    {
        QDir().mkpath(directory);
    }

    bool save(QWidget *widget, const QString &fileName)
    {
        settle(150);
        const QPixmap pixmap = widget->grab();
        const QString path = m_directory + QLatin1Char('/') + fileName;
        const bool ok = pixmap.save(path, "PNG");
        qInfo().noquote() << (ok ? "已生成截图：" : "截图保存失败：") << path;
        if (!ok)
            m_failed = true;
        return ok;
    }

    bool failed() const { return m_failed; }

private:
    QString m_directory;
    bool m_failed = false;
};

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    const QString outputDir = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                       : QStringLiteral("docs/screenshots");
    ScreenshotSaver shots(outputDir);

    const quint16 port = reserveFreePort();
    if (port == 0) {
        qCritical("无法分配空闲端口，截图中止");
        return 1;
    }

    // 1) 未连接状态下的登录页（用于展示界面布局）
    ClientWindow loginPreview;
    loginPreview.resize(800, 600);
    loginPreview.show();
    loginPreview.findChild<QLineEdit *>(QStringLiteral("ipEdit"))->setText(QStringLiteral("127.0.0.1"));
    loginPreview.findChild<QSpinBox *>(QStringLiteral("portSpin"))->setValue(port);
    loginPreview.findChild<QLineEdit *>(QStringLiteral("nickEdit"))->setText(QStringLiteral("luo"));
    shots.save(&loginPreview, QStringLiteral("01_login.png"));

    // 2) 启动服务器
    ServerWindow serverWindow;
    serverWindow.resize(800, 560);
    serverWindow.show();
    if (!serverWindow.startOnPort(port)) {
        qCritical("服务器启动失败，截图中止");
        return 1;
    }
    settle(200);

    // 3) 三个客户端依次登录
    ClientWindow luo;
    ClientWindow luoo;
    ClientWindow luooo;
    luo.resize(800, 600);
    luoo.resize(800, 600);
    luooo.resize(800, 600);
    luo.show();
    luoo.show();
    luooo.show();

    const auto loggedIn = [](ClientWindow &w) {
        return w.client()->state() == ChatClient::State::LoggedIn;
    };
    luo.beginLogin(QStringLiteral("127.0.0.1"), port, QStringLiteral("luo"));
    if (!waitFor([&] { return loggedIn(luo); })) {
        qCritical("luo 登录超时");
        return 1;
    }
    luoo.beginLogin(QStringLiteral("127.0.0.1"), port, QStringLiteral("luoo"));
    if (!waitFor([&] { return loggedIn(luoo); })) {
        qCritical("luoo 登录超时");
        return 1;
    }
    luooo.beginLogin(QStringLiteral("127.0.0.1"), port, QStringLiteral("luooo"));
    if (!waitFor([&] { return loggedIn(luooo) && luo.client()->users().size() == 3
                                      && luoo.client()->users().size() == 3
                                      && luooo.client()->users().size() == 3; })) {
        qCritical("luooo 登录或用户列表同步超时");
        return 1;
    }
    settle(300);

    // 4) 广播消息：三个客户端都能看到同一份内容
    luo.sendFromUi(QStringLiteral("你好"));
    if (!waitFor([&] {
            return luoo.findChild<QTextBrowser *>(QStringLiteral("messageView"))->toPlainText().contains(
                QStringLiteral("你好"));
        })) {
        qCritical("广播消息未到达 luoo");
        return 1;
    }
    luoo.sendFromUi(QStringLiteral("大家好"));
    if (!waitFor([&] {
            return luooo.findChild<QTextBrowser *>(QStringLiteral("messageView"))->toPlainText().contains(
                QStringLiteral("大家好"));
        })) {
        qCritical("广播消息未到达 luooo");
        return 1;
    }
    luooo.sendFromUi(QStringLiteral("天气如何，吃了没"));
    if (!waitFor([&] {
            return luo.findChild<QTextBrowser *>(QStringLiteral("messageView"))->toPlainText().contains(
                QStringLiteral("天气如何，吃了没"));
        })) {
        qCritical("广播消息未到达 luo");
        return 1;
    }
    settle(250);
    shots.save(&luo, QStringLiteral("02_chat_broadcast.png"));

    // 5) 私聊：只有发送者和目标收到，发送者有回显
    luo.sendFromUi(QStringLiteral("周末有空吗"), QStringLiteral("luoo"));
    if (!waitFor([&] {
            return luoo.findChild<QTextBrowser *>(QStringLiteral("messageView"))->toPlainText().contains(
                QStringLiteral("私聊（luo → 我）"));
        })) {
        qCritical("私聊未到达 luoo");
        return 1;
    }
    luoo.sendFromUi(QStringLiteral("有，去哪"), QStringLiteral("luo"));
    if (!waitFor([&] {
            return luo.findChild<QTextBrowser *>(QStringLiteral("messageView"))->toPlainText().contains(
                QStringLiteral("私聊（luoo → 我）"));
        })) {
        qCritical("私聊回复未到达 luo");
        return 1;
    }
    settle(250);
    shots.save(&luoo, QStringLiteral("03_chat_private.png"));

    // 6) 服务器运行日志
    shots.save(&serverWindow, QStringLiteral("04_server_running.png"));

    // 7) 重名登录被拒绝（内联提示，不弹模态框）
    ClientWindow duplicate;
    duplicate.resize(800, 600);
    duplicate.show();
    duplicate.beginLogin(QStringLiteral("127.0.0.1"), port, QStringLiteral("luoo"));
    if (!waitFor([&] {
            return duplicate.findChild<QLabel *>(QStringLiteral("loginStatus"))->text().contains(
                QStringLiteral("已被使用"));
        })) {
        qCritical("重名登录提示未出现");
        return 1;
    }
    settle(150);
    shots.save(&duplicate, QStringLiteral("05_login_duplicate.png"));

    // 8) 异常断开：用原始 Socket 登录后直接 abort，验证服务器不会崩溃、用户列表自洽
    QTcpSocket ghost;
    ghost.connectToHost(QHostAddress::LocalHost, port);
    if (!waitFor([&] { return ghost.state() == QAbstractSocket::ConnectedState; })) {
        qCritical("ghost 连接超时");
        return 1;
    }
    ghost.write(ChatProtocol::encode(ChatProtocol::makeLogin(QStringLiteral("ghost"))));
    ghost.flush();
    if (!waitFor([&] { return serverWindow.chatServer()->userCount() == 4; })) {
        qCritical("ghost 登录超时");
        return 1;
    }
    settle(120);
    ghost.abort();
    if (!waitFor([&] { return serverWindow.chatServer()->userCount() == 3
                                      && luo.client()->users().size() == 3; })) {
        qCritical("ghost 异常断开后用户列表未恢复");
        return 1;
    }
    settle(250);
    shots.save(&serverWindow, QStringLiteral("06_server_abnormal_disconnect.png"));

    // 9) 主动退出：luoo 离开后，其他人的用户列表立即更新
    if (!waitFor([&] {
            const auto list = luoo.findChild<QListWidget *>(QStringLiteral("userList"));
            return !list->findItems(QStringLiteral("luoo*"), Qt::MatchExactly).isEmpty();
        })) {
        qCritical("luoo 用户列表未就绪");
        return 1;
    }
    luoo.findChild<QPushButton *>(QStringLiteral("exitButton"))->click();
    if (!waitFor([&] {
            return luo.client()->users().size() == 2
                && luo.findChild<QListWidget *>(QStringLiteral("userList"))->count() == 2;
        })) {
        qCritical("luoo 退出后用户列表未同步");
        return 1;
    }
    settle(250);
    shots.save(&luo, QStringLiteral("07_after_user_left.png"));

    // 10) 停止服务器：客户端收到 shutdown，回到登录页并显示原因
    serverWindow.chatServer()->stop();
    if (!waitFor([&] {
            return !loggedIn(luo) && !loggedIn(luooo)
                && luo.findChild<QLabel *>(QStringLiteral("loginStatus"))->text().contains(
                    QStringLiteral("服务器已停止"));
        })) {
        qCritical("停服通知未到达客户端");
        return 1;
    }
    settle(200);
    shots.save(&luo, QStringLiteral("08_client_server_stopped.png"));
    shots.save(&serverWindow, QStringLiteral("09_server_stopped.png"));

    // 11) 连接失败：服务器已停止，再连接同一端口
    ClientWindow connectFail;
    connectFail.resize(800, 600);
    connectFail.show();
    connectFail.beginLogin(QStringLiteral("127.0.0.1"), port, QStringLiteral("luo"));
    if (!waitFor([&] {
            QLabel *status = connectFail.findChild<QLabel *>(QStringLiteral("loginStatus"));
            return status->text().contains(QStringLiteral("无法连接"))
                || status->text().contains(QStringLiteral("失败"));
        })) {
        qCritical("连接失败提示未出现");
        return 1;
    }
    settle(150);
    shots.save(&connectFail, QStringLiteral("10_connect_failed.png"));

    // 额外保存一张服务器日志，便于报告说明“客户端主动退出”
    settle(100);
    const bool ok = !shots.failed();
    qInfo().noquote() << (ok ? "全部截图生成完成" : "部分截图生成失败");
    return ok ? 0 : 1;
}
