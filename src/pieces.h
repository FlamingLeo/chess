#pragma once

#include <QPixmap>
#include <QRectF>

class QPainter;

namespace chess {

// Draws a piece (as stored in Board) from its image in pieces/, filling the square.
void drawPiece(QPainter &painter, const QRectF &square, int piece);
QPixmap piecePixmap(int piece, int size, qreal devicePixelRatio);

} // namespace chess
