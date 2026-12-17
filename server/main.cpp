#include <QApplication>
#include <QDateTime>
#include <QDir>

#include "serverwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationDisplayName(QStringLiteral("聊天室服务器"));
    app.setOrganizationName(QStringLiteral("dgut-qt-lab"));

    ServerWindow window;
    const QString logDir = QDir::current().filePath(QStringLiteral("logs"));
    QDir().mkpath(logDir);
    const QString logFile = QDir(logDir).filePath(
        QStringLiteral("server_%1.log")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
    window.chatServer()->setLogFilePath(logFile);
    window.show();
    return app.exec();
}
