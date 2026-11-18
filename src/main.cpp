#include <QApplication>
#include <QIcon>

#include "mainwindow.h"
#include "pieces.h"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("chess");
    QApplication::setApplicationName("chess");

    QIcon icon;
    for (int size : {16, 32, 48, 64, 128})
        icon.addPixmap(chess::piecePixmap(chess::makePiece(chess::White, chess::Knight), size, 1));
    QApplication::setWindowIcon(icon);

    MainWindow window;
    window.show();
    return app.exec();
}
