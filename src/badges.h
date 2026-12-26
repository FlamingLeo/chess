#pragma once

#include <QColor>
#include <QPixmap>
#include <QString>

#include "review.h"

class QPainter;
class QRectF;

// How a review shows a move's label: its icon from icons/, a symbol in a coloured disc, and the label's name and
// colour.
QColor labelColor(chess::Label label);
QString labelName(chess::Label label);
// the colour of the label's icon's disc
QColor labelDiscColor(chess::Label label);

// Draws the label's icon, its disc and rim as high as `circle`.
void drawBadge(QPainter &painter, const QRectF &circle, chess::Label label);
// the badge as an image of `size` pixels square, for a screen with that device pixel ratio
QPixmap badgePixmap(chess::Label label, int size, qreal ratio);
// the same for the mark of an explanation: an "i" in a circle of the palette's highlight colour
QPixmap infoPixmap(int size, qreal ratio, const QPalette &palette);
// a symbol in `ink` in a circle of `fill`, as an image of `size` pixels square: "×" as a drawn cross, others as text
QPixmap markPixmap(const QString &symbol, const QColor &fill, const QColor &ink, int size, qreal ratio);
