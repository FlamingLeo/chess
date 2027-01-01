#include <QApplication>
#include <QIcon>

#include "mainwindow.h"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("chess");
    QApplication::setApplicationName("chess");
    QApplication::setApplicationVersion(CHESS_VERSION);

    QApplication::setWindowIcon(QIcon(":/icons/icon.png"));

    MainWindow window;
    window.show();
    return app.exec();
}
