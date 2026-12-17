#pragma once

#include <QWidget>

#include "chatclient.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTextBrowser;

class ClientWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ClientWindow(QWidget *parent = nullptr);

    ChatClient *client() { return &m_client; }
    // 供自动化截图/演示使用：填充登录表单并点击登录
    bool beginLogin(const QString &host, quint16 port, const QString &nickname);
    void sendFromUi(const QString &text, const QString &privateTarget = QString());

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onLoginClicked();
    void onSendClicked();
    void onExitClicked();
    void onLoginSucceeded(const QString &username);
    void onLoginFailed(const QString &reason);
    void onConnectionFailed(const QString &reason);
    void onDisconnectedFromServer(const QString &reason);
    void onMessageReceived(const QString &sender, const QString &text, const QString &time);
    void onPrivateMessageReceived(const QString &sender, const QString &to, const QString &text,
                                  const QString &time);
    void onUserListChanged(const QStringList &users);
    void onSystemMessage(const QString &text, const QString &time);
    void onErrorReceived(const QString &text);
    void onUserDoubleClicked(QListWidgetItem *item);

private:
    void setLoginBusy(bool busy);
    void showLoginStatus(const QString &text, bool error);
    void switchToChat();
    void switchToLogin(const QString &statusText, bool error);
    void updateTargetCombo(const QStringList &users);
    void appendMessageHtml(const QString &html);
    void appendChatLine(const QString &html);
    void appendSystemLine(const QString &text, const QString &time = QString());
    void appendPrivateLine(const QString &sender, const QString &to, const QString &text,
                           const QString &time);
    void sendCurrent();

    ChatClient m_client;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_loginPage = nullptr;
    QWidget *m_chatPage = nullptr;

    QLineEdit *m_ipEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QLineEdit *m_nickEdit = nullptr;
    QPushButton *m_loginButton = nullptr;
    QLabel *m_loginStatus = nullptr;

    QLabel *m_chatStatus = nullptr;
    QTextBrowser *m_messageView = nullptr;
    QListWidget *m_userList = nullptr;
    QLabel *m_userCountLabel = nullptr;
    QComboBox *m_targetCombo = nullptr;
    QLineEdit *m_inputEdit = nullptr;
    QPushButton *m_sendButton = nullptr;
    QPushButton *m_exitButton = nullptr;

    QString m_serverAddress;
    bool m_loggedIn = false;
};
