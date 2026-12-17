#pragma once

#include <QWidget>

#include "chatserver.h"

class QLabel;
class QPushButton;
class QSpinBox;
class QTextEdit;
class QTimer;

class ServerWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ServerWindow(QWidget *parent = nullptr);

    ChatServer *chatServer() { return &m_server; }
    bool startOnPort(quint16 port);

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onStartClicked();
    void onStopClicked();
    void onClearClicked();
    void onLogLine(const QString &line);
    void onRunningChanged(bool running);
    void updateCounts();
    void refreshThreadStats();

private:
    void updateStatusUi();

    ChatServer m_server;
    QSpinBox *m_portSpin = nullptr;
    QPushButton *m_startButton = nullptr;
    QPushButton *m_stopButton = nullptr;
    QPushButton *m_clearButton = nullptr;
    QLabel *m_statusBadge = nullptr;
    QLabel *m_userLabel = nullptr;
    QLabel *m_sessionLabel = nullptr;
    QLabel *m_threadLabel = nullptr;
    QTextEdit *m_logView = nullptr;
    QTimer *m_refreshTimer = nullptr;
    QString m_lastStartError;
};
