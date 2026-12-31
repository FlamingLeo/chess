#include "badges.h"

#include <QCoreApplication>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <algorithm>
#include <cmath>
#include <iterator>

using chess::Label;

namespace {

const struct {
    QColor color;       // for text
    QColor disc, rim;   // the icon's
    const char *symbol; // drawn as text, or a shape: "book", "star", "thumb", "tick" or "cross"
    const char *name;
} looks[] = {
    {QColor(165, 131, 90), QColor(213, 164, 125), QColor(107, 77, 58), "book", QT_TRANSLATE_NOOP("Review", "Book")},
    {QColor(31, 165, 160), QColor(38, 194, 163), QColor(16, 119, 124), "!!", QT_TRANSLATE_NOOP("Review", "Brilliant")},
    {QColor(92, 139, 176), QColor(116, 155, 191), QColor(50, 70, 96), "!", QT_TRANSLATE_NOOP("Review", "Great")},
    {QColor(110, 92, 222), QColor(122, 102, 244), QColor(48, 61, 138), "!?", QT_TRANSLATE_NOOP("Review", "Tricky")},
    {QColor(61, 154, 70), QColor(129, 182, 76), QColor(48, 87, 48), "star", QT_TRANSLATE_NOOP("Review", "Best")},
    {QColor(95, 174, 73), QColor(129, 182, 76), QColor(48, 87, 48), "thumb", QT_TRANSLATE_NOOP("Review", "Excellent")},
    {QColor(138, 166, 115), QColor(149, 183, 118), QColor(55, 87, 62), "tick", QT_TRANSLATE_NOOP("Review", "Good")},
    {QColor(214, 162, 30), QColor(247, 198, 49), QColor(178, 115, 20), "?!", QT_TRANSLATE_NOOP("Review", "Inaccuracy")},
    {QColor(229, 131, 44), QColor(255, 164, 89), QColor(250, 116, 44), "?", QT_TRANSLATE_NOOP("Review", "Mistake")},
    {QColor(230, 104, 88), QColor(255, 119, 105), QColor(250, 65, 45), "cross", QT_TRANSLATE_NOOP("Review", "Miss")},
    {QColor(211, 58, 58), QColor(250, 65, 45), QColor(173, 31, 36), "??", QT_TRANSLATE_NOOP("Review", "Blunder")},
};
static_assert(std::size(looks) == chess::labelCount);

// an icon's width for its height: the disc, with the rim showing below it
constexpr qreal iconWide = 478.0 / 495;

// A cross in the middle of `circle`, for a miss
void drawCross(QPainter &painter, const QRectF &circle, const QColor &ink = Qt::white)
{
    const qreal half = circle.width() * 0.2;
    const QPointF c = circle.center();
    painter.setPen(QPen(ink, circle.width() * 0.13, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(c + QPointF(-half, -half), c + QPointF(half, half));
    painter.drawLine(c + QPointF(-half, half), c + QPointF(half, -half));
}

// The shape of a symbol in a disc of radius 1 at (0, 0)
QPainterPath symbolShape(const QString &symbol)
{
    QPainterPath path;
    if (symbol == QStringLiteral("book")) {
        // two pages, open, rising to their outer edges
        path.addPolygon(QPolygonF({{-0.62, -0.34}, {-0.07, -0.24}, {-0.07, 0.44}, {-0.62, 0.34}}));
        path.closeSubpath();
        path.addPolygon(QPolygonF({{0.07, -0.24}, {0.62, -0.34}, {0.62, 0.34}, {0.07, 0.44}}));
        path.closeSubpath();
    } else if (symbol == QStringLiteral("star")) {
        QPolygonF star;
        for (int k = 0; k < 10; ++k) {
            const qreal r = k % 2 ? 0.25 : 0.6, angle = M_PI * (k / 5.0 - 0.5);
            star << QPointF(r * std::cos(angle), 0.04 + r * std::sin(angle));
        }
        path.addPolygon(star);
        path.closeSubpath();
    } else if (symbol == QStringLiteral("thumb")) {
        // the cuff, the hand and the thumb up from it
        QPainterPath cuff, hand, thumb;
        cuff.addRoundedRect(QRectF(-0.6, -0.04, 0.22, 0.54), 0.05, 0.05);
        hand.addRoundedRect(QRectF(-0.32, -0.04, 0.74, 0.54), 0.14, 0.14);
        thumb.moveTo(-0.32, 0.06);
        thumb.lineTo(-0.15, -0.46);
        thumb.quadTo(-0.08, -0.64, 0.05, -0.55);
        thumb.quadTo(0.13, -0.48, 0.1, -0.32);
        thumb.lineTo(0.04, -0.04);
        thumb.closeSubpath();
        path = cuff.united(hand.united(thumb));
    } else if (symbol == QStringLiteral("tick")) {
        QPainterPath line(QPointF(-0.42, 0.02));
        line.lineTo(-0.13, 0.32);
        line.lineTo(0.45, -0.3);
        QPainterPathStroker stroke;
        stroke.setWidth(0.21);
        stroke.setCapStyle(Qt::RoundCap);
        stroke.setJoinStyle(Qt::RoundJoin);
        path = stroke.createStroke(line);
    } else {
        // text, as high as half the disc, at most 1.3 wide, in the middle
        QFont font;
        font.setPixelSize(100);
        font.setWeight(QFont::Black);
        QPainterPath text;
        text.addText(0, 0, font, symbol);
        const QRectF box = text.boundingRect();
        const qreal scale = std::min(1.0 / box.height(), 1.3 / box.width());
        path = QTransform().scale(scale, scale).translate(-box.center().x(), -box.center().y()).map(text);
    }
    return path;
}

// A label's icon, `wide` by `high` pixels: the disc on its rim, which shows below it, with the label's symbol in white
QImage iconImage(Label label, int wide, int high)
{
    QImage image(wide, high, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    const QRectF disc(0, 0, wide, wide);
    painter.setBrush(looks[int(label)].rim);
    painter.drawEllipse(disc.translated(0, high - wide));
    painter.setBrush(looks[int(label)].disc);
    painter.drawEllipse(disc);
    const QString symbol = QString::fromLatin1(looks[int(label)].symbol);
    if (symbol == QStringLiteral("cross")) {
        drawCross(painter, disc);
        return image;
    }
    painter.translate(disc.center());
    painter.scale(wide / 2.0, wide / 2.0);
    painter.setBrush(Qt::white);
    painter.drawPath(symbolShape(symbol));
    if (symbol == QStringLiteral("thumb")) {
        // the fingers, apart
        painter.setPen(QPen(looks[int(label)].disc, 0.05));
        for (qreal y : {0.1, 0.23, 0.36})
            painter.drawLine(QPointF(0.1, y), QPointF(0.42, y));
    }
    return image;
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

QColor labelDiscColor(Label label)
{
    return looks[int(label)].disc;
}

void drawBadge(QPainter &painter, const QRectF &circle, Label label)
{
    // the icon's disc and rim as high as `circle`, in its middle, drawn once for each height in pixels
    static QHash<qint64, QPixmap> scaled;
    const qreal ratio = painter.device()->devicePixelRatioF();
    const int high = qRound(circle.height() * ratio), wide = qRound(high * iconWide);
    if (high <= 0)
        return;
    const qint64 key = qint64(high) * chess::labelCount + int(label);
    if (!scaled.contains(key) && scaled.size() >= 64)
        scaled.clear();
    QPixmap &pixmap = scaled[key];
    if (pixmap.isNull()) {
        pixmap = QPixmap::fromImage(iconImage(label, wide, high));
        pixmap.setDevicePixelRatio(ratio);
    }
    painter.drawPixmap(QPointF(circle.center().x() - wide / ratio / 2, circle.top()), pixmap);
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
