#include "moveline.h"

#include <QMouseEvent>
#include <QPainter>
#include <cmath>

#include "board.h"
#include "pieces.h"

using namespace chess;

qreal drawPieceText(QPainter *painter, const QFont &font, const QString &text, qreal x, const QRectF &row, qreal middle, qreal icon)
{
    static const QString letters = QStringLiteral("NBRQK"); // PieceType order from Knight
    const QFontMetricsF metrics(font);
    const Color color = painter && painter->pen().color().lightness() > 128 ? White : Black;
    if (painter)
        painter->setFont(font);
    const qreal start = x;
    QString run;
    const auto drawRun = [&] {
        if (painter)
            painter->drawText(QRectF(x, row.top(), row.right() - x, row.height()), Qt::AlignLeft | Qt::AlignVCenter, run);
        x += metrics.horizontalAdvance(run);
        run.clear();
    };
    for (QChar c : text) {
        const int i = letters.indexOf(c);
        if (i < 0) {
            run += c;
            continue;
        }
        drawRun();
        if (painter)
            drawPiece(*painter, QRectF(std::round(x), std::round(middle - icon / 2), icon, icon), makePiece(color, PieceType(Knight + i)));
        x += icon * 0.9; // the images have a margin
    }
    drawRun();
    return x - start;
}

MoveLine::MoveLine(QWidget *parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    setMouseTracking(true);
}

void MoveLine::setLine(const QString &moves)
{
    if (moves == moves_)
        return;
    moves_ = moves;
    hovered_ = -1;
    update();
}

void MoveLine::setPieceIcons(bool on)
{
    pieceIcons_ = on;
    update();
}

int MoveLine::rowHeight() const
{
    return fontMetrics().lineSpacing();
}

std::vector<MoveLine::Placed> MoveLine::layOut(bool *cut) const
{
    // each move number joined to its move
    QStringList words;
    for (const QString &word : moves_.split(' ', Qt::SkipEmptyParts)) {
        if (!words.isEmpty() && words.back().endsWith('.'))
            words.back() += ' ' + word;
        else
            words << word;
    }

    // as many as fit, with room for the ellipsis after them if not all do
    const QFontMetricsF metrics(font());
    const qreal space = metrics.horizontalAdvance(' ');
    const qreal more = space + metrics.horizontalAdvance(QChar(0x2026));
    std::vector<Placed> placed;
    qreal x = 0;
    for (int k = 0; k < words.size(); ++k) {
        const qreal w = pieceIcons_ ? drawPieceText(nullptr, font(), words[k], 0, {}, 0, rowHeight()) : metrics.horizontalAdvance(words[k]);
        const qreal start = k > 0 ? x + space : 0;
        if (start + w + (k + 1 < words.size() ? more : 0) > width()) {
            if (cut)
                *cut = true;
            return placed;
        }
        placed.push_back({words[k], start, w});
        x = start + w;
    }
    if (cut)
        *cut = false;
    return placed;
}

QString MoveLine::shownText() const
{
    if (moves_.isEmpty())
        return QStringLiteral("\u2013");
    bool cut = false;
    QStringList texts;
    for (const Placed &p : layOut(&cut))
        texts << p.text;
    if (cut)
        texts << QStringLiteral("\u2026");
    return texts.join(' ');
}

void MoveLine::setClickable(bool on)
{
    clickable_ = on;
    if (!on)
        unsetCursor();
}

QRectF MoveLine::moveRect(int index) const
{
    const std::vector<Placed> placed = layOut();
    if (index < 0 || index >= int(placed.size()))
        return {};
    return QRectF(placed[size_t(index)].x, (height() - rowHeight()) / 2, placed[size_t(index)].width, rowHeight());
}

int MoveLine::moveAt(QPointF pos) const
{
    for (int k = 0;; ++k) {
        const QRectF r = moveRect(k);
        if (r.isEmpty())
            return -1;
        if (r.contains(pos))
            return k;
    }
}

void MoveLine::hover(int index)
{
    if (index == hovered_)
        return;
    hovered_ = index;
    update();
    emit moveHovered(index);
}

void MoveLine::mouseMoveEvent(QMouseEvent *event)
{
    const int index = moveAt(event->position());
    if (clickable_)
        setCursor(index >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    hover(index);
    QWidget::mouseMoveEvent(event);
}

void MoveLine::leaveEvent(QEvent *event)
{
    hover(-1);
    QWidget::leaveEvent(event);
}

void MoveLine::mouseReleaseEvent(QMouseEvent *event)
{
    if (const int index = moveAt(event->position()); clickable_ && event->button() == Qt::LeftButton && index >= 0)
        emit moveClicked(index);
    QWidget::mouseReleaseEvent(event);
}

void MoveLine::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setPen(palette().color(QPalette::Text));
    painter.setFont(font());
    const int height = rowHeight();
    const QRectF row(0, (this->height() - height) / 2, width(), height);
    if (moves_.isEmpty()) {
        painter.drawText(row, Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("\u2013"));
        return;
    }
    bool cut = false;
    const std::vector<Placed> placed = layOut(&cut);
    // the move under the mouse on a tint of the highlight
    if (hovered_ >= 0 && hovered_ < int(placed.size())) {
        QColor tint = palette().color(QPalette::Highlight);
        tint.setAlphaF(0.25);
        const Placed &p = placed[size_t(hovered_)];
        painter.fillRect(QRectF(p.x - 2, row.top(), p.width + 4, height), tint);
    }
    qreal end = 0;
    for (const Placed &p : placed) {
        if (pieceIcons_) {
            drawPieceText(&painter, font(), p.text, p.x, row, row.center().y(), height);
            painter.setFont(font());
        } else {
            painter.drawText(QRectF(p.x, row.top(), row.right() - p.x, height), Qt::AlignLeft | Qt::AlignVCenter, p.text);
        }
        end = p.x + p.width;
    }
    if (cut) {
        const qreal x = placed.empty() ? 0 : end + QFontMetricsF(font()).horizontalAdvance(' ');
        painter.drawText(QRectF(x, row.top(), row.right() - x, height), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("\u2026"));
    }
}
