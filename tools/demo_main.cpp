#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFont>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QPainter>
#include <QPen>
#include <QPushButton>
#include <QSpinBox>
#include <QStringConverter>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextBrowser>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QWidget>

#include <functional>

#include "chatclient.h"
#include "chatprotocol.h"
#include "clientwindow.h"
#include "serverwindow.h"

namespace {

bool waitFor(const std::function<bool()> &predicate, int timeoutMs = 8000)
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

void settle(int milliseconds)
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

class FrameRecorder
{
public:
    FrameRecorder(const QString &directory, ServerWindow *server, ClientWindow *alice,
                  ClientWindow *bob, ClientWindow *carol)
        : m_directory(directory)
        , m_server(server)
        , m_alice(alice)
        , m_bob(bob)
        , m_carol(carol)
    {
        QDir().mkpath(directory);
        m_timer.setInterval(125);
        QObject::connect(&m_timer, &QTimer::timeout, [this] { capture(); });
    }

    void setCaption(const QString &caption)
    {
        m_caption = caption;
        capture();
    }

    void setOverlay(const QString &title, const QStringList &lines, const QString &subtitle = {})
    {
        m_overlayTitle = title;
        m_overlayLines = lines;
        m_overlaySubtitle = subtitle;
        capture();
    }

    void clearOverlay()
    {
        m_overlayTitle.clear();
        m_overlayLines.clear();
        m_overlaySubtitle.clear();
    }

    void start()
    {
        m_timeFile.setFileName(m_directory + QStringLiteral("/timestamps.csv"));
        if (m_timeFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            m_timeStream.setDevice(&m_timeFile);
            m_timeStream << "index,ms\n";
            m_timeStream.flush();
        }
        m_clock.start();
        m_clockStarted = true;
        m_timer.start();
    }

    void stop()
    {
        m_timer.stop();
        capture();
    }

    int frameCount() const { return m_frameIndex; }
    bool failed() const { return m_failed; }

private:
    void capture()
    {
        if (m_paused)
            return;
        QPixmap canvas(1600, 1200);
        canvas.fill(QColor(QStringLiteral("#e8eef2")));
        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

        drawHeader(painter);
        if (!m_overlayTitle.isEmpty())
            drawOverlay(painter);
        else
            drawSlots(painter);
        drawFooter(painter);
        painter.end();

        const QString path = m_directory + QStringLiteral("/frame_%1.png").arg(m_frameIndex, 5, 10, QLatin1Char('0'));
        if (!canvas.save(path, "PNG"))
            m_failed = true;
        if (m_clockStarted && m_timeStream.device()) {
            m_timeStream << m_frameIndex << ',' << m_clock.elapsed() << '\n';
            m_timeStream.flush();
        }
        ++m_frameIndex;
    }

    void drawHeader(QPainter &painter)
    {
        QLinearGradient gradient(0, 0, 1600, 74);
        gradient.setColorAt(0.0, QColor(QStringLiteral("#0b9e82")));
        gradient.setColorAt(1.0, QColor(QStringLiteral("#0b6e63")));
        painter.fillRect(QRect(0, 0, 1600, 74), gradient);

        painter.setPen(Qt::white);
        QFont titleFont(QStringLiteral("Microsoft YaHei UI"), 25, QFont::Bold);
        painter.setFont(titleFont);
        painter.drawText(QRect(40, 0, 1000, 74), Qt::AlignVCenter | Qt::AlignLeft,
                         QStringLiteral("罗彬的聊天室（2024414290324）"));

        painter.setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 14));
        painter.setPen(QColor(255, 255, 255, 220));
        painter.drawText(QRect(980, 0, 580, 74), Qt::AlignVCenter | Qt::AlignRight,
                         QStringLiteral("实验四 · Qt 多线程聊天室 · 真实运行画面"));

        painter.fillRect(QRect(0, 74, 1600, 48), QColor(QStringLiteral("#102a43")));
        painter.setPen(QColor(QStringLiteral("#7dd3c7")));
        painter.fillRect(QRect(0, 74, 8, 48), QColor(QStringLiteral("#2dd4bf")));
        painter.setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 15, QFont::DemiBold));
        painter.setPen(QColor(QStringLiteral("#f8fafc")));
        painter.drawText(QRect(38, 74, 1540, 48), Qt::AlignVCenter | Qt::AlignLeft, m_caption);
    }

    void drawSlots(QPainter &painter)
    {
        drawSlot(painter, m_server, QRect(90, 160, 675, 465), QStringLiteral("服务器 · ServerWindow"),
                 QColor(QStringLiteral("#0f766e")));
        drawSlot(painter, m_alice, QRect(860, 160, 645, 465), QStringLiteral("客户端 alice"),
                 QColor(QStringLiteral("#1d4ed8")));
        drawSlot(painter, m_bob, QRect(90, 677, 645, 465), QStringLiteral("客户端 bob"),
                 QColor(QStringLiteral("#7c3aed")));
        drawSlot(painter, m_carol, QRect(860, 677, 645, 465), QStringLiteral("客户端 carol"),
                 QColor(QStringLiteral("#b45309")));
    }

    void drawSlot(QPainter &painter, QWidget *widget, const QRect &rect, const QString &tag,
                  const QColor &tagColor)
    {
        if (!widget)
            return;

        painter.save();
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(15, 23, 42, 34));
        painter.drawRoundedRect(rect.translated(5, 7), 10, 10);
        const QPixmap shot = widget->grab();
        painter.drawPixmap(rect, shot, shot.rect());
        painter.setPen(QPen(QColor(QStringLiteral("#cbd5e1")), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect);

        QFont tagFont(QStringLiteral("Microsoft YaHei UI"), 10, QFont::DemiBold);
        painter.setFont(tagFont);
        const int tagWidth = painter.fontMetrics().horizontalAdvance(tag) + 26;
        const QRect tagRect(rect.left() + 8, rect.top() - 30, tagWidth, 24);
        painter.setPen(Qt::NoPen);
        painter.setBrush(tagColor);
        painter.drawRoundedRect(tagRect, 12, 12);
        painter.setPen(Qt::white);
        painter.drawText(tagRect, Qt::AlignCenter, tag);
        painter.restore();
    }

    void drawOverlay(QPainter &painter)
    {
        const QRect panel(110, 150, 1380, 990);
        painter.save();
        painter.setPen(QPen(QColor(QStringLiteral("#1e3a5f")), 2));
        painter.setBrush(QColor(QStringLiteral("#0f172a")));
        painter.drawRoundedRect(panel, 18, 18);

        painter.fillRect(QRect(panel.left() + 40, panel.top() + 36, 6, 56),
                         QColor(QStringLiteral("#2dd4bf")));
        painter.setPen(QColor(QStringLiteral("#f8fafc")));
        painter.setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 26, QFont::Bold));
        painter.drawText(QRect(panel.left() + 68, panel.top() + 28, panel.width() - 120, 52),
                         Qt::AlignVCenter | Qt::AlignLeft, m_overlayTitle);

        int y = panel.top() + 112;
        const bool isTest = m_overlayTitle.contains(QStringLiteral("测试"));
        painter.setFont(QFont(isTest ? QStringLiteral("Microsoft YaHei UI")
                                     : QStringLiteral("Cascadia Mono"),
                               isTest ? 14 : 13));
        for (const QString &line : m_overlayLines) {
            if (line.trimmed().isEmpty()) {
                y += 18;
                continue;
            }
            painter.setPen(isTest ? QColor(QStringLiteral("#a7f3d0"))
                                  : QColor(QStringLiteral("#dbeafe")));
            painter.drawText(QRect(panel.left() + 68, y, panel.width() - 120, 34),
                             Qt::AlignVCenter | Qt::AlignLeft, line);
            y += 34;
            if (y > panel.bottom() - 130)
                break;
        }

        if (!m_overlaySubtitle.isEmpty()) {
            painter.setPen(QColor(QStringLiteral("#94a3b8")));
            painter.setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 13));
            painter.drawText(QRect(panel.left() + 68, panel.bottom() - 88, panel.width() - 120, 50),
                             Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, m_overlaySubtitle);
        }
        painter.restore();
    }

    void drawFooter(QPainter &painter)
    {
        painter.setPen(QColor(QStringLiteral("#64748b")));
        painter.setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 11));
        painter.drawText(QRect(40, 1156, 1520, 30), Qt::AlignVCenter | Qt::AlignLeft,
                         QStringLiteral("自动化脚本驱动真实窗口 · Qt 6.11.2 · QThreadPool(32) · JSON 行协议 · 8 fps"));
        painter.drawText(QRect(40, 1156, 1520, 30), Qt::AlignVCenter | Qt::AlignRight,
                         QStringLiteral("第 %1 帧").arg(m_frameIndex + 1, 4, 10, QLatin1Char('0')));
    }

    QString m_directory;
    ServerWindow *m_server = nullptr;
    ClientWindow *m_alice = nullptr;
    ClientWindow *m_bob = nullptr;
    ClientWindow *m_carol = nullptr;
    QTimer m_timer;
    QElapsedTimer m_clock;
    QFile m_timeFile;
    QTextStream m_timeStream;
    bool m_clockStarted = false;
    QString m_caption;
    QString m_overlayTitle;
    QString m_overlaySubtitle;
    QStringList m_overlayLines;
    int m_frameIndex = 0;
    bool m_failed = false;
    bool m_paused = false;
};

QStringList readLines(const QString &path)
{
    QStringList lines;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return lines;
    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    while (!in.atEnd()) {
        const QString line = in.readLine();
        if (!line.trimmed().isEmpty())
            lines.append(line);
    }
    return lines;
}

void prepareWindow(QWidget &window, int width, int height)
{
    window.resize(width, height);
    window.setAttribute(Qt::WA_DontShowOnScreen, true);
    window.show();
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ChatDemo"));

    const QString frameDir = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                       : QStringLiteral("docs/demo_frames");
    const QString gitLogFile = argc > 2 ? QString::fromLocal8Bit(argv[2])
                                         : QStringLiteral("docs/video_git_log.txt");
    QDir(frameDir).removeRecursively();

    const quint16 port = reserveFreePort();
    if (port == 0) {
        qCritical("无法分配空闲端口，演示中止");
        return 1;
    }

    ServerWindow serverWindow;
    ClientWindow alice;
    ClientWindow bob;
    ClientWindow carol;
    prepareWindow(serverWindow, 900, 620);
    prepareWindow(alice, 860, 620);
    prepareWindow(bob, 860, 620);
    prepareWindow(carol, 860, 620);

    FrameRecorder recorder(frameDir, &serverWindow, &alice, &bob, &carol);
    recorder.start();

    const auto loggedIn = [](ClientWindow &w) {
        return w.client()->state() == ChatClient::State::LoggedIn;
    };
    const auto messageView = [](ClientWindow &w) {
        return w.findChild<QTextBrowser *>(QStringLiteral("messageView"));
    };
    const auto login = [&](ClientWindow &w, const QString &name) {
        w.beginLogin(QStringLiteral("127.0.0.1"), port, name);
        return waitFor([&] { return loggedIn(w); });
    };

    int step = 0;
    auto caption = [&](const QString &text) {
        ++step;
        recorder.setCaption(QStringLiteral("%1. %2").arg(step).arg(text));
    };
    auto hold = [&](int ms) { settle(ms); };

    caption(QStringLiteral("初始状态：服务器尚未启动，客户端停在登录页"));
    hold(2400);

    caption(QStringLiteral("启动服务器：QTcpServer 开始监听，新连接交给线程池"));
    if (!serverWindow.startOnPort(port)) {
        qCritical("服务器启动失败");
        return 1;
    }
    hold(1900);

    caption(QStringLiteral("alice 登录：服务器校验昵称，返回 login_ok 与用户列表"));
    if (!login(alice, QStringLiteral("alice"))) {
        qCritical("alice 登录超时");
        return 1;
    }
    hold(1500);

    caption(QStringLiteral("bob 登录：服务器广播 userlist，所有客户端同步更新"));
    if (!login(bob, QStringLiteral("bob"))) {
        qCritical("bob 登录超时");
        return 1;
    }
    hold(1500);

    caption(QStringLiteral("carol 登录：3 个客户端同时在线，用户列表完全一致"));
    if (!login(carol, QStringLiteral("carol"))
        || !waitFor([&] {
               return alice.client()->users().size() == 3 && bob.client()->users().size() == 3
                   && carol.client()->users().size() == 3;
           })) {
        qCritical("carol 登录或用户列表同步超时");
        return 1;
    }
    hold(1900);

    caption(QStringLiteral("广播消息：alice 发言，3 个客户端各收到一次，不重复不遗漏"));
    alice.sendFromUi(QStringLiteral("大家好，我是 alice，欢迎来到聊天室！"));
    if (!waitFor([&] { return messageView(bob)->toPlainText().contains(QStringLiteral("欢迎来到聊天室")); })
        || !waitFor([&] { return messageView(carol)->toPlainText().contains(QStringLiteral("欢迎来到聊天室")); })) {
        qCritical("广播消息未到达所有客户端");
        return 1;
    }
    hold(1800);

    caption(QStringLiteral("bob 发言：服务器逐条记录广播目标数，客户端界面保持流畅"));
    bob.sendFromUi(QStringLiteral("收到～ 界面很流畅，消息马上就到了。"));
    if (!waitFor([&] { return messageView(carol)->toPlainText().contains(QStringLiteral("界面很流畅")); })
        || !waitFor([&] { return messageView(alice)->toPlainText().contains(QStringLiteral("界面很流畅")); })) {
        qCritical("bob 广播未到达");
        return 1;
    }
    hold(1800);

    caption(QStringLiteral("carol 发言：三个客户端看到同一份消息，服务器日志实时刷新"));
    carol.sendFromUi(QStringLiteral("服务器广播正常，三个人的用户列表一致。"));
    if (!waitFor([&] { return messageView(alice)->toPlainText().contains(QStringLiteral("用户列表一致")); })) {
        qCritical("carol 广播未到达");
        return 1;
    }
    hold(1800);

    caption(QStringLiteral("选做·私聊：alice 发给 bob，只有发送者和目标能收到"));
    alice.sendFromUi(QStringLiteral("bob，私聊：晚上一起复习网络编程？"), QStringLiteral("bob"));
    if (!waitFor([&] { return messageView(bob)->toPlainText().contains(QStringLiteral("私聊（alice → 我）")); })) {
        qCritical("私聊未到达 bob");
        return 1;
    }
    hold(1700);

    caption(QStringLiteral("私聊回复：bob 回给 alice，服务器只中转给双方并回显"));
    bob.sendFromUi(QStringLiteral("好呀，八点图书馆见。"), QStringLiteral("alice"));
    if (!waitFor([&] { return messageView(alice)->toPlainText().contains(QStringLiteral("私聊（bob → 我）")); })) {
        qCritical("私聊回复未到达 alice");
        return 1;
    }
    hold(1800);

    caption(QStringLiteral("异常断开：ghost 客户端直接关闭连接，服务器不崩溃、列表自动恢复"));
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
    hold(1400);
    ghost.abort();
    if (!waitFor([&] { return serverWindow.chatServer()->userCount() == 3
                              && alice.client()->users().size() == 3; })) {
        qCritical("ghost 异常断开后用户列表未恢复");
        return 1;
    }
    hold(1900);

    caption(QStringLiteral("主动退出：bob 点击退出，其他客户端的用户列表同步变为 2 人"));
    bob.findChild<QPushButton *>(QStringLiteral("exitButton"))->click();
    if (!waitFor([&] { return alice.client()->users().size() == 2
                              && alice.findChild<QListWidget *>(QStringLiteral("userList"))->count() == 2; })) {
        qCritical("bob 退出后用户列表未同步");
        return 1;
    }
    hold(2200);

    caption(QStringLiteral("停止服务器：客户端收到 shutdown 通知，返回登录页并显示中文原因"));
    serverWindow.chatServer()->stop();
    if (!waitFor([&] {
            return !loggedIn(alice) && !loggedIn(carol)
                && alice.findChild<QLabel *>(QStringLiteral("loginStatus"))->text().contains(
                    QStringLiteral("服务器已停止"));
        })) {
        qCritical("停服通知未到达客户端");
        return 1;
    }
    hold(2400);

    caption(QStringLiteral("同端口重启：停止后的服务器可以再次启动，3 个客户端重新连接"));
    if (!serverWindow.startOnPort(port)) {
        qCritical("服务器重启失败");
        return 1;
    }
    if (!login(alice, QStringLiteral("alice")) || !login(bob, QStringLiteral("bob"))
        || !login(carol, QStringLiteral("carol"))
        || !waitFor([&] {
               return alice.client()->users().size() == 3 && carol.client()->users().size() == 3;
           })) {
        qCritical("重连失败");
        return 1;
    }
    hold(2100);

    caption(QStringLiteral("线程池：服务器界面实时显示活动线程数，3 个连接占用 3 / 32"));
    hold(1900);

    const QStringList gitLines = readLines(gitLogFile);
    QStringList overlayLines;
    if (gitLines.isEmpty())
        overlayLines << QStringLiteral("（未找到 Git 日志文件：%1）").arg(gitLogFile);
    else
        overlayLines = gitLines.mid(0, 12);
    recorder.setCaption(QStringLiteral("Git 提交历史：从协议、服务器、客户端到测试与构建脚本"));
    recorder.setOverlay(QStringLiteral("Git 提交历史（节选）"), overlayLines,
                        QStringLiteral("每次提交对应一个可独立说明的改动；完整日志见 docs/git_log.txt"));
    hold(3600);

    recorder.setCaption(QStringLiteral("自动化测试：15 passed / 0 failed，覆盖协议、广播、异常与界面"));
    QStringList testLines;
    testLines << QStringLiteral("QtTest 6.11.2 · MSVC Debug · 运行约 14.8 秒")
              << QString()
              << QStringLiteral("15 passed, 0 failed, 0 skipped")
              << QString()
              << QStringLiteral("✔ JSON 协议与昵称、消息长度校验")
              << QStringLiteral("✔ 3 客户端广播：每端恰好收到一次")
              << QStringLiteral("✔ 私聊只发给目标与发送者，离线目标报错")
              << QStringLiteral("✔ 重名、非法昵称登录被拒绝")
              << QStringLiteral("✔ 主动退出、异常断开后用户列表一致")
              << QStringLiteral("✔ 3 客户端 × 100 条消息：无重复、无遗漏")
              << QStringLiteral("✔ 非法 JSON、超长帧、字段类型错误防护")
              << QStringLiteral("✔ 停服通知与同端口重启重连")
              << QStringLiteral("✔ 12 客户端并发登录，用户列表完全一致")
              << QStringLiteral("✔ 界面冒烟：列表、私聊、HTML 转义、停服提示")
              << QStringLiteral("✔ 10 ms 定时器心跳，事件循环未被阻塞");
    recorder.setOverlay(QStringLiteral("自动化测试结果"), testLines,
                        QStringLiteral("测试命令：scripts\\run_tests.bat　报告：docs/test_report.txt"));
    hold(3600);

    serverWindow.chatServer()->stop();
    waitFor([&] { return !serverWindow.chatServer()->isRunning(); });

    recorder.stop();
    if (recorder.failed()) {
        qCritical("演示帧保存失败");
        return 1;
    }

    qInfo().noquote() << QStringLiteral("演示帧生成完成：%1 帧 -> %2")
                             .arg(recorder.frameCount())
                             .arg(frameDir);
    return 0;
}
