#include "badges.h"

#include <QCoreApplication>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <algorithm>
#include <array>
#include <iterator>

using chess::Label;

namespace {

const struct {
    const char *icon; // in icons/
    QColor color;
    const char *name;
} looks[] = {
    {"book", QColor(165, 131, 90), QT_TRANSLATE_NOOP("Review", "Book")},
    {"brilliant", QColor(31, 165, 160), QT_TRANSLATE_NOOP("Review", "Brilliant")},
    {"great", QColor(92, 139, 176), QT_TRANSLATE_NOOP("Review", "Great")},
    {"tricky", QColor(110, 92, 222), QT_TRANSLATE_NOOP("Review", "Tricky")},
    {"best", QColor(61, 154, 70), QT_TRANSLATE_NOOP("Review", "Best")},
    {"excellent", QColor(95, 174, 73), QT_TRANSLATE_NOOP("Review", "Excellent")},
    {"good", QColor(138, 166, 115), QT_TRANSLATE_NOOP("Review", "Good")},
    {"inaccuracy", QColor(214, 162, 30), QT_TRANSLATE_NOOP("Review", "Inaccuracy")},
    {"mistake", QColor(229, 131, 44), QT_TRANSLATE_NOOP("Review", "Mistake")},
    {"miss", QColor(230, 104, 88), QT_TRANSLATE_NOOP("Review", "Miss")},
    {"blunder", QColor(211, 58, 58), QT_TRANSLATE_NOOP("Review", "Blunder")},
};
static_assert(std::size(looks) == chess::labelCount);

// the icons, 512 pixels square: a disc 478 wide at (17, 17) and its rim under it, together 495 high
const QRect iconPart(17, 17, 478, 495);

// each label's icon cut to its disc and rim
const std::array<QImage, chess::labelCount> &icons()
{
    static const std::array<QImage, chess::labelCount> images = [] {
        std::array<QImage, chess::labelCount> out;
        for (int k = 0; k < chess::labelCount; ++k)
            out[k] = QImage(QStringLiteral(":/icons/%1.png").arg(looks[k].icon)).copy(iconPart).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        return out;
    }();
    return images;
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

QColor labelDiscColor(Label label)
{
    // just inside the disc's left edge, half way down
    return icons()[int(label)].pixelColor(11, iconPart.width() / 2);
}

void drawBadge(QPainter &painter, const QRectF &circle, Label label)
{
    // the icon's disc and rim as high as `circle`, in its middle, scaled once for each height in pixels
    static QHash<qint64, QPixmap> scaled;
    const qreal ratio = painter.device()->devicePixelRatioF();
    const int high = qRound(circle.height() * ratio), wide = qRound(high * qreal(iconPart.width()) / iconPart.height());
    if (high <= 0)
        return;
    const qint64 key = qint64(high) * chess::labelCount + int(label);
    if (!scaled.contains(key) && scaled.size() >= 64)
        scaled.clear();
    QPixmap &pixmap = scaled[key];
    if (pixmap.isNull()) {
        pixmap = QPixmap::fromImage(icons()[int(label)].scaled(wide, high, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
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
