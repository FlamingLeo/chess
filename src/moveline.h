#pragma once

#include <QStringList>
#include <QWidget>
#include <vector>

class QPainter;

// Draws `text` from `x` in `row`, with piece images in place of the piece letters N, B, R, Q and K, each `icon`
// pixels square and centred at the height `middle`, in the painter's pen colour: white pieces for a light pen and
// black ones for a dark one. Returns the width it takes; without a painter it only measures.
qreal drawPieceText(QPainter *painter, const QFont &font, const QString &text, qreal x, const QRectF &row, qreal middle, qreal icon);

// A line of moves after a bold caption, as in "Best: 14. Nf3 Nc6 15. O-O", in rows that break between moves, each
// move number on the row of its move. While pieceIcons is on, piece images a row high stand in for the letters.
// While clickable, a click on a move sends its index in the line, and the cursor is a hand over the moves.
class MoveLine : public QWidget {
    Q_OBJECT

public:
    explicit MoveLine(QWidget *parent = nullptr);
    void setLine(const QString &caption, const QString &moves);
    const QString &caption() const { return caption_; }
    const QString &moves() const { return moves_; }
    void setPieceIcons(bool on);
    bool pieceIcons() const { return pieceIcons_; }
    void setClickable(bool on);
    // where the line's move `index` is, with its number; empty if there is no such move
    QRectF moveRect(int index) const;
    // a line's rows in `width`, and their height; a row is a line of text high
    QStringList rows(const QString &caption, const QString &moves, int width) const;
    int heightFor(const QString &caption, const QString &moves, int width) const;
    int rowHeight() const;

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return heightFor(caption_, moves_, width); }
    QSize sizeHint() const override { return {100, heightForWidth(width())}; }

signals:
    void moveClicked(int index);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    // the caption and each move with its number, where they go
    struct Placed {
        QString text;
        bool caption;
        qreal x;
        int row;
        qreal width;
    };
    std::vector<Placed> layOut(const QString &caption, const QString &moves, int width) const;
    QFont captionFont() const;
    // the index of the move at `pos`, -1 if there is none
    int moveAt(QPointF pos) const;

    QString caption_;
    QString moves_;
    bool pieceIcons_ = false;
    bool clickable_ = false;
};
