#include "serverwindow.h"

#include <QCloseEvent>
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
QWidget#serverRoot { background: #ffffff; color: #1f1f1f; }
QLabel { color: #1f1f1f; }
QPushButton { background: #f4f4f4; color: #1f1f1f; border: 1px solid #9aa5b1; border-radius: 4px;
              min-height: 26px; padding: 2px 14px; }
QPushButton:hover { background: #e8f5f1; border-color: #0b9e82; }
QPushButton:disabled { background: #f2f2f2; color: #999999; border-color: #c8cdd3; }
QSpinBox { background: #ffffff; color: #1f1f1f; border: 1px solid #9aa5b1; border-radius: 3px;
           min-height: 24px; min-width: 72px; padding: 2px 6px; }
QSpinBox:disabled { background: #f2f2f2; color: #888888; }
QTextEdit#logView { background: #ffffff; color: #1f1f1f; border: 1px solid #9aa5b1;
                    font-family: "Consolas", "Microsoft YaHei UI"; font-size: 12px; padding: 4px; }
QLabel#userLabel, QLabel#sessionLabel, QLabel#threadLabel { color: #555555; font-size: 12px; }
)";
}

ServerWindow::ServerWindow(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("serverRoot"));
    setWindowTitle(QStringLiteral("聊天室服务器 - 罗彬（2024414290324）"));
    resize(800, 560);
    setStyleSheet(QString::fromLatin1(kWindowStyle));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    auto *controlRow = new QHBoxLayout();
    controlRow->setSpacing(6);
    auto *portLabel = new QLabel(QStringLiteral("端口："), this);
    m_portSpin = new QSpinBox(this);
    m_portSpin->setObjectName(QStringLiteral("portSpin"));
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(8888);
    m_portSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_portSpin->setFixedWidth(78);
    m_startButton = new QPushButton(QStringLiteral("启动服务器"), this);
    m_startButton->setObjectName(QStringLiteral("startButton"));
    m_stopButton = new QPushButton(QStringLiteral("停止服务器"), this);
    m_stopButton->setObjectName(QStringLiteral("stopButton"));
    m_clearButton = new QPushButton(QStringLiteral("清空日志"), this);
    m_clearButton->setObjectName(QStringLiteral("clearButton"));
    m_statusBadge = new QLabel(this);
    m_statusBadge->setObjectName(QStringLiteral("statusLabel"));
    m_statusBadge->setStyleSheet(QStringLiteral("font-weight:600;"));
    controlRow->addWidget(portLabel);
    controlRow->addWidget(m_portSpin);
    controlRow->addWidget(m_startButton);
    controlRow->addWidget(m_stopButton);
    controlRow->addWidget(m_clearButton);
    controlRow->addStretch(1);
    controlRow->addWidget(m_statusBadge);
    root->addLayout(controlRow);

    auto *logHeaderRow = new QHBoxLayout();
    logHeaderRow->setSpacing(10);
    auto *logLabel = new QLabel(QStringLiteral("服务器日志"), this);
    m_userLabel = new QLabel(this);
    m_userLabel->setObjectName(QStringLiteral("userLabel"));
    m_sessionLabel = new QLabel(this);
    m_sessionLabel->setObjectName(QStringLiteral("sessionLabel"));
    m_threadLabel = new QLabel(this);
    m_threadLabel->setObjectName(QStringLiteral("threadLabel"));
    logHeaderRow->addWidget(logLabel);
    logHeaderRow->addStretch(1);
    logHeaderRow->addWidget(m_userLabel);
    logHeaderRow->addWidget(m_sessionLabel);
    logHeaderRow->addWidget(m_threadLabel);
    root->addLayout(logHeaderRow);

    m_logView = new QTextEdit(this);
    m_logView->setObjectName(QStringLiteral("logView"));
    m_logView->setReadOnly(true);
    m_logView->setLineWrapMode(QTextEdit::NoWrap);
    m_logView->document()->setMaximumBlockCount(3000);
    m_logView->setPlaceholderText(QStringLiteral("服务器日志将在这里实时显示……"));
    root->addWidget(m_logView, 1);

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
        m_statusBadge->setText(QStringLiteral("启动失败，详见日志"));
        m_statusBadge->setStyleSheet(QStringLiteral("color:#b42318;font-weight:600;"));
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
        m_statusBadge->setText(QStringLiteral("服务器运行中  0.0.0.0:%1").arg(m_server.port()));
        m_statusBadge->setStyleSheet(QStringLiteral("color:#1f1f1f;font-weight:600;"));
    } else if (m_lastStartError.isEmpty()) {
        m_statusBadge->setText(QStringLiteral("服务器已停止"));
        m_statusBadge->setStyleSheet(QStringLiteral("color:#555555;font-weight:600;"));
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
