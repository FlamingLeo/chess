#pragma once

#include <QWidget>
#include <array>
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

    QSize sizeHint() const override { return {200, 76}; }
    QSize minimumSizeHint() const override { return {100, 64}; }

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

    QSize sizeHint() const override { return {200, 76}; }
    QSize minimumSizeHint() const override { return {100, 64}; }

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

// How often players of each rating play some moves in a position: a line per move over the ratings from 400 to
// 2800, in the move's colour, the move played thicker and drawn last, with the move's name at its end in a smaller
// font, moved up or down where names would overlap. A rating can have a vertical line with a caption. Hovering
// shows each move's chance at the nearest rating. It is at least as high as its names.
class RatingGraph : public QWidget {
    Q_OBJECT

public:
    static constexpr int ratingCount = 13; // 400 to 2800 in steps of 200
    struct Line {
        QString move;
        std::array<double, ratingCount> chances{}; // 0 to 1
        QColor color;
        bool played = false;
    };

    explicit RatingGraph(QWidget *parent = nullptr);
    void setLines(std::vector<Line> lines);
    const std::vector<Line> &lines() const { return lines_; }
    // the rating with a line, 0 for none, and its caption
    void setMarker(int rating, const QString &caption);
    int marker() const { return marker_; }
    const QString &markerCaption() const { return markerCaption_; }
    // piece images in the moves' names in place of their letters
    void setPieceIcons(bool on);
    // the chance in percent at the top: the smallest of 20, 40, 60, 80 and 100 that no line goes over
    int top() const;
    // where a line is at the k-th rating, where its name is drawn, and the marker's x
    QPointF pointAt(size_t line, size_t k) const;
    QRectF nameRect(size_t line) const;
    qreal markerX() const;
    // the chances at the rating nearest a point, as in "1200: Bxf3 39%, Nd7 20%", the likeliest first
    QString textAt(QPointF point) const;
    QSize sizeHint() const override { return {280, 130}; }
    QSize minimumSizeHint() const override;

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QFont smallFont() const;
    QFont nameFont(const Line &line) const;
    qreal nameWidth(const Line &line) const;
    QRectF plot() const;
    qreal xOf(double k) const;
    qreal yOf(double chance) const;
    std::vector<qreal> nameMiddles() const;
    std::vector<Line> lines_;
    int marker_ = 0;
    QString markerCaption_;
    bool pieceIcons_ = false;
};
