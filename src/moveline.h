#pragma once

#include <QStringList>
#include <QWidget>
#include <vector>

class QPainter;

// Draws `text` from `x` in `row`, with piece images in place of the piece letters N, B, R, Q and K, each `icon`
// pixels square and centred at the height `middle`, in the painter's pen colour: white pieces for a light pen and
// black ones for a dark one. Returns the width it takes; without a painter it only measures.
qreal drawPieceText(QPainter *painter, const QFont &font, const QString &text, qreal x, const QRectF &row, qreal middle, qreal icon);

// A line of moves, as in "14. Nf3 Nc6 15. O-O", on one row: as many whole moves as fit, each with its number, then
// "…" if not all do; a dash for an empty line. While pieceIcons is on, piece images a row high stand in for the
// letters. The mouse over a move marks it and sends its index, -1 once it is off the moves. While clickable, a click
// on a move sends its index, and the cursor is a hand over the moves.
class MoveLine : public QWidget {
    Q_OBJECT

public:
    explicit MoveLine(QWidget *parent = nullptr);
    void setLine(const QString &moves);
    const QString &moves() const { return moves_; }
    // the text shown: the moves that fit, with " …" after them if not all do, or the dash
    QString shownText() const;
    void setPieceIcons(bool on);
    bool pieceIcons() const { return pieceIcons_; }
    void setClickable(bool on);
    // where the line's move `index` is, with its number; empty if it is not shown
    QRectF moveRect(int index) const;
    int rowHeight() const;
    QSize sizeHint() const override { return {100, rowHeight()}; }
    QSize minimumSizeHint() const override { return {0, rowHeight()}; }

signals:
    void moveClicked(int index);
    void moveHovered(int index);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    // a move with its number, where it goes
    struct Placed {
        QString text;
        qreal x;
        qreal width;
    };
    // the moves that fit, and whether some do not
    std::vector<Placed> layOut(bool *cut = nullptr) const;
    // the index of the move at `pos`, -1 if there is none
    int moveAt(QPointF pos) const;
    void hover(int index);

    QString moves_;
    bool pieceIcons_ = false;
    bool clickable_ = false;
    int hovered_ = -1;
};
