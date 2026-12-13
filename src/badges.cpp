#include "badges.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPalette>
#include <QPolygonF>
#include <algorithm>
#include <iterator>

using chess::Label;

namespace {

const struct {
    const char *symbol;
    QColor color;
    const char *name;
} looks[] = {
    {"≡", QColor(165, 131, 90), QT_TRANSLATE_NOOP("Review", "Book")},
    {"!!", QColor(31, 165, 160), QT_TRANSLATE_NOOP("Review", "Brilliant")},
    {"!", QColor(92, 139, 176), QT_TRANSLATE_NOOP("Review", "Great")},
    {"★", QColor(61, 154, 70), QT_TRANSLATE_NOOP("Review", "Best")},
    {"", QColor(95, 174, 73), QT_TRANSLATE_NOOP("Review", "Excellent")},
    {"✓", QColor(138, 166, 115), QT_TRANSLATE_NOOP("Review", "Good")},
    {"?!", QColor(214, 162, 30), QT_TRANSLATE_NOOP("Review", "Inaccuracy")},
    {"?", QColor(229, 131, 44), QT_TRANSLATE_NOOP("Review", "Mistake")},
    {"", QColor(230, 104, 88), QT_TRANSLATE_NOOP("Review", "Miss")},
    {"??", QColor(211, 58, 58), QT_TRANSLATE_NOOP("Review", "Blunder")},
};
static_assert(std::size(looks) == chess::labelCount);

// A thumbs up in white filling the middle of `circle`: a cuff, then the hand with the thumb raised, drawn on a
// grid of 24 by 24
void drawThumbsUp(QPainter &painter, const QRectF &circle)
{
    const qreal unit = circle.width() * 0.7 / 24;
    const QPointF origin = circle.center() - QPointF(12, 12) * unit;
    const auto at = [&](qreal x, qreal y) { return origin + QPointF(x, y) * unit; };
    const QPolygonF hand{at(8, 10), at(11.5, 3), at(13, 2.5), at(14.5, 4), at(14, 9), at(20, 9), at(21.5, 10.5), at(19.5, 19.5), at(18, 20.5), at(8, 20.5)};
    painter.setPen(QPen(Qt::white, unit * 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::white);
    painter.drawPolygon(hand);
    painter.drawRect(QRectF(at(2.5, 10), at(6, 20.5)));
}

// A cross in the middle of `circle`, for a miss
void drawCross(QPainter &painter, const QRectF &circle, const QColor &ink = Qt::white)
{
    const qreal half = circle.width() * 0.2;
    const QPointF c = circle.center();
    painter.setPen(QPen(ink, circle.width() * 0.13, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(c + QPointF(-half, -half), c + QPointF(half, half));
    painter.drawLine(c + QPointF(-half, half), c + QPointF(half, -half));
}

} // namespace

QColor labelColor(Label label)
{
    return looks[int(label)].color;
}

QString labelName(Label label)
{
    return QCoreApplication::translate("Review", looks[int(label)].name);
}

void drawBadge(QPainter &painter, const QRectF &circle, Label label)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Qt::white, std::max(1.0, circle.width() * 0.07)));
    painter.setBrush(labelColor(label));
    painter.drawEllipse(circle);
    if (label == Label::Excellent || label == Label::Miss) {
        label == Label::Excellent ? drawThumbsUp(painter, circle) : drawCross(painter, circle);
        painter.restore();
        return;
    }
    const QString symbol = QString::fromUtf8(looks[int(label)].symbol);
    QFont font = painter.font();
    font.setBold(true);
    font.setPixelSize(std::max(6, int(circle.height() * (symbol.size() > 1 ? 0.52 : 0.64))));
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(circle, Qt::AlignCenter, symbol);
    painter.restore();
}

QPixmap badgePixmap(Label label, int size, qreal ratio)
{
    QPixmap pixmap(QSize(size, size) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    drawBadge(painter, QRectF(0.5, 0.5, size - 1, size - 1), label);
    return pixmap;
}

QPixmap infoPixmap(int size, qreal ratio, const QPalette &palette)
{
    return markPixmap(QStringLiteral("i"), palette.color(QPalette::Highlight), palette.color(QPalette::HighlightedText), size, ratio);
}

QPixmap markPixmap(const QString &symbol, const QColor &fill, const QColor &ink, int size, qreal ratio)
{
    QPixmap pixmap(QSize(size, size) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF circle(0.5, 0.5, size - 1, size - 1);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    painter.drawEllipse(circle);
    if (symbol == QStringLiteral("\u00d7")) {
        drawCross(painter, circle, ink);
        return pixmap;
    }
    QFont font = painter.font();
    font.setBold(true);
    font.setPixelSize(std::max(6, int(size * 0.7)));
    painter.setFont(font);
    painter.setPen(ink);
    painter.drawText(circle, Qt::AlignCenter, symbol);
    return pixmap;
}
