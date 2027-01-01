#include <QApplication>
#include <QIcon>

#include "mainwindow.h"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
#ifdef Q_OS_WIN
    // Qt's own look, as the Windows style draws buttons without the palette's colours
    QApplication::setStyle("Fusion");
#endif
    QApplication::setOrganizationName("chess");
    QApplication::setApplicationName("chess");
    QApplication::setApplicationVersion(CHESS_VERSION);

    QApplication::setWindowIcon(QIcon(":/icons/icon.png"));

    MainWindow window;
    window.show();
    return app.exec();
}
