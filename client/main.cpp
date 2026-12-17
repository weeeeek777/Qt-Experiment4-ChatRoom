#include <QApplication>

#include "clientwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationDisplayName(QStringLiteral("聊天室客户端"));
    app.setOrganizationName(QStringLiteral("dgut-qt-lab"));

    ClientWindow window;
    window.show();
    return app.exec();
}
