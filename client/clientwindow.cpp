#include "clientwindow.h"

#include "chatprotocol.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace {
const char *kClientStyle = R"(
QWidget#clientRoot { background: #f2f5f7; }
QWidget#titleBanner { background: #0b9e82; border-radius: 8px; }
QLabel#bannerSub { color: #d9fff6; font-size: 12px; }
QFrame#loginCard { background: white; border: 1px solid #dbe4ea; border-radius: 14px; }
QLabel#cardTitle { font-size: 18px; font-weight: 700; color: #0f2e2a; }
QLabel#cardHint { color: #7b8794; font-size: 12px; }
QLineEdit, QSpinBox, QComboBox { border: 1px solid #c7d3dc; border-radius: 6px; min-height: 32px;
                                 padding: 0 8px; background: white; color: #1f2d3a; }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border: 1px solid #0b9e82; }
QLineEdit:disabled, QSpinBox:disabled { background: #f1f4f6; color: #8a97a3; }
QPushButton#loginButton, QPushButton#sendButton { background: #0b9e82; color: white; border: none;
                                                  border-radius: 6px; min-height: 34px; padding: 0 18px;
                                                  font-weight: 600; }
QPushButton#loginButton:hover, QPushButton#sendButton:hover { background: #0a8a72; }
QPushButton#loginButton:disabled, QPushButton#sendButton:disabled { background: #b7d9d2; color: #f1fffb; }
QPushButton#exitButton { background: white; color: #b42318; border: 1px solid #f0b4ad;
                         border-radius: 6px; min-height: 34px; padding: 0 18px; font-weight: 600; }
QPushButton#exitButton:hover { background: #fff3f1; }
QTextBrowser#messageView { background: white; border: 1px solid #dbe4ea; border-radius: 8px;
                           padding: 8px; font-size: 14px; }
QListWidget#userList { background: white; color: #1f2d3a; border: 1px solid #dbe4ea;
                       border-radius: 8px; padding: 4px; font-size: 14px; }
QListWidget#userList::item { padding: 6px 4px; border-radius: 4px; }
QListWidget#userList::item:selected { background: #dcf5ef; color: #0b5e50; }
QLabel#userCountLabel { color: #334e68; font-weight: 700; }
QLabel#chatStatus { color: #52606d; font-size: 12px; }
QLabel#loginStatus { font-size: 13px; }
)";

QString escapeHtml(const QString &text)
{
    return text.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
}
} // namespace

ClientWindow::ClientWindow(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("clientRoot"));
    setWindowTitle(QStringLiteral("聊天室客户端 - 罗彬（2024414290324）"));
    resize(860, 620);
    setStyleSheet(QString::fromLatin1(kClientStyle));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 14, 14, 14);
    root->setSpacing(12);

    auto *banner = new QWidget(this);
    banner->setObjectName(QStringLiteral("titleBanner"));
    auto *bannerLayout = new QHBoxLayout(banner);
    bannerLayout->setContentsMargins(22, 0, 22, 0);
    bannerLayout->setSpacing(10);
    auto *title = new QLabel(QStringLiteral("罗彬的聊天室（2024414290324）"), banner);
    title->setObjectName(QStringLiteral("titleLabel"));
    title->setStyleSheet(QStringLiteral("color:white;font-size:26px;font-weight:700;"));
    auto *sub = new QLabel(QStringLiteral("Qt 多线程聊天室 · 实验四"), banner);
    sub->setObjectName(QStringLiteral("bannerSub"));
    sub->setStyleSheet(QStringLiteral("color:#d9fff6;font-size:12px;"));
    bannerLayout->addWidget(title);
    bannerLayout->addStretch();
    bannerLayout->addWidget(sub, 0, Qt::AlignBottom | Qt::AlignVCenter);
    banner->setMinimumHeight(70);
    root->addWidget(banner);

    m_stack = new QStackedWidget(this);
    m_stack->setObjectName(QStringLiteral("stack"));
    root->addWidget(m_stack, 1);

    // ---------------- 登录页 ----------------
    m_loginPage = new QWidget(m_stack);
    m_loginPage->setObjectName(QStringLiteral("loginPage"));
    auto *loginOuter = new QVBoxLayout(m_loginPage);
    loginOuter->setContentsMargins(0, 0, 0, 0);
    loginOuter->addStretch(1);
    auto *cardRow = new QHBoxLayout();
    cardRow->addStretch(1);
    auto *card = new QFrame(m_loginPage);
    card->setObjectName(QStringLiteral("loginCard"));
    card->setFixedWidth(470);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(30, 24, 30, 24);
    cardLayout->setSpacing(14);

    auto *cardTitle = new QLabel(QStringLiteral("登录聊天室"), card);
    cardTitle->setObjectName(QStringLiteral("cardTitle"));
    cardTitle->setAlignment(Qt::AlignCenter);
    cardLayout->addWidget(cardTitle);

    auto *form = new QFormLayout();
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(12);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_ipEdit = new QLineEdit(card);
    m_ipEdit->setObjectName(QStringLiteral("ipEdit"));
    m_ipEdit->setText(QStringLiteral("127.0.0.1"));
    m_ipEdit->setPlaceholderText(QStringLiteral("例如 127.0.0.1"));
    m_portSpin = new QSpinBox(card);
    m_portSpin->setObjectName(QStringLiteral("portSpin"));
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(ChatProtocol::kDefaultPort);
    m_nickEdit = new QLineEdit(card);
    m_nickEdit->setObjectName(QStringLiteral("nickEdit"));
    m_nickEdit->setMaxLength(ChatProtocol::kMaxNicknameLength);
    m_nickEdit->setPlaceholderText(QStringLiteral("1-20 个字符，不能包含空格"));
    form->addRow(QStringLiteral("服务器 IP 地址："), m_ipEdit);
    form->addRow(QStringLiteral("服务器端口："), m_portSpin);
    form->addRow(QStringLiteral("昵称："), m_nickEdit);
    cardLayout->addLayout(form);

    m_loginStatus = new QLabel(card);
    m_loginStatus->setObjectName(QStringLiteral("loginStatus"));
    m_loginStatus->setAlignment(Qt::AlignCenter);
    m_loginStatus->setWordWrap(true);
    m_loginStatus->setMinimumHeight(22);
    m_loginStatus->setText(QStringLiteral("请填写服务器地址和昵称后登录"));
    m_loginStatus->setStyleSheet(QStringLiteral("color:#7b8794;font-size:13px;"));
    cardLayout->addWidget(m_loginStatus);

    auto *loginButtonRow = new QHBoxLayout();
    loginButtonRow->addStretch();
    m_loginButton = new QPushButton(QStringLiteral("登录聊天室"), card);
    m_loginButton->setObjectName(QStringLiteral("loginButton"));
    m_loginButton->setDefault(true);
    m_loginButton->setMinimumWidth(140);
    loginButtonRow->addWidget(m_loginButton);
    loginButtonRow->addStretch();
    cardLayout->addLayout(loginButtonRow);

    auto *hint = new QLabel(QStringLiteral("同一昵称不能重复登录；登录后所有成员可以看到彼此。"), card);
    hint->setObjectName(QStringLiteral("cardHint"));
    hint->setAlignment(Qt::AlignCenter);
    cardLayout->addWidget(hint);

    cardRow->addWidget(card);
    cardRow->addStretch(1);
    loginOuter->addLayout(cardRow);
    loginOuter->addStretch(1);
    m_stack->addWidget(m_loginPage);

    // ---------------- 聊天页 ----------------
    m_chatPage = new QWidget(m_stack);
    m_chatPage->setObjectName(QStringLiteral("chatPage"));
    auto *chatLayout = new QVBoxLayout(m_chatPage);
    chatLayout->setContentsMargins(0, 0, 0, 0);
    chatLayout->setSpacing(8);

    m_chatStatus = new QLabel(m_chatPage);
    m_chatStatus->setObjectName(QStringLiteral("chatStatus"));
    chatLayout->addWidget(m_chatStatus);

    auto *chatBody = new QHBoxLayout();
    chatBody->setSpacing(10);

    m_messageView = new QTextBrowser(m_chatPage);
    m_messageView->setObjectName(QStringLiteral("messageView"));
    m_messageView->setOpenLinks(false);
    m_messageView->setOpenExternalLinks(false);
    chatBody->addWidget(m_messageView, 1);

    auto *rightPanel = new QVBoxLayout();
    rightPanel->setSpacing(6);
    m_userCountLabel = new QLabel(QStringLiteral("在线用户（0）"), m_chatPage);
    m_userCountLabel->setObjectName(QStringLiteral("userCountLabel"));
    rightPanel->addWidget(m_userCountLabel);
    m_userList = new QListWidget(m_chatPage);
    m_userList->setObjectName(QStringLiteral("userList"));
    m_userList->setFixedWidth(190);
    m_userList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_userList->setToolTip(QStringLiteral("双击某个用户，可以把私聊对象切换为他/她"));
    rightPanel->addWidget(m_userList, 1);
    chatBody->addLayout(rightPanel);
    chatLayout->addLayout(chatBody, 1);

    auto *inputRow = new QHBoxLayout();
    inputRow->setSpacing(8);
    m_targetCombo = new QComboBox(m_chatPage);
    m_targetCombo->setObjectName(QStringLiteral("targetCombo"));
    m_targetCombo->setMinimumWidth(150);
    m_targetCombo->setToolTip(QStringLiteral("默认发送给所有人；选择某个用户则只由服务器中转给他/她"));
    m_targetCombo->addItem(QStringLiteral("发送给：所有人"), QString());
    inputRow->addWidget(m_targetCombo);

    m_inputEdit = new QLineEdit(m_chatPage);
    m_inputEdit->setObjectName(QStringLiteral("inputEdit"));
    m_inputEdit->setMaxLength(ChatProtocol::kMaxMessageLength);
    m_inputEdit->setPlaceholderText(QStringLiteral("请输入消息，按 Enter 发送……"));
    inputRow->addWidget(m_inputEdit, 1);

    m_sendButton = new QPushButton(QStringLiteral("发送"), m_chatPage);
    m_sendButton->setObjectName(QStringLiteral("sendButton"));
    m_sendButton->setMinimumWidth(84);
    inputRow->addWidget(m_sendButton);

    m_exitButton = new QPushButton(QStringLiteral("退出"), m_chatPage);
    m_exitButton->setObjectName(QStringLiteral("exitButton"));
    m_exitButton->setMinimumWidth(84);
    inputRow->addWidget(m_exitButton);
    chatLayout->addLayout(inputRow);

    m_stack->addWidget(m_chatPage);

    connect(m_loginButton, &QPushButton::clicked, this, &ClientWindow::onLoginClicked);
    connect(m_nickEdit, &QLineEdit::returnPressed, this, &ClientWindow::onLoginClicked);
    connect(m_ipEdit, &QLineEdit::returnPressed, this, &ClientWindow::onLoginClicked);
    connect(m_sendButton, &QPushButton::clicked, this, &ClientWindow::onSendClicked);
    connect(m_inputEdit, &QLineEdit::returnPressed, this, &ClientWindow::onSendClicked);
    connect(m_exitButton, &QPushButton::clicked, this, &ClientWindow::onExitClicked);
    connect(m_userList, &QListWidget::itemDoubleClicked, this, &ClientWindow::onUserDoubleClicked);

    connect(&m_client, &ChatClient::loginSucceeded, this, &ClientWindow::onLoginSucceeded);
    connect(&m_client, &ChatClient::loginFailed, this, &ClientWindow::onLoginFailed);
    connect(&m_client, &ChatClient::connectionFailed, this, &ClientWindow::onConnectionFailed);
    connect(&m_client, &ChatClient::disconnectedFromServer, this,
            &ClientWindow::onDisconnectedFromServer);
    connect(&m_client, &ChatClient::messageReceived, this, &ClientWindow::onMessageReceived);
    connect(&m_client, &ChatClient::privateMessageReceived, this,
            &ClientWindow::onPrivateMessageReceived);
    connect(&m_client, &ChatClient::userListChanged, this, &ClientWindow::onUserListChanged);
    connect(&m_client, &ChatClient::systemMessage, this, &ClientWindow::onSystemMessage);
    connect(&m_client, &ChatClient::errorReceived, this, &ClientWindow::onErrorReceived);

    m_stack->setCurrentWidget(m_loginPage);
    setLoginBusy(false);
}

bool ClientWindow::beginLogin(const QString &host, quint16 port, const QString &nickname)
{
    m_ipEdit->setText(host);
    m_portSpin->setValue(port);
    m_nickEdit->setText(nickname);
    m_stack->setCurrentWidget(m_loginPage);
    onLoginClicked();
    return true;
}

void ClientWindow::setLoginBusy(bool busy)
{
    m_ipEdit->setEnabled(!busy);
    m_portSpin->setEnabled(!busy);
    m_nickEdit->setEnabled(!busy);
    m_loginButton->setEnabled(!busy);
    m_loginButton->setText(busy ? QStringLiteral("连接中……") : QStringLiteral("登录聊天室"));
}

void ClientWindow::showLoginStatus(const QString &text, bool error)
{
    m_loginStatus->setText(text);
    m_loginStatus->setStyleSheet(error
                                     ? QStringLiteral("color:#b42318;font-size:13px;font-weight:600;")
                                     : QStringLiteral("color:#0b7a66;font-size:13px;"));
}

void ClientWindow::onLoginClicked()
{
    if (m_stack->currentWidget() != m_loginPage || !m_loginButton->isEnabled())
        return;
    const QString host = m_ipEdit->text().trimmed();
    const quint16 port = static_cast<quint16>(m_portSpin->value());
    const QString nickname = m_nickEdit->text().trimmed();
    QString error;
    if (!m_client.connectToServer(host, port, nickname, &error)) {
        showLoginStatus(error, true);
        return;
    }
    m_serverAddress = QStringLiteral("%1:%2").arg(host).arg(port);
    setLoginBusy(true);
    showLoginStatus(QStringLiteral("正在连接服务器……"), false);
    m_loginStatus->setStyleSheet(QStringLiteral("color:#52606d;font-size:13px;"));
}

void ClientWindow::onLoginSucceeded(const QString &username)
{
    m_loggedIn = true;
    setLoginBusy(false);
    switchToChat();
    m_messageView->clear();
    m_targetCombo->clear();
    m_targetCombo->addItem(QStringLiteral("发送给：所有人"), QString());
    m_targetCombo->setCurrentIndex(0);
    m_chatStatus->setText(QStringLiteral("当前用户：%1  ·  服务器：%2  ·  在线 %3 人")
                              .arg(username, m_serverAddress)
                              .arg(m_client.users().size()));
    appendSystemLine(QStringLiteral("登录成功，欢迎你，%1！").arg(username));
    appendSystemLine(QStringLiteral("当前在线 %1 人").arg(m_client.users().size()));
    m_inputEdit->setFocus();
}

void ClientWindow::onLoginFailed(const QString &reason)
{
    m_loggedIn = false;
    setLoginBusy(false);
    showLoginStatus(reason, true);
}

void ClientWindow::onConnectionFailed(const QString &reason)
{
    m_loggedIn = false;
    setLoginBusy(false);
    showLoginStatus(reason, true);
}

void ClientWindow::onDisconnectedFromServer(const QString &reason)
{
    m_loggedIn = false;
    switchToLogin(QStringLiteral("与服务器的连接已断开：%1").arg(reason), true);
}

void ClientWindow::switchToChat()
{
    m_stack->setCurrentWidget(m_chatPage);
    m_inputEdit->clear();
}

void ClientWindow::switchToLogin(const QString &statusText, bool error)
{
    m_stack->setCurrentWidget(m_loginPage);
    setLoginBusy(false);
    if (!statusText.isEmpty())
        showLoginStatus(statusText, error);
    m_userList->clear();
    m_userCountLabel->setText(QStringLiteral("在线用户（0）"));
    m_targetCombo->clear();
    m_targetCombo->addItem(QStringLiteral("发送给：所有人"), QString());
    m_chatStatus->clear();
    m_inputEdit->clear();
    m_nickEdit->setFocus();
    m_nickEdit->selectAll();
}

void ClientWindow::onSendClicked()
{
    sendCurrent();
}

void ClientWindow::sendCurrent()
{
    if (!m_loggedIn || m_client.state() != ChatClient::State::LoggedIn)
        return;
    const QString raw = m_inputEdit->text();
    const QString body = raw.trimmed();
    if (body.isEmpty())
        return;
    const QString messageError = ChatProtocol::validateMessage(body);
    if (!messageError.isEmpty()) {
        appendSystemLine(QStringLiteral("发送失败：%1").arg(messageError));
        return;
    }
    const QString target = m_targetCombo->currentData().toString();
    bool ok = false;
    if (target.isEmpty())
        ok = m_client.sendMessage(body);
    else
        ok = m_client.sendPrivateMessage(target, body);
    if (!ok) {
        appendSystemLine(QStringLiteral("发送失败：当前未连接或消息不合法"));
        return;
    }
    m_inputEdit->clear();
    m_inputEdit->setFocus();
}

void ClientWindow::sendFromUi(const QString &text, const QString &privateTarget)
{
    if (!privateTarget.isEmpty()) {
        const int index = m_targetCombo->findData(privateTarget);
        if (index >= 0)
            m_targetCombo->setCurrentIndex(index);
    }
    m_inputEdit->setText(text);
    sendCurrent();
}

void ClientWindow::onExitClicked()
{
    if (m_client.state() == ChatClient::State::Disconnected) {
        switchToLogin(QString(), false);
        return;
    }
    m_client.disconnectFromServer();
    m_loggedIn = false;
    if (m_stack->currentWidget() == m_chatPage)
        switchToLogin(QStringLiteral("已退出聊天室"), false);
    else
        switchToLogin(QStringLiteral("已取消登录"), false);
}

void ClientWindow::onMessageReceived(const QString &sender, const QString &text, const QString &time)
{
    if (!m_loggedIn)
        return;
    const bool self = (sender == m_client.username());
    const QString timeText = time.isEmpty() ? ChatProtocol::timeText() : time;
    const QString senderColor = self ? QStringLiteral("#0b7a66") : QStringLiteral("#2563eb");
    QString html;
    html += QStringLiteral("<div style='margin:5px 0;'>");
    html += QStringLiteral("<span style='color:#8a97a3;font-size:12px;'>[%1]</span> ").arg(escapeHtml(timeText));
    html += QStringLiteral("<span style='color:%1;font-weight:700;'>%2</span>：").arg(senderColor, escapeHtml(sender));
    html += QStringLiteral("<span style='color:#1f2933;'>%1</span>").arg(escapeHtml(text));
    html += QStringLiteral("</div>");
    appendMessageHtml(html);
}

void ClientWindow::onPrivateMessageReceived(const QString &sender, const QString &to,
                                            const QString &text, const QString &time)
{
    if (!m_loggedIn)
        return;
    appendPrivateLine(sender, to, text, time);
}

void ClientWindow::appendPrivateLine(const QString &sender, const QString &to, const QString &text,
                                     const QString &time)
{
    const QString timeText = time.isEmpty() ? ChatProtocol::timeText() : time;
    const bool outgoing = (sender == m_client.username());
    const bool incoming = (to == m_client.username());
    QString html;
    html += QStringLiteral("<div style='margin:5px 0;'>");
    html += QStringLiteral("<span style='color:#8a97a3;font-size:12px;'>[%1]</span> ").arg(escapeHtml(timeText));
    html += QStringLiteral("<span style='color:#7c3aed;font-weight:700;background:#f1e9ff;border-radius:4px;"
                           "padding:1px 6px;'>%1</span> ")
                .arg(outgoing ? QStringLiteral("私聊（我 → %1）").arg(escapeHtml(to))
                              : incoming ? QStringLiteral("私聊（%1 → 我）").arg(escapeHtml(sender))
                                         : QStringLiteral("私聊（%1 → %2）").arg(escapeHtml(sender), escapeHtml(to)));
    html += QStringLiteral("<span style='color:#4c1d95;'>%1</span>").arg(escapeHtml(text));
    html += QStringLiteral("</div>");
    appendMessageHtml(html);
}

void ClientWindow::appendMessageHtml(const QString &html)
{
    appendChatLine(html);
}

void ClientWindow::appendChatLine(const QString &html)
{
    m_messageView->append(html);
    QScrollBar *bar = m_messageView->verticalScrollBar();
    bar->setValue(bar->maximum());
}

void ClientWindow::appendSystemLine(const QString &text, const QString &time)
{
    QString html = QStringLiteral("<div align='center' style='margin:6px 0;color:#7b8794;font-size:12px;'>");
    if (!time.isEmpty())
        html += QStringLiteral("[%1] · ").arg(escapeHtml(time));
    html += escapeHtml(text);
    html += QStringLiteral("</div>");
    appendChatLine(html);
}

void ClientWindow::onUserListChanged(const QStringList &users)
{
    const QString self = m_client.username();
    m_userList->clear();
    for (const QString &name : users) {
        const bool isSelf = (name == self);
        auto *item = new QListWidgetItem(isSelf ? QStringLiteral("%1（我）").arg(name) : name);
        item->setData(Qt::UserRole, name);
        if (isSelf) {
            QFont font = item->font();
            font.setBold(true);
            item->setFont(font);
            item->setForeground(QColor(QStringLiteral("#0b7a66")));
        } else {
            // 显式设置颜色，避免某些系统深色主题下未选中项文字与白色背景同色而“看不见”
            item->setForeground(QColor(QStringLiteral("#1f2d3a")));
        }
        m_userList->addItem(item);
    }
    m_userCountLabel->setText(QStringLiteral("在线用户（%1）").arg(users.size()));
    if (m_loggedIn) {
        m_chatStatus->setText(QStringLiteral("当前用户：%1  ·  服务器：%2  ·  在线 %3 人")
                                  .arg(self, m_serverAddress)
                                  .arg(users.size()));
    }
    updateTargetCombo(users);
}

void ClientWindow::updateTargetCombo(const QStringList &users)
{
    const QString self = m_client.username();
    const QString previous = m_targetCombo->currentData().toString();
    m_targetCombo->blockSignals(true);
    m_targetCombo->clear();
    m_targetCombo->addItem(QStringLiteral("发送给：所有人"), QString());
    for (const QString &name : users) {
        if (name == self)
            continue;
        m_targetCombo->addItem(QStringLiteral("私聊 → %1").arg(name), name);
    }
    const int index = m_targetCombo->findData(previous);
    if (index >= 0) {
        m_targetCombo->setCurrentIndex(index);
    } else {
        m_targetCombo->setCurrentIndex(0);
        if (!previous.isEmpty() && m_loggedIn)
            appendSystemLine(QStringLiteral("用户 %1 已离线，私聊目标已切换为所有人").arg(previous));
    }
    m_targetCombo->blockSignals(false);
}

void ClientWindow::onUserDoubleClicked(QListWidgetItem *item)
{
    if (item == nullptr)
        return;
    const QString name = item->data(Qt::UserRole).toString();
    if (name.isEmpty() || name == m_client.username())
        return;
    const int index = m_targetCombo->findData(name);
    if (index >= 0) {
        m_targetCombo->setCurrentIndex(index);
        m_inputEdit->setFocus();
    }
}

void ClientWindow::onSystemMessage(const QString &text, const QString &time)
{
    if (!m_loggedIn)
        return;
    appendSystemLine(text, time);
}

void ClientWindow::onErrorReceived(const QString &text)
{
    if (m_stack->currentWidget() == m_loginPage) {
        showLoginStatus(text, true);
        return;
    }
    QString html;
    html += QStringLiteral("<div style='margin:5px 0;color:#b42318;font-size:13px;'>");
    html += QStringLiteral("<b>服务器提示：</b>");
    html += escapeHtml(text);
    html += QStringLiteral("</div>");
    appendChatLine(html);
}

void ClientWindow::closeEvent(QCloseEvent *event)
{
    m_client.disconnectFromServer();
    event->accept();
}
