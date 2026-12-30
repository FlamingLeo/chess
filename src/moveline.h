#pragma once

#include <QStringList>
#include <QWidget>
#include <vector>

class QPainter;
class QToolButton;

// Draws `text` from `x` in `row`, with piece images in place of the piece letters N, B, R, Q and K, each `icon`
// pixels square and centred at the height `middle`, in the painter's pen colour: white pieces for a light pen and
// black ones for a dark one. Returns the width it takes; without a painter it only measures.
qreal drawPieceText(QPainter *painter, const QFont &font, const QString &text, qreal x, const QRectF &row, qreal middle, qreal icon);

// A line of moves, as in "14. Nf3 Nc6 15. O-O", on one row: as many whole moves as fit, each with its number; a dash
// for an empty line. A line that does not fit is in pages: › at the right end goes on to the next page and ‹ beside
// it back, each shown where there is a page that way; a page from Black's move numbers it, as in "15... Be7". "…"
// stands alone where not even one move fits. A new line keeps the page where its moves up to the page are the same. While pieceIcons is on, piece images a row high stand in for the letters. The mouse over a
// move marks it and sends its index in the line, -1 once it is off the moves. While clickable, a click on a move
// sends its index, and the cursor is a hand over the moves.
class MoveLine : public QWidget {
    Q_OBJECT

public:
    explicit MoveLine(QWidget *parent = nullptr);
    void setLine(const QString &moves);
    const QString &moves() const { return moves_; }
    // the text shown: the page's moves that fit, the dash, or "…"
    QString shownText() const;
    void setPieceIcons(bool on);
    bool pieceIcons() const { return pieceIcons_; }
    void setClickable(bool on);
    // where the line's move `index` is, with its number; empty if it is not shown
    QRectF moveRect(int index) const;
    int rowHeight() const;
    // the width of ‹ and of ›, 2 pixels apart
    int pagerButtonWidth() const;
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
    void resizeEvent(QResizeEvent *event) override;

private:
    // a move with its number, where it goes, and its index in the line
    struct Placed {
        QString text;
        qreal x;
        qreal width;
        int index;
    };
    // the moves of the page that fit in `room` pixels, and whether some after them do not
    std::vector<Placed> layOut(qreal room, bool *cut = nullptr) const;
    // the page's moves, beside › on the first page and ‹ › on the others
    std::vector<Placed> layOut(bool *cut = nullptr) const;
    // whether the line has pages, as it does not fit
    bool paged() const;
    qreal wordWidth(const QString &word) const;
    void turnPage(bool forward);
    void showPager();
    // the index of the move at `pos`, -1 if there is none
    int moveAt(QPointF pos) const;
    void hover(int index);

    QString moves_;
    QStringList words_; // each move with its number, if it has one
    int first_ = 0;     // the page's first move
    std::vector<int> pages_; // the first moves of the pages before
    QToolButton *previous_;
    QToolButton *next_;
    bool pieceIcons_ = false;
    bool clickable_ = false;
    int hovered_ = -1;
};
