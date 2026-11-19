#include "evalgraph.h"

#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>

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
