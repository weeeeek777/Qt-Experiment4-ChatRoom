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
QWidget#clientRoot { background: #ffffff; color: #1f1f1f; }
QLabel { color: #1f1f1f; }
QWidget#titleBanner { background: #0b9e82; }
QLabel#titleLabel { color: #ffffff; font-size: 28px; font-weight: 700; }
QFrame#loginCard { background: #ffffff; border: 1px solid #9aa5b1; border-radius: 14px; }
QLineEdit, QSpinBox, QComboBox { background: #ffffff; color: #1f1f1f; border: 1px solid #9aa5b1;
                                border-radius: 3px; min-height: 24px; padding: 2px 6px; }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border: 1px solid #0b9e82; }
QLineEdit:disabled, QSpinBox:disabled, QComboBox:disabled { background: #f2f2f2; color: #888888; }
QPushButton { background: #f4f4f4; color: #1f1f1f; border: 1px solid #9aa5b1; border-radius: 4px;
              min-height: 26px; padding: 2px 14px; }
QPushButton:hover { background: #e8f5f1; border-color: #0b9e82; }
QPushButton:disabled { background: #f2f2f2; color: #999999; border-color: #c8cdd3; }
QTextBrowser#messageView { background: #ffffff; color: #1f1f1f; border: 1px solid #9aa5b1;
                           font-size: 13px; }
QListWidget#userList { background: #ffffff; color: #1f1f1f; border: 1px solid #9aa5b1;
                       font-size: 13px; }
QListWidget#userList::item { padding: 3px 2px; }
QListWidget#userList::item:selected { background: #d9f2ec; color: #1f1f1f; }
QLabel#loginStatus { font-size: 12px; }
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
    resize(800, 600);
    setStyleSheet(QString::fromLatin1(kClientStyle));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *banner = new QWidget(this);
    banner->setObjectName(QStringLiteral("titleBanner"));
    banner->setFixedHeight(64);
    auto *bannerLayout = new QHBoxLayout(banner);
    bannerLayout->setContentsMargins(18, 0, 18, 0);
    auto *title = new QLabel(QStringLiteral("罗彬的聊天室（2024414290324）"), banner);
    title->setObjectName(QStringLiteral("titleLabel"));
    bannerLayout->addWidget(title);
    bannerLayout->addStretch();
    root->addWidget(banner);

    m_stack = new QStackedWidget(this);
    m_stack->setObjectName(QStringLiteral("stack"));
    root->addWidget(m_stack, 1);

    // ---------------- 登录页 ----------------
    m_loginPage = new QWidget(m_stack);
    m_loginPage->setObjectName(QStringLiteral("loginPage"));
    auto *loginOuter = new QVBoxLayout(m_loginPage);
    loginOuter->setContentsMargins(12, 12, 12, 12);
    loginOuter->addStretch(1);
    auto *cardRow = new QHBoxLayout();
    cardRow->addStretch(1);
    auto *card = new QFrame(m_loginPage);
    card->setObjectName(QStringLiteral("loginCard"));
    card->setFixedWidth(380);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(26, 22, 26, 22);
    cardLayout->setSpacing(12);

    auto *form = new QFormLayout();
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(10);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_ipEdit = new QLineEdit(card);
    m_ipEdit->setObjectName(QStringLiteral("ipEdit"));
    m_ipEdit->setText(QStringLiteral("127.0.0.1"));
    m_ipEdit->setPlaceholderText(QStringLiteral("例如 127.0.0.1"));
    m_portSpin = new QSpinBox(card);
    m_portSpin->setObjectName(QStringLiteral("portSpin"));
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(ChatProtocol::kDefaultPort);
    m_portSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_nickEdit = new QLineEdit(card);
    m_nickEdit->setObjectName(QStringLiteral("nickEdit"));
    m_nickEdit->setMaxLength(ChatProtocol::kMaxNicknameLength);
    m_nickEdit->setPlaceholderText(QStringLiteral("1-20 个字符，不能包含空格"));
    form->addRow(QStringLiteral("服务器IP地址："), m_ipEdit);
    form->addRow(QStringLiteral("端口："), m_portSpin);
    form->addRow(QStringLiteral("昵称："), m_nickEdit);
    cardLayout->addLayout(form);

    m_loginStatus = new QLabel(card);
    m_loginStatus->setObjectName(QStringLiteral("loginStatus"));
    m_loginStatus->setAlignment(Qt::AlignCenter);
    m_loginStatus->setWordWrap(true);
    m_loginStatus->setText(QString());
    m_loginStatus->hide();
    cardLayout->addWidget(m_loginStatus);

    auto *loginButtonRow = new QHBoxLayout();
    loginButtonRow->addStretch();
    m_loginButton = new QPushButton(QStringLiteral("登录聊天室"), card);
    m_loginButton->setObjectName(QStringLiteral("loginButton"));
    m_loginButton->setDefault(true);
    m_loginButton->setMinimumWidth(100);
    loginButtonRow->addWidget(m_loginButton);
    loginButtonRow->addStretch();
    cardLayout->addLayout(loginButtonRow);

    cardRow->addWidget(card);
    cardRow->addStretch(1);
    loginOuter->addLayout(cardRow);
    loginOuter->addStretch(1);
    m_stack->addWidget(m_loginPage);

    // ---------------- 聊天页 ----------------
    m_chatPage = new QWidget(m_stack);
    m_chatPage->setObjectName(QStringLiteral("chatPage"));
    auto *chatLayout = new QVBoxLayout(m_chatPage);
    chatLayout->setContentsMargins(12, 12, 12, 12);
    chatLayout->setSpacing(8);

    auto *chatBody = new QHBoxLayout();
    chatBody->setSpacing(8);

    m_messageView = new QTextBrowser(m_chatPage);
    m_messageView->setObjectName(QStringLiteral("messageView"));
    m_messageView->setOpenLinks(false);
    m_messageView->setOpenExternalLinks(false);
    chatBody->addWidget(m_messageView, 1);

    m_userList = new QListWidget(m_chatPage);
    m_userList->setObjectName(QStringLiteral("userList"));
    m_userList->setFixedWidth(160);
    m_userList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_userList->setToolTip(QStringLiteral("双击某个用户，可以把私聊对象切换为他/她"));
    chatBody->addWidget(m_userList);
    chatLayout->addLayout(chatBody, 1);

    auto *inputRow = new QHBoxLayout();
    inputRow->setSpacing(6);
    m_targetCombo = new QComboBox(m_chatPage);
    m_targetCombo->setObjectName(QStringLiteral("targetCombo"));
    m_targetCombo->setFixedWidth(110);
    m_targetCombo->setToolTip(QStringLiteral("默认发送给所有人；选择某个用户则只由服务器中转给他/她"));
    m_targetCombo->addItem(QStringLiteral("所有人"), QString());
    inputRow->addWidget(m_targetCombo);

    m_inputEdit = new QLineEdit(m_chatPage);
    m_inputEdit->setObjectName(QStringLiteral("inputEdit"));
    m_inputEdit->setMaxLength(ChatProtocol::kMaxMessageLength);
    m_inputEdit->setPlaceholderText(QStringLiteral("请输入消息，按 Enter 发送……"));
    inputRow->addWidget(m_inputEdit, 1);

    m_sendButton = new QPushButton(QStringLiteral("发送"), m_chatPage);
    m_sendButton->setObjectName(QStringLiteral("sendButton"));
    m_sendButton->setFixedWidth(64);
    inputRow->addWidget(m_sendButton);

    m_exitButton = new QPushButton(QStringLiteral("退出"), m_chatPage);
    m_exitButton->setObjectName(QStringLiteral("exitButton"));
    m_exitButton->setFixedWidth(64);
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
                                     ? QStringLiteral("color:#b42318;font-size:12px;font-weight:600;")
                                     : QStringLiteral("color:#555555;font-size:12px;"));
    m_loginStatus->setVisible(!text.isEmpty());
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
}

void ClientWindow::onLoginSucceeded(const QString &username)
{
    Q_UNUSED(username);
    m_loggedIn = true;
    setLoginBusy(false);
    m_loginStatus->hide();
    switchToChat();
    m_messageView->clear();
    m_targetCombo->clear();
    m_targetCombo->addItem(QStringLiteral("所有人"), QString());
    m_targetCombo->setCurrentIndex(0);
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
    else
        m_loginStatus->hide();
    m_userList->clear();
    m_targetCombo->clear();
    m_targetCombo->addItem(QStringLiteral("所有人"), QString());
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
    Q_UNUSED(time);
    if (!m_loggedIn)
        return;
    const QString html =
        QStringLiteral("<div style='margin:4px 0;color:#1f1f1f;'>"
                       "<span style='font-weight:600;'>%1</span> : %2</div>")
            .arg(escapeHtml(sender), escapeHtml(text));
    appendChatLine(html);
}

void ClientWindow::onPrivateMessageReceived(const QString &sender, const QString &to,
                                            const QString &text, const QString &time)
{
    Q_UNUSED(time);
    if (!m_loggedIn)
        return;
    appendPrivateLine(sender, to, text);
}

void ClientWindow::appendPrivateLine(const QString &sender, const QString &to, const QString &text)
{
    const bool outgoing = (sender == m_client.username());
    const bool incoming = (to == m_client.username());
    const QString label = outgoing
                              ? QStringLiteral("私聊（我 → %1）").arg(escapeHtml(to))
                              : incoming
                                    ? QStringLiteral("私聊（%1 → 我）").arg(escapeHtml(sender))
                                    : QStringLiteral("私聊（%1 → %2）")
                                          .arg(escapeHtml(sender), escapeHtml(to));
    const QString html =
        QStringLiteral("<div style='margin:4px 0;color:#1f1f1f;'>"
                       "<span style='color:#7c3aed;font-weight:600;'>%1</span> : %2</div>")
            .arg(label, escapeHtml(text));
    appendChatLine(html);
}

void ClientWindow::appendChatLine(const QString &html)
{
    m_messageView->append(html);
    QScrollBar *bar = m_messageView->verticalScrollBar();
    bar->setValue(bar->maximum());
}

void ClientWindow::appendSystemLine(const QString &text)
{
    const QString html = QStringLiteral("<div align='center' style='margin:4px 0;color:#777777;"
                                        "font-size:12px;'>%1</div>")
                             .arg(escapeHtml(text));
    appendChatLine(html);
}

void ClientWindow::onUserListChanged(const QStringList &users)
{
    const QString self = m_client.username();
    m_userList->clear();
    for (const QString &name : users) {
        const bool isSelf = (name == self);
        auto *item = new QListWidgetItem(isSelf ? QStringLiteral("%1*").arg(name) : name);
        item->setData(Qt::UserRole, name);
        item->setForeground(QColor(QStringLiteral("#1f1f1f")));
        if (isSelf) {
            QFont font = item->font();
            font.setBold(true);
            item->setFont(font);
            item->setToolTip(QStringLiteral("带 * 的是你自己"));
        }
        m_userList->addItem(item);
    }
    updateTargetCombo(users);
}

void ClientWindow::updateTargetCombo(const QStringList &users)
{
    const QString self = m_client.username();
    const QString previous = m_targetCombo->currentData().toString();
    m_targetCombo->blockSignals(true);
    m_targetCombo->clear();
    m_targetCombo->addItem(QStringLiteral("所有人"), QString());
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
    // 按简洁界面的要求，加入/退出只通过在线用户列表体现，不在消息区重复刷屏。
    Q_UNUSED(text);
    Q_UNUSED(time);
}

void ClientWindow::onErrorReceived(const QString &text)
{
    if (m_stack->currentWidget() == m_loginPage) {
        showLoginStatus(text, true);
        return;
    }
    const QString html = QStringLiteral("<div style='margin:4px 0;color:#b42318;font-size:13px;'>"
                                        "<b>服务器提示：</b>%1</div>")
                             .arg(escapeHtml(text));
    appendChatLine(html);
}

void ClientWindow::closeEvent(QCloseEvent *event)
{
    m_client.disconnectFromServer();
    event->accept();
}
