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
    QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void MoveLine::setLine(const QString &caption, const QString &moves)
{
    if (caption == caption_ && moves == moves_)
        return;
    caption_ = caption;
    moves_ = moves;
    updateGeometry();
    update();
}

void MoveLine::setPieceIcons(bool on)
{
    pieceIcons_ = on;
    updateGeometry();
    update();
}

int MoveLine::rowHeight() const
{
    return fontMetrics().lineSpacing();
}

QFont MoveLine::captionFont() const
{
    QFont bold = font();
    bold.setBold(true);
    return bold;
}

std::vector<MoveLine::Placed> MoveLine::layOut(const QString &caption, const QString &moves, int width) const
{
    // the caption, then each move number joined to its move
    std::vector<Placed> placed;
    if (!caption.isEmpty())
        placed.push_back({caption, true, 0, 0, 0});
    for (const QString &word : moves.split(' ', Qt::SkipEmptyParts)) {
        if (!placed.empty() && !placed.back().caption && placed.back().text.endsWith('.'))
            placed.back().text += ' ' + word;
        else
            placed.push_back({word, false, 0, 0, 0});
    }

    // as many on a row as fit, at least one
    const QFontMetricsF metrics(font());
    const qreal space = metrics.horizontalAdvance(' ');
    qreal x = 0;
    int row = 0;
    for (size_t k = 0; k < placed.size(); ++k) {
        Placed &p = placed[k];
        const qreal w = p.caption     ? QFontMetricsF(captionFont()).horizontalAdvance(p.text)
                        : pieceIcons_ ? drawPieceText(nullptr, font(), p.text, 0, {}, 0, rowHeight())
                                      : metrics.horizontalAdvance(p.text);
        if (k > 0 && x + space + w > width) {
            ++row;
            x = 0;
        } else if (k > 0) {
            x += space;
        }
        p.x = x;
        p.row = row;
        p.width = w;
        x += w;
    }
    return placed;
}

void MoveLine::setClickable(bool on)
{
    clickable_ = on;
    setMouseTracking(on);
}

QRectF MoveLine::moveRect(int index) const
{
    int k = 0;
    for (const Placed &p : layOut(caption_, moves_, width()))
        if (!p.caption && k++ == index)
            return QRectF(p.x, p.row * rowHeight(), p.width, rowHeight());
    return {};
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

void MoveLine::mouseMoveEvent(QMouseEvent *event)
{
    if (clickable_)
        setCursor(moveAt(event->position()) >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

void MoveLine::mouseReleaseEvent(QMouseEvent *event)
{
    if (const int index = moveAt(event->position()); clickable_ && event->button() == Qt::LeftButton && index >= 0)
        emit moveClicked(index);
    QWidget::mouseReleaseEvent(event);
}

QStringList MoveLine::rows(const QString &caption, const QString &moves, int width) const
{
    QStringList out;
    for (const Placed &p : layOut(caption, moves, width)) {
        if (p.row >= out.size())
            out << p.text;
        else
            out.back() += ' ' + p.text;
    }
    return out;
}

int MoveLine::heightFor(const QString &caption, const QString &moves, int width) const
{
    return int(rows(caption, moves, width).size()) * rowHeight();
}

void MoveLine::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setPen(palette().color(QPalette::Text));
    const int height = rowHeight();
    for (const Placed &p : layOut(caption_, moves_, width())) {
        const QRectF row(0, p.row * height, width(), height);
        if (p.caption || !pieceIcons_) {
            painter.setFont(p.caption ? captionFont() : font());
            painter.drawText(QRectF(p.x, row.top(), row.right() - p.x, height), Qt::AlignLeft | Qt::AlignVCenter, p.text);
        } else {
            drawPieceText(&painter, font(), p.text, p.x, row, row.center().y(), height);
        }
    }
}
