#pragma once

#include <QImage>
#include <QPixmap>
#include <QRectF>
#include <QStringList>

class QPainter;

namespace chess {

// The piece sets in pieces/, each a folder with an image of each piece, as "wp.png" for the white pawn: the sets with
// all twelve, by folder name.
QStringList pieceSets();
// the set the pieces are drawn from, neo at first; a name not in pieceSets() is left out
QString pieceSet();
void setPieceSet(const QString &name);
// a set's image of a piece (as stored in Board)
QImage pieceImage(const QString &set, int piece);
// Draws a piece from its image in the set, filling the square; an image taller than wide is as high as the square,
// in its middle, or while `standing`, as wide as the square, standing on its foot and reaching into the square above.
void drawPiece(QPainter &painter, const QRectF &square, int piece, bool standing = false);
// the piece drawn in a square of `size`
QPixmap piecePixmap(int piece, int size, qreal devicePixelRatio);

} // namespace chess
