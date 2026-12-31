#pragma once

#include <QDialog>

class QListWidget;
class QPushButton;

// Uses the saved piece set and squares, or the defaults for those not saved or gone: cburnett and the first colour
// preset.
void loadBoardLook();

// The Board and pieces dialog: the piece sets and the boards, first the colour presets, then the board images, each
// with a picture, and buttons with the light and dark squares' colours that open a colour dialog. A choice is used
// and saved at once; a colour chosen while the board is an image starts from the image's colours.
class BoardLookDialog : public QDialog {
    Q_OBJECT

public:
    explicit BoardLookDialog(QWidget *parent = nullptr);

signals:
    // the pieces or the squares changed
    void changed();

private:
    void chooseColor(bool light);
    // the current set and board selected in the lists, and the colours on the buttons
    void showChoices();

    QListWidget *sets_;
    QListWidget *boards_;
    QPushButton *light_;
    QPushButton *dark_;
};
