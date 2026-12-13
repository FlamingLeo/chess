#include "evalgraph.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <algorithm>
#include <cmath>

#include "moveline.h"

namespace {

const QColor whiteShare(235, 235, 235);
const QColor blackShare(64, 64, 64);
const QColor practicalLine(200, 70, 200);

} // namespace

EvalGraph::EvalGraph(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
}

void EvalGraph::setChances(std::vector<std::optional<double>> whiteWins)
{
    chances_ = std::move(whiteWins);
    update();
}

void EvalGraph::setPractical(std::vector<std::optional<double>> whiteWins)
{
    practical_ = std::move(whiteWins);
    update();
}

void EvalGraph::setDots(std::vector<std::pair<int, QColor>> dots)
{
    dots_ = std::move(dots);
    update();
}

void EvalGraph::setCurrent(int position)
{
    current_ = position;
    update();
}

QRectF EvalGraph::plot() const
{
    return QRectF(rect()).adjusted(1, 1, -1, -1);
}

qreal EvalGraph::xOf(int position) const
{
    const QRectF r = plot();
    const int n = int(chances_.size());
    return n > 1 ? r.left() + position * r.width() / (n - 1) : r.center().x();
}

QPointF EvalGraph::pointAt(int position) const
{
    return {xOf(position), plot().center().y()};
}

void EvalGraph::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF r = plot();
    p.fillRect(rect(), palette().color(QPalette::Base));
    const auto y = [&r](double win) { return r.top() + (100 - win) / 100 * r.height(); };

    // each run of known positions: Black's share above the curve, White's below
    p.setRenderHint(QPainter::Antialiasing);
    const int n = int(chances_.size());
    for (int i = 0; i < n;) {
        if (!chances_[i]) {
            ++i;
            continue;
        }
        int end = i;
        while (end + 1 < n && chances_[end + 1])
            ++end;
        const qreal left = xOf(i), right = end > i ? xOf(end) : std::min(r.right(), left + 2);
        p.fillRect(QRectF(QPointF(left, r.top()), QPointF(right, r.bottom())), blackShare);
        QPolygonF area{QPointF(left, r.bottom())};
        for (int k = i; k <= end; ++k)
            area << QPointF(end > i ? xOf(k) : left, y(*chances_[k]));
        if (end == i)
            area << QPointF(right, y(*chances_[i]));
        area << QPointF(right, r.bottom());
        p.setPen(Qt::NoPen);
        p.setBrush(whiteShare);
        p.drawPolygon(area);
        i = end + 1;
    }

    // the second line through each run of known points
    p.setPen(QPen(practicalLine, 1.5));
    p.setBrush(Qt::NoBrush);
    QPolygonF run;
    for (int i = 0; i <= int(practical_.size()); ++i) {
        if (i < int(practical_.size()) && i < n && practical_[i]) {
            run << QPointF(xOf(i), y(*practical_[i]));
            continue;
        }
        p.drawPolyline(run);
        run.clear();
    }

    // the middle, the shown position, then the dots
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(QColor(128, 128, 128, 160), 1, Qt::DashLine));
    p.drawLine(QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()));
    if (n > 0) {
        p.setPen(QPen(palette().color(QPalette::Highlight), 2));
        const qreal x = xOf(std::clamp(current_, 0, n - 1));
        p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    }
    p.setRenderHint(QPainter::Antialiasing);
    for (auto [position, color] : dots_) {
        if (position < 0 || position >= n || !chances_[position])
            continue;
        p.setPen(QPen(Qt::white, 1));
        p.setBrush(color);
        p.drawEllipse(QPointF(xOf(position), y(*chances_[position])), 3.5, 3.5);
    }
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(palette().color(QPalette::Mid));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(rect()).adjusted(0, 0, -1, -1));
}

void EvalGraph::mousePressEvent(QMouseEvent *event)
{
    const int n = int(chances_.size());
    if (event->button() != Qt::LeftButton || n == 0)
        return;
    const QRectF r = plot();
    const int position = n > 1 ? int(std::lround((event->position().x() - r.left()) / r.width() * (n - 1))) : 0;
    emit positionClicked(std::clamp(position, 0, n - 1));
}

TimeGraph::TimeGraph(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
}

void TimeGraph::setBars(std::vector<Bar> bars)
{
    bars_ = std::move(bars);
    update();
}

void TimeGraph::setCurrent(int position)
{
    current_ = position;
    update();
}

QRectF TimeGraph::plot() const
{
    return QRectF(rect()).adjusted(1, 1, -1, -1);
}

QRectF TimeGraph::barRect(int move) const
{
    if (move < 0 || move >= int(bars_.size()) || !bars_[size_t(move)].seconds)
        return {};
    double longest = 0;
    for (const Bar &bar : bars_)
        longest = std::max(longest, bar.seconds.value_or(0));
    // a pixel high at least, and a pixel apart where there is room
    const QRectF r = plot();
    const qreal step = r.width() / qreal(bars_.size());
    const qreal height = std::max(1.0, longest > 0 ? *bars_[size_t(move)].seconds / longest * r.height() / 2 : 0);
    const qreal middle = r.center().y();
    return QRectF(r.left() + move * step, bars_[size_t(move)].white ? middle - height : middle, step > 2 ? step - 1 : step, height);
}

void TimeGraph::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF r = plot();
    p.fillRect(rect(), palette().color(QPalette::Base));

    // the middle and the shown move, under the bars
    p.setPen(QPen(QColor(128, 128, 128, 160), 1, Qt::DashLine));
    p.drawLine(QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()));
    if (!bars_.empty()) {
        const qreal step = r.width() / qreal(bars_.size());
        const int position = std::clamp(current_, 0, int(bars_.size()));
        const qreal x = position == 0 ? r.left() : r.left() + (position - 0.5) * step;
        p.setPen(QPen(palette().color(QPalette::Highlight), 2));
        p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    }
    for (int i = 0; i < int(bars_.size()); ++i)
        if (const QRectF bar = barRect(i); !bar.isEmpty())
            p.fillRect(bar, bars_[size_t(i)].color);
    p.setPen(palette().color(QPalette::Mid));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(rect()).adjusted(0, 0, -1, -1));
}

void TimeGraph::mousePressEvent(QMouseEvent *event)
{
    const int n = int(bars_.size());
    if (event->button() != Qt::LeftButton || n == 0)
        return;
    const QRectF r = plot();
    const int move = int(std::floor((event->position().x() - r.left()) / r.width() * n));
    emit positionClicked(std::clamp(move, 0, n - 1) + 1);
}

RatingGraph::RatingGraph(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void RatingGraph::setLines(std::vector<Line> lines)
{
    lines_ = std::move(lines);
    updateGeometry();
    update();
}

QSize RatingGraph::minimumSizeHint() const
{
    return {160, std::max(100, int(std::ceil(double(lines_.size()) * QFontMetricsF(smallFont()).height())))};
}

void RatingGraph::setMarker(int rating, const QString &caption)
{
    marker_ = rating;
    markerCaption_ = caption;
    update();
}

void RatingGraph::setPieceIcons(bool on)
{
    pieceIcons_ = on;
    update();
}

int RatingGraph::top() const
{
    double most = 0;
    for (const Line &line : lines_)
        most = std::max(most, *std::max_element(line.chances.begin(), line.chances.end()));
    for (int top : {20, 40, 60, 80})
        if (most * 100 <= top)
            return top;
    return 100;
}

QFont RatingGraph::smallFont() const
{
    QFont small = font();
    if (small.pointSizeF() > 0)
        small.setPointSizeF(small.pointSizeF() * 0.85);
    else
        small.setPixelSize(std::max(8, int(small.pixelSize() * 0.85)));
    return small;
}

QFont RatingGraph::nameFont(const Line &line) const
{
    QFont name = smallFont();
    name.setBold(line.played);
    return name;
}

qreal RatingGraph::nameWidth(const Line &line) const
{
    const QFont name = nameFont(line);
    const QFontMetricsF metrics(name);
    return pieceIcons_ ? drawPieceText(nullptr, name, line.move, 0, {}, 0, metrics.height()) : metrics.horizontalAdvance(line.move);
}

// the plot: room on the left for the percentages, above for the marker's caption, below for the ratings and on the
// right for the names
QRectF RatingGraph::plot() const
{
    const QFontMetricsF small(smallFont());
    qreal names = 0;
    for (const Line &line : lines_)
        names = std::max(names, nameWidth(line));
    const qreal left = small.horizontalAdvance(QStringLiteral("100%")) + 10;
    return QRectF(QPointF(left, small.height() + 6), QPointF(width() - names - 10, height() - small.height() - 6));
}

qreal RatingGraph::xOf(double k) const
{
    const QRectF r = plot();
    return r.left() + k * r.width() / (ratingCount - 1);
}

qreal RatingGraph::yOf(double chance) const
{
    const QRectF r = plot();
    return r.bottom() - std::min(1.0, chance * 100 / top()) * r.height();
}

QPointF RatingGraph::pointAt(size_t line, size_t k) const
{
    return {xOf(double(k)), yOf(lines_[line].chances[k])};
}

qreal RatingGraph::markerX() const
{
    return xOf(std::clamp((marker_ - 400) / 200.0, 0.0, double(ratingCount - 1)));
}

// the names' middles: at their lines' ends, then moved apart where they are closer than a name's height, kept in
// the widget where there is room
std::vector<qreal> RatingGraph::nameMiddles() const
{
    const qreal height = QFontMetricsF(smallFont()).height();
    const qreal lowest = this->height() - height / 2;
    std::vector<size_t> order(lines_.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::vector<qreal> middles(lines_.size());
    for (size_t i = 0; i < lines_.size(); ++i)
        middles[i] = pointAt(i, ratingCount - 1).y();
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return middles[a] < middles[b]; });
    // down from the top, then up from the bottom where the last went past it
    for (size_t k = 0; k < order.size(); ++k)
        middles[order[k]] = std::max(middles[order[k]], k == 0 ? height / 2 : middles[order[k - 1]] + height);
    for (size_t k = order.size(); k-- > 0;)
        middles[order[k]] = std::min(middles[order[k]], k + 1 == order.size() ? lowest : middles[order[k + 1]] - height);
    return middles;
}

QRectF RatingGraph::nameRect(size_t line) const
{
    const qreal height = QFontMetricsF(smallFont()).height();
    return QRectF(plot().right() + 8, nameMiddles()[line] - height / 2, nameWidth(lines_[line]), height);
}

QString RatingGraph::textAt(QPointF point) const
{
    if (lines_.empty())
        return {};
    const QRectF r = plot();
    const size_t k = size_t(std::clamp(std::lround((point.x() - r.left()) / r.width() * (ratingCount - 1)), 0L, long(ratingCount - 1)));
    std::vector<const Line *> order;
    for (const Line &line : lines_)
        order.push_back(&line);
    std::stable_sort(order.begin(), order.end(), [k](const Line *a, const Line *b) { return a->chances[k] > b->chances[k]; });
    QStringList parts;
    for (const Line *line : order)
        parts << (line->chances[k] < 0.01 ? tr("%1 <1%").arg(line->move) : tr("%1 %2%").arg(line->move).arg(std::lround(line->chances[k] * 100)));
    return tr("%1: %2").arg(400 + 200 * int(k)).arg(parts.join(QStringLiteral(", ")));
}

bool RatingGraph::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        const QString text = textAt(help->pos());
        if (text.isEmpty())
            QToolTip::hideText();
        else
            QToolTip::showText(help->globalPos(), text, this);
        return true;
    }
    return QWidget::event(event);
}

void RatingGraph::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRectF r = plot();
    const QColor text = palette().color(QPalette::Text);
    QColor faint = text;
    faint.setAlphaF(0.25);
    const QFont small = smallFont();
    const QFontMetricsF smallMetrics(small);
    p.setFont(small);

    // the percentages with a line across at each, and the ratings
    const int top = this->top();
    for (int percent : {0, top / 2, top}) {
        const qreal y = yOf(percent / 100.0);
        p.setPen(QPen(faint, 1));
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        p.setPen(text);
        p.drawText(QRectF(0, y - smallMetrics.height() / 2, r.left() - 8, smallMetrics.height()), Qt::AlignRight | Qt::AlignVCenter, tr("%1%").arg(percent));
    }
    // the last ends at the plot's edge, clear of the names
    for (int k = 0; k < ratingCount; k += 4) {
        const QString rating = QString::number(400 + 200 * k);
        const qreal width = smallMetrics.horizontalAdvance(rating);
        p.drawText(QRectF(std::clamp(xOf(k) - width / 2, 0.0, r.right() - width), r.bottom() + 6, width, smallMetrics.height()), Qt::AlignCenter, rating);
    }

    // the marker and its caption, kept clear of the names
    if (marker_ > 0) {
        const qreal x = markerX();
        QColor mark = text;
        mark.setAlphaF(0.55);
        p.setPen(QPen(mark, 1));
        p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
        const qreal width = smallMetrics.horizontalAdvance(markerCaption_);
        p.setPen(text);
        p.drawText(QRectF(std::clamp(x - width / 2, 0.0, std::max(0.0, r.right() - width)), 0, width, smallMetrics.height()), Qt::AlignCenter,
                   markerCaption_);
    }

    // the lines, the move played's last, then the names
    p.setRenderHint(QPainter::Antialiasing);
    std::vector<size_t> order;
    for (size_t i = 0; i < lines_.size(); ++i)
        if (!lines_[i].played)
            order.push_back(i);
    for (size_t i = 0; i < lines_.size(); ++i)
        if (lines_[i].played)
            order.push_back(i);
    for (size_t i : order) {
        QPolygonF points;
        for (size_t k = 0; k < size_t(ratingCount); ++k)
            points << pointAt(i, k);
        p.setPen(QPen(lines_[i].color, lines_[i].played ? 3.5 : 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(points);
    }
    for (size_t i : order) {
        const QRectF name = nameRect(i);
        p.setPen(lines_[i].color);
        if (pieceIcons_)
            drawPieceText(&p, nameFont(lines_[i]), lines_[i].move, name.left(), name, name.center().y(), name.height());
        else {
            p.setFont(nameFont(lines_[i]));
            p.drawText(name, Qt::AlignLeft | Qt::AlignVCenter, lines_[i].move);
        }
    }
}
