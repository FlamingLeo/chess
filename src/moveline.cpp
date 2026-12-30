#include "moveline.h"

#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <algorithm>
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
    // ‹ and ›, a row high and narrow
    previous_ = new QToolButton(this);
    previous_->setObjectName("linePrevious");
    previous_->setText(QStringLiteral("\u2039"));
    previous_->setToolTip(tr("The moves before"));
    next_ = new QToolButton(this);
    next_->setObjectName("lineNext");
    next_->setText(QStringLiteral("\u203a"));
    next_->setToolTip(tr("The moves after"));
    for (QToolButton *button : {previous_, next_}) {
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->hide();
    }
    connect(previous_, &QToolButton::clicked, this, [this] { turnPage(false); });
    connect(next_, &QToolButton::clicked, this, [this] { turnPage(true); });
}

void MoveLine::setLine(const QString &moves)
{
    if (moves == moves_)
        return;
    // each move number joined to its move
    QStringList words;
    for (const QString &word : moves.split(' ', Qt::SkipEmptyParts)) {
        if (!words.isEmpty() && words.back().endsWith('.'))
            words.back() += ' ' + word;
        else
            words << word;
    }
    // the page kept while the moves up to it are the same
    if (first_ > words.size() || words.mid(0, first_) != words_.mid(0, first_)) {
        first_ = 0;
        pages_.clear();
    }
    moves_ = moves;
    words_ = words;
    hovered_ = -1;
    showPager();
    update();
}

void MoveLine::setPieceIcons(bool on)
{
    pieceIcons_ = on;
    showPager();
    update();
}

int MoveLine::pagerButtonWidth() const
{
    return std::max(rowHeight() / 2, fontMetrics().horizontalAdvance(QChar(0x203a)) + 6);
}

qreal MoveLine::wordWidth(const QString &word) const
{
    return pieceIcons_ ? drawPieceText(nullptr, font(), word, 0, {}, 0, rowHeight()) : QFontMetricsF(font()).horizontalAdvance(word);
}

bool MoveLine::paged() const
{
    if (first_ > 0)
        return true;
    bool cut = false;
    layOut(width(), &cut);
    return cut;
}

void MoveLine::turnPage(bool forward)
{
    if (forward) {
        const std::vector<Placed> placed = layOut();
        if (placed.empty() || placed.back().index + 1 >= words_.size())
            return;
        pages_.push_back(first_);
        first_ = placed.back().index + 1;
    } else {
        if (pages_.empty())
            return;
        first_ = pages_.back();
        pages_.pop_back();
    }
    hovered_ = -1;
    emit moveHovered(-1);
    showPager();
    update();
}

// › at the right end where there is a page after, ‹ beside it where there is one before
void MoveLine::showPager()
{
    const int side = pagerButtonWidth(), top = (height() - rowHeight()) / 2;
    next_->setGeometry(width() - side, top, side, rowHeight());
    previous_->setGeometry(width() - 2 * side - 2, top, side, rowHeight());
    bool cut = false;
    const bool some = !layOut(&cut).empty();
    previous_->setVisible(first_ > 0);
    next_->setVisible(some && cut);
}

void MoveLine::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    showPager();
}

int MoveLine::rowHeight() const
{
    return fontMetrics().lineSpacing();
}

std::vector<MoveLine::Placed> MoveLine::layOut(bool *cut) const
{
    if (!paged())
        return layOut(width(), cut);
    return layOut(width() - (first_ > 0 ? 2 * pagerButtonWidth() + 2 : pagerButtonWidth()), cut);
}

std::vector<MoveLine::Placed> MoveLine::layOut(qreal room, bool *cut) const
{
    // from the page's first move, numbered if it is Black's, as many as fit
    const qreal space = QFontMetricsF(font()).horizontalAdvance(' ');
    std::vector<Placed> placed;
    qreal x = 0;
    for (int k = first_; k < words_.size(); ++k) {
        QString word = words_[k];
        if (k == first_ && k > 0 && !word.contains(' '))
            word = words_[k - 1].section('.', 0, 0) + QStringLiteral("... ") + word;
        const qreal w = wordWidth(word);
        const qreal start = k > first_ ? x + space : 0;
        if (start + w > room) {
            if (cut)
                *cut = true;
            return placed;
        }
        placed.push_back({word, start, w, k});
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
    QStringList texts;
    for (const Placed &p : layOut())
        texts << p.text;
    return texts.isEmpty() ? QStringLiteral("\u2026") : texts.join(' ');
}

void MoveLine::setClickable(bool on)
{
    clickable_ = on;
    if (!on)
        unsetCursor();
}

QRectF MoveLine::moveRect(int index) const
{
    for (const Placed &p : layOut())
        if (p.index == index)
            return QRectF(p.x, (height() - rowHeight()) / 2, p.width, rowHeight());
    return {};
}

int MoveLine::moveAt(QPointF pos) const
{
    for (const Placed &p : layOut())
        if (QRectF(p.x, (height() - rowHeight()) / 2, p.width, rowHeight()).contains(pos))
            return p.index;
    return -1;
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
    const std::vector<Placed> placed = layOut();
    // the move under the mouse on a tint of the highlight
    for (const Placed &p : placed)
        if (p.index == hovered_) {
            QColor tint = palette().color(QPalette::Highlight);
            tint.setAlphaF(0.25);
            painter.fillRect(QRectF(p.x - 2, row.top(), p.width + 4, height), tint);
        }
    for (const Placed &p : placed) {
        if (pieceIcons_) {
            drawPieceText(&painter, font(), p.text, p.x, row, row.center().y(), height);
            painter.setFont(font());
        } else {
            painter.drawText(QRectF(p.x, row.top(), row.right() - p.x, height), Qt::AlignLeft | Qt::AlignVCenter, p.text);
        }
    }
    if (placed.empty())
        painter.drawText(row, Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("\u2026"));
}
