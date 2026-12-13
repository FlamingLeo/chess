#pragma once

#include <QColor>
#include <QFont>
#include <QString>
#include <optional>

#include "review.h"

// Texts with their moves and label words marked, shown as rich text: each move bold and kept on one line, and while
// piece icons are on, a move with a piece drawn as one image with piece images for its letters, the move its alt
// text; each label word in its label's colour, or the nearest darker or lighter one that reads on the background.
struct TextLook {
    QFont font;
    QColor text; // the text's colour; on a light one the piece images are white
    QColor background;
    qreal ratio = 1; // the screen's device pixel ratio
    bool pieceIcons = false;
};

// a move, with its number if it has one, marked in a text; in its label's colour if it has one, as a label word is
QString markMove(const QString &move, std::optional<chess::Label> label = std::nullopt);
// a word naming a label, marked in a text
QString markLabel(chess::Label label, const QString &word);
// a marked text as rich text, its lines broken at "\n"
QString richText(const QString &marked, const TextLook &look);
// a line of moves as rich text, not bold: one image while piece icons are on and it has a piece, else its text
QString movesText(const QString &moves, const TextLook &look);
// the width of that line
int movesWidth(const QString &moves, const TextLook &look);
// the colour, or the first of its mixes with the text's colour that reads on the background at 4.5:1
QColor readable(const QColor &color, const QColor &background, const QColor &text);
