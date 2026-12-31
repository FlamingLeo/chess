#pragma once

#include <QImage>
#include <QPixmap>
#include <QRectF>
#include <QStringList>

class QPainter;

namespace chess {

// The piece sets in pieces/, then the imported ones, each a folder with a drawing (SVG) or an image (PNG or WebP) of
// each piece, as "wp.svg" for the white pawn: the sets with all twelve, by folder name.
QStringList pieceSets();
// Copies the set in `folder` into the imported ones, named after the folder, in place of an earlier set of that name;
// a set drawn already is drawn again. Returns why it failed, empty if it did not.
QString importPieces(const QString &folder);
// the set the pieces are drawn from, cburnett at first; a name not in pieceSets() is left out
QString pieceSet();
void setPieceSet(const QString &name);
// a set's piece (as stored in Board) drawn for a square `pixels` wide: as wide as the square, or for a piece taller
// than wide as high as it; null if the set has no picture of it
QImage pieceImage(const QString &set, int piece, int pixels);
// Draws a piece from its picture in the set, filling the square; a piece taller than wide is as high as the square,
// in its middle, or while `standing`, as wide as the square, standing on its foot and reaching into the square above.
void drawPiece(QPainter &painter, const QRectF &square, int piece, bool standing = false);
// the piece drawn in a square of `size`
QPixmap piecePixmap(int piece, int size, qreal devicePixelRatio);

} // namespace chess
