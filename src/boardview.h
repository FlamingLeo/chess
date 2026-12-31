#pragma once

#include <QElapsedTimer>
#include <QWidget>
#include <array>
#include <optional>
#include <vector>

#include "board.h"
#include "review.h"

class QTimer;

// Draws the board and lets the user pick a move by clicking or dragging.
// While the opponent is to move, the user can pick up their own pieces and make premoves, shown as made with their
// squares tinted.
// The right mouse button marks a square with a red tint (click) or draws an arrow (drag); a left click clears them.
// Changes of position slide the pieces that moved and fade out the ones that left the board.
// A row above and below the board shows what the side there has taken and its lead in material. For a review it
// can show an engine's move as an arrow, a move's label as a badge, and an evaluation bar beside the board, and for
// the analysis board a threat as a red arrow. For a position being edited, it tells which square was clicked instead.
class BoardView : public QWidget {
    Q_OBJECT

public:
    explicit BoardView(QWidget *parent = nullptr);

    // a piece in flight: drawn sliding from one square to another
    struct Slide {
        int piece, from, to;
    };

    // the position, with `premoves` shown as made (see chess::Board::premovedSquares) and their squares tinted: those
    // of the side whose piece stands on the first one's square
    void setPosition(const chess::Board &board, bool animate = true, const std::vector<chess::Move> &premoves = {});
    // pieces to show without a game, as in a position being edited, which may not be one that can be played
    void setPieces(const std::array<int, 64> &squares);
    int pieceAt(int sq) const { return squares_[sq]; }
    // While editing, a click on a square sends squareClicked, and nothing is picked up or marked.
    void setEditing(bool editing);
    // lighter squares, for a position off the game's moves
    void setLighter(bool lighter);
    // For the coordinates trainer: the letters and numbers along the edges shown or not; all squares in one colour,
    // with lines between them; a text in large letters over the middle of the board, "" for none.
    void setCoordinatesShown(bool shown);
    bool coordinatesShown() const { return coordinatesShown_; }
    void setBlank(bool blank);
    bool blank() const { return blank_; }
    void setPrompt(const QString &prompt);
    QString prompt() const { return prompt_; }
    // squares filled with a colour of their own, one bit per square, a1 the lowest: for the box a king is kept in
    void setTinted(uint64_t squares, const QColor &color = {});
    uint64_t tinted() const { return tinted_; }
    bool lighter() const { return lighter_; }
    // The squares of every board: an image of boards/ or an imported one, its top left square a light one, or two
    // colours, the light and dark squares', at first the first preset's. Lighter squares are a fifth of the way to
    // white.
    struct Colors {
        const char *name; // translated in the "BoardView" context
        QColor light, dark;
    };
    static const std::vector<Colors> &colorPresets();
    // the images, built in, then imported, by file name without its extension
    static QStringList boardImages();
    // an image's file, empty without one
    static QString boardImageFile(const QString &name);
    // Copies an image file (PNG, JPEG or WebP) into the imported boards, named after the file, in place of an earlier
    // image of that name; an image in use is used again. Returns why it failed, empty if it did not.
    static QString importBoardImage(const QString &file);
    // the image the squares are, or empty for colours
    static QString boardImage();
    // false if the image cannot be read, the squares staying as they were
    static bool setBoardImage(const QString &name);
    static void setBoardColors(const QColor &light, const QColor &dark);
    // the colours, or an image's: the average of its light squares and of its dark ones
    static QColor lightSquares();
    static QColor darkSquares();
    // a piece on a light square, or on a selected one, as the board draws them
    static QPixmap squarePixmap(int piece, int size, qreal devicePixelRatio, bool selected);
    // the same on a round light square
    static QPixmap circlePixmap(int piece, int size, qreal devicePixelRatio);
    // Moves the user may make now; an empty list locks the board. While unlocked, the side to move
    // can pick up any of its pieces, also ones that cannot move. While it is locked, `premoves` are the moves
    // `premover` may premove next, picking up its pieces the same way.
    void setMovable(std::vector<chess::Move> moves, std::vector<chess::Move> premoves = {}, chess::Color premover = chess::White);
    // 0 turns the animation off, also the hint's pulse
    void setAnimationMs(int ms);
    bool animating() const;
    const std::vector<Slide> &slides() const { return slides_; }

    // the pieces a side has taken, by kind (pawns, knights, bishops, rooks, queens), and how far it is ahead
    // in material on the board, counting pawn 1, knight and bishop 3, rook 5, queen 9
    struct Material {
        std::vector<int> taken;
        int ahead;
    };
    Material material(chess::Color side) const;
    void setFlipped(bool flipped);
    bool flipped() const { return flipped_; }
    int selected() const { return selected_; }
    QRectF squareRect(int sq) const;
    // the width at which the board is as large as the height allows, also beside the evaluation bar
    int widthToFillHeight() const;
    void clearMarks();
    const std::vector<int> &markedSquares() const { return markedSquares_; }
    const std::vector<std::pair<int, int>> &arrows() const { return arrows_; }

    // a move, as an arrow in a colour of its own, or a square, as a ring in that colour when `to` is `from`; -1 for none.
    // With `pulse`, for the move to play in a lesson, it has a dark outline and is more opaque and fades a little and
    // back, or stays nearly opaque while the animations are off; a new move's arrow starts opaque.
    void setHint(int from, int to, bool pulse = false);
    std::pair<int, int> hint() const { return hint_; }
    bool hintPulses() const { return hintPulse_; }
    int hintAlpha() const; // the hint's opacity now, 0 to 255
    // a threat: the move the side not to move would make, as a red arrow; -1 for none
    void setThreat(int from, int to);
    std::pair<int, int> threat() const { return threat_; }
    // arrows, or rings where `from` is `to`, each in a colour of its own, under the hint: for notes on moves
    struct Arrow {
        int from;
        int to;
        QColor color;
        bool operator==(const Arrow &) const = default;
    };
    void setNoteArrows(const std::vector<Arrow> &arrows);
    const std::vector<Arrow> &noteArrows() const { return noteArrows_; }
    // a label's badge at the top right corner of a square; -1 for none. On the last move's square, the move's two squares
    // take the colour of the badge's disc.
    void setBadge(int square, chess::Label label = chess::Label::Best);
    int badgeSquare() const { return badgeSquare_; }
    chess::Label badgeLabel() const { return badgeLabel_; }
    // A bar left of the board, filled from White's side to White's chances in percent, with `score` at the end of
    // the side ahead; empty while there is no value.
    void setEvaluationBar(bool shown);
    bool evaluationBarShown() const { return barShown_; }
    void setEvaluation(std::optional<double> whiteWin, const QString &score);
    std::optional<double> evaluation() const { return whiteWin_; }
    QString evaluationText() const { return score_; }
    // The clocks, at the right end of the rows above and below the board: each side's time left in ms, negative for
    // a side's not known, and the side whose clock runs; none without `left`. Under 10 s a clock is red.
    void setClocks(std::optional<std::array<qint64, 2>> left, std::optional<chess::Color> running = std::nullopt);
    const std::optional<std::array<qint64, 2>> &clocks() const { return clocks_; }
    std::optional<chess::Color> runningClock() const { return runningClock_; }
    // The players' names, by colour, at the left end of the same rows, in boxes like the clocks': the side to move's
    // highlighted as a running clock, if `turn` names it. An empty name leaves its row to the taken pieces.
    void setPlayers(const std::array<QString, 2> &names, std::optional<chess::Color> turn);
    QString playerName(chess::Color side) const { return names_[side]; }
    std::optional<chess::Color> turn() const { return turn_; }
    // the box of a side's name, at most 40% of the row wide and narrower where the taken pieces and the clock need
    // the room; empty without a name
    QRectF nameRect(chess::Color side) const;
    // where the pieces a side has taken and its lead are drawn, after its name
    QRectF takenRect(chess::Color side) const;

    QSize sizeHint() const override { return {640, 640}; }
    QSize minimumSizeHint() const override { return {240, 240}; }

signals:
    void moveChosen(int from, int to);
    void premoveChosen(int from, int to);
    // a left click that picked up no piece while premoves were shown
    void premovesCancelled();
    // a piece was dropped on a square it cannot move to
    void illegalDrop();
    // while editing, a left or right click on a square
    void squareClicked(int square, bool right);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QRectF boardRect() const;
    int takenRowHeight() const;
    void drawTaken(QPainter &painter, chess::Color side) const;
    qreal takenWidth(chess::Color side) const;
    // the row of taken pieces above the board or below it
    QRectF takenRow(bool above) const;
    QFont clockFont() const;
    QRectF clockRect(const QRectF &row) const;
    void drawClock(QPainter &painter, const QRectF &row, chess::Color side) const;
    void drawName(QPainter &painter, chess::Color side) const;
    int squareAt(QPointF pos) const;
    bool canPickUp(int sq) const;
    bool canMove(int from, int to) const;
    bool premoving() const { return movable_.empty() && !premovable_.empty(); }
    void animateFrom(const std::array<int, 64> &before);
    void choose(int from, int to);
    void toggleMark(int from, int to);
    int barWidth() const;
    int shownBarWidth() const; // the evaluation bar's width when it is shown
    void drawMark(QPainter &painter, int from, int to, const QColor &color, bool outlined = false) const;
    void updatePulse();
    void drawEvaluationBar(QPainter &painter) const;
    void updateCursor(QPointF pos);

    std::array<int, 64> squares_{};  // as shown, the premoves made
    std::array<int, 64> position_{}; // the position's, for the material
    std::vector<int> captures_;      // taken so far, in order
    chess::Color sideToMove_ = chess::White;
    chess::Move lastMove_{};
    int checkSquare_ = -1;
    std::vector<chess::Move> movable_;
    std::vector<chess::Move> premovable_;
    chess::Color premover_ = chess::White;
    std::vector<chess::Move> premoves_;
    bool flipped_ = false;
    bool editing_ = false;
    bool lighter_ = false;
    bool coordinatesShown_ = true;
    uint64_t tinted_ = 0;
    QColor tintColor_;
    bool blank_ = false;
    QString prompt_;
    int selected_ = -1;
    bool wasSelected_ = false; // the pressed piece was already selected before the press
    bool pressed_ = false;     // the pressed piece follows the mouse
    bool dragging_ = false;    // the mouse moved far enough to make this a drag, not a click
    QPointF pressPos_;
    QPointF mousePos_;
    std::vector<int> markedSquares_;
    std::vector<std::pair<int, int>> arrows_;
    int markFrom_ = -1; // square where a right-button drag started
    std::pair<int, int> hint_{-1, -1};
    bool hintPulse_ = false;
    std::pair<int, int> pulsed_{-1, -1}; // the last hint that pulsed
    QElapsedTimer pulseClock_;           // since it appeared
    QTimer *pulseTimer_;                 // repaints the hint while it pulses
    std::pair<int, int> threat_{-1, -1};
    std::vector<Arrow> noteArrows_;
    int badgeSquare_ = -1;
    chess::Label badgeLabel_ = chess::Label::Best;
    bool barShown_ = false;
    std::optional<double> whiteWin_;
    QString score_;
    std::optional<std::array<qint64, 2>> clocks_;
    std::optional<chess::Color> runningClock_;
    std::array<QString, 2> names_;
    std::optional<chess::Color> turn_;
    int animationMs_ = 200;
    int animationDuration_ = 0;    // of the slides in flight
    QElapsedTimer animationClock_; // since their first frame
    QTimer *frameTimer_;           // repaints once per screen refresh while they fly
    std::vector<Slide> slides_;
    std::vector<std::pair<int, int>> fading_; // square and piece of each piece leaving the board
    int droppedAt_ = -1;                      // a dragged piece just dropped here does not slide again
};
