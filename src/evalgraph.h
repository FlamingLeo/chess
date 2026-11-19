#pragma once

#include <QWidget>
#include <optional>
#include <vector>

// White's chances over a game, a point per position: White's share light from the bottom, Black's dark from the
// top, and a second line of other chances over it. The shown position has a line, chosen positions a coloured dot.
// Clicking picks a position.
class EvalGraph : public QWidget {
    Q_OBJECT

public:
    explicit EvalGraph(QWidget *parent = nullptr);

    // White's chances in percent for each position from the first, empty where not known
    void setChances(std::vector<std::optional<double>> whiteWins);
    const std::vector<std::optional<double>> &chances() const { return chances_; }
    // the second line, the same way
    void setPractical(std::vector<std::optional<double>> whiteWins);
    const std::vector<std::optional<double>> &practical() const { return practical_; }
    // positions with a dot, and its colour
    void setDots(std::vector<std::pair<int, QColor>> dots);
    const std::vector<std::pair<int, QColor>> &dots() const { return dots_; }
    void setCurrent(int position);
    int current() const { return current_; }
    // where a position's point is drawn, at the middle height
    QPointF pointAt(int position) const;

    QSize sizeHint() const override { return {200, 56}; }
    QSize minimumSizeHint() const override { return {100, 48}; }

signals:
    void positionClicked(int position);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QRectF plot() const;
    qreal xOf(int position) const;

    std::vector<std::optional<double>> chances_;
    std::vector<std::optional<double>> practical_;
    std::vector<std::pair<int, QColor>> dots_;
    int current_ = 0;
};

// The time each move of a game took, a bar per move from the position before it to the one after: White's up from
// the middle, Black's down, each in a colour of its own and scaled to the longest. The shown move's bar has a line
// through it. Clicking a bar picks the position after its move.
class TimeGraph : public QWidget {
    Q_OBJECT

public:
    explicit TimeGraph(QWidget *parent = nullptr);

    // a move's time in seconds, empty where not known, whether White made it, and its bar's colour
    struct Bar {
        std::optional<double> seconds;
        bool white;
        QColor color;
    };
    void setBars(std::vector<Bar> bars);
    const std::vector<Bar> &bars() const { return bars_; }
    // the shown position: 0 for the start, i + 1 after move i
    void setCurrent(int position);
    int current() const { return current_; }
    // where move i's bar is drawn; empty where it has none
    QRectF barRect(int move) const;

    QSize sizeHint() const override { return {200, 56}; }
    QSize minimumSizeHint() const override { return {100, 48}; }

signals:
    void positionClicked(int position);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    QRectF plot() const;

    std::vector<Bar> bars_;
    int current_ = 0;
};
