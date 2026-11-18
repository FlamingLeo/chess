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
