#include "serverwindow.h"

#include <QCloseEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>

namespace {
const char *kWindowStyle = R"(
QWidget#serverRoot { background: #f2f5f7; }
QWidget#banner { background: #0b9e82; border-radius: 8px; }
QLabel#bannerTitle { color: white; font-size: 24px; font-weight: 700; }
QLabel#bannerSub { color: #d9fff6; font-size: 12px; }
QFrame#controlCard { background: white; border: 1px solid #dbe4ea; border-radius: 10px; }
QPushButton { min-height: 32px; padding: 0 16px; border-radius: 6px; border: 1px solid #c7d3dc;
              background: white; color: #1f2d3a; font-weight: 600; }
QPushButton:hover { background: #eef6f4; border-color: #0b9e82; }
QPushButton:disabled { color: #9aa8b5; background: #f3f5f7; border-color: #dde4e9; }
QPushButton#startButton { background: #0b9e82; color: white; border-color: #0b9e82; }
QPushButton#startButton:hover { background: #0a8a72; }
QPushButton#startButton:disabled { background: #b7d9d2; border-color: #b7d9d2; color: #f1fffb; }
QPushButton#stopButton { color: #b42318; border-color: #f0b4ad; }
QPushButton#stopButton:disabled { color: #b6b6b6; border-color: #e2e2e2; background: #f3f5f7; }
QSpinBox { min-height: 30px; min-width: 92px; padding: 0 6px; border: 1px solid #c7d3dc; border-radius: 6px; background: white; }
QTextEdit#logView { background: #101820; color: #d6e6df; border: 1px solid #1f2d3a; border-radius: 8px;
                    font-family: "Cascadia Mono", "Consolas", "Microsoft YaHei UI"; font-size: 12px; padding: 8px; }
)";
}

ServerWindow::ServerWindow(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("serverRoot"));
    setWindowTitle(QStringLiteral("聊天室服务器 - 罗彬（2024414290324）"));
    resize(900, 620);
    setStyleSheet(QString::fromLatin1(kWindowStyle));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 18, 18, 16);
    root->setSpacing(12);

    auto *banner = new QWidget(this);
    banner->setObjectName(QStringLiteral("banner"));
    banner->setFixedHeight(74);
    auto *bannerLayout = new QHBoxLayout(banner);
    bannerLayout->setContentsMargins(20, 0, 20, 0);
    auto *title = new QLabel(QStringLiteral("聊天室服务器"), banner);
    title->setObjectName(QStringLiteral("bannerTitle"));
    auto *sub = new QLabel(QStringLiteral("多线程 · 线程池 · JSON 协议"), banner);
    sub->setObjectName(QStringLiteral("bannerSub"));
    bannerLayout->addWidget(title);
    bannerLayout->addSpacing(14);
    bannerLayout->addWidget(sub, 0, Qt::AlignBottom | Qt::AlignVCenter);
    bannerLayout->addStretch();
    root->addWidget(banner);

    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("controlCard"));
    auto *cardLayout = new QHBoxLayout(card);
    cardLayout->setContentsMargins(16, 12, 16, 12);
    cardLayout->setSpacing(10);

    auto *portLabel = new QLabel(QStringLiteral("监听端口："), card);
    m_portSpin = new QSpinBox(card);
    m_portSpin->setObjectName(QStringLiteral("portSpin"));
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(8888);
    m_startButton = new QPushButton(QStringLiteral("启动服务器"), card);
    m_startButton->setObjectName(QStringLiteral("startButton"));
    m_stopButton = new QPushButton(QStringLiteral("停止服务器"), card);
    m_stopButton->setObjectName(QStringLiteral("stopButton"));
    m_clearButton = new QPushButton(QStringLiteral("清空日志"), card);
    m_clearButton->setObjectName(QStringLiteral("clearButton"));
    m_statusBadge = new QLabel(card);
    m_statusBadge->setObjectName(QStringLiteral("statusLabel"));

    cardLayout->addWidget(portLabel);
    cardLayout->addWidget(m_portSpin);
    cardLayout->addWidget(m_startButton);
    cardLayout->addWidget(m_stopButton);
    cardLayout->addWidget(m_clearButton);
    cardLayout->addStretch();
    cardLayout->addWidget(m_statusBadge);
    root->addWidget(card);

    auto *statsRow = new QHBoxLayout();
    statsRow->setContentsMargins(4, 0, 4, 0);
    m_userLabel = new QLabel(this);
    m_userLabel->setObjectName(QStringLiteral("userLabel"));
    m_userLabel->setStyleSheet(QStringLiteral("color:#334e68;font-weight:600;"));
    m_sessionLabel = new QLabel(this);
    m_sessionLabel->setObjectName(QStringLiteral("sessionLabel"));
    m_sessionLabel->setStyleSheet(QStringLiteral("color:#334e68;font-weight:600;"));
    m_threadLabel = new QLabel(this);
    m_threadLabel->setObjectName(QStringLiteral("threadLabel"));
    m_threadLabel->setStyleSheet(QStringLiteral("color:#334e68;font-weight:600;"));
    statsRow->addWidget(m_userLabel);
    statsRow->addSpacing(22);
    statsRow->addWidget(m_sessionLabel);
    statsRow->addSpacing(22);
    statsRow->addWidget(m_threadLabel);
    statsRow->addStretch();
    root->addLayout(statsRow);

    m_logView = new QTextEdit(this);
    m_logView->setObjectName(QStringLiteral("logView"));
    m_logView->setReadOnly(true);
    m_logView->setLineWrapMode(QTextEdit::NoWrap);
    m_logView->document()->setMaximumBlockCount(3000);
    m_logView->setPlaceholderText(QStringLiteral("服务器日志将在这里实时显示……"));
    root->addWidget(m_logView, 1);

    auto *footer = new QLabel(QStringLiteral("说明：每条日志均带时间戳与级别，并同步追加写入 logs/server_*.log；"
                                             "线程池默认最多 32 个连接线程。"),
                              this);
    footer->setObjectName(QStringLiteral("footerLabel"));
    footer->setStyleSheet(QStringLiteral("color:#64748b;font-size:11px;"));
    root->addWidget(footer);

    connect(&m_server, &ChatServer::logLine, this, &ServerWindow::onLogLine);
    connect(&m_server, &ChatServer::runningChanged, this, &ServerWindow::onRunningChanged);
    connect(&m_server, &ChatServer::userCountChanged, this, &ServerWindow::updateCounts);
    connect(&m_server, &ChatServer::sessionCountChanged, this, &ServerWindow::updateCounts);
    connect(m_startButton, &QPushButton::clicked, this, &ServerWindow::onStartClicked);
    connect(m_stopButton, &QPushButton::clicked, this, &ServerWindow::onStopClicked);
    connect(m_clearButton, &QPushButton::clicked, this, &ServerWindow::onClearClicked);

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setInterval(500);
    connect(m_refreshTimer, &QTimer::timeout, this, &ServerWindow::refreshThreadStats);
    m_refreshTimer->start();

    updateStatusUi();
    updateCounts();
    refreshThreadStats();
}

bool ServerWindow::startOnPort(quint16 port)
{
    m_portSpin->setValue(port);
    onStartClicked();
    return m_server.isRunning();
}

void ServerWindow::onStartClicked()
{
    m_lastStartError.clear();
    const quint16 port = static_cast<quint16>(m_portSpin->value());
    QString error;
    if (!m_server.start(port, &error)) {
        m_lastStartError = error;
        m_statusBadge->setText(QStringLiteral("● 启动失败，详见日志"));
        m_statusBadge->setStyleSheet(QStringLiteral("color:#b42318;font-weight:700;"));
        return;
    }
    updateStatusUi();
    refreshThreadStats();
}

void ServerWindow::onStopClicked()
{
    m_lastStartError.clear();
    m_server.stop();
    updateStatusUi();
    refreshThreadStats();
}

void ServerWindow::onClearClicked()
{
    m_logView->clear();
}

void ServerWindow::onLogLine(const QString &line)
{
    m_logView->append(line);
    QScrollBar *bar = m_logView->verticalScrollBar();
    bar->setValue(bar->maximum());
}

void ServerWindow::onRunningChanged(bool running)
{
    Q_UNUSED(running);
    updateStatusUi();
    refreshThreadStats();
}

void ServerWindow::updateStatusUi()
{
    const bool running = m_server.isRunning();
    m_startButton->setEnabled(!running);
    m_stopButton->setEnabled(running);
    m_portSpin->setEnabled(!running);
    if (running) {
        m_statusBadge->setText(QStringLiteral("● 服务器运行中  0.0.0.0:%1").arg(m_server.port()));
        m_statusBadge->setStyleSheet(QStringLiteral("color:#0b9e82;font-weight:700;"));
    } else if (m_lastStartError.isEmpty()) {
        m_statusBadge->setText(QStringLiteral("● 服务器已停止"));
        m_statusBadge->setStyleSheet(QStringLiteral("color:#64748b;font-weight:700;"));
    }
}

void ServerWindow::updateCounts()
{
    m_userLabel->setText(QStringLiteral("在线用户：%1 人").arg(m_server.userCount()));
    m_sessionLabel->setText(QStringLiteral("活动连接：%1 个").arg(m_server.sessionCount()));
}

void ServerWindow::refreshThreadStats()
{
    m_threadLabel->setText(QStringLiteral("线程池工作线程：%1 / %2")
                               .arg(m_server.activeThreadCount())
                               .arg(m_server.maxThreadCount()));
}

void ServerWindow::closeEvent(QCloseEvent *event)
{
    m_refreshTimer->stop();
    m_server.stop();
    event->accept();
}
