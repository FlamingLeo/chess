#pragma once

#include <random>
#include <vector>

#include "boardview.h"
#include "courses.h"
#include "review.h"
#include "stockfish.h"
#include "studytopic.h"

class QComboBox;
class QLabel;
class QPushButton;
class QTimer;
class QTreeWidget;

// The basic endgames, a topic of the Study mode: lessons of one kind of endgame each, in stages, from
// courses/endgames.txt, each lesson for one side. Learn plays a stage's line move by move with its notes, the move to
// play shown with an arrow. Practise starts from the stage's position or one of its practice positions, at random and
// seen in a mirror half the time, against Stockfish, which judges each move: exactly where the Syzygy tablebases have
// the position, else by its evaluation. The side with more material plays to win, by promoting the pawn or mating
// within a limit of moves; the other plays to draw, by holding for a number of moves or reaching a draw. A move that
// throws the result away is shown with a cross and taken back, with Stockfish's answer to it in the notes. The stages
// learned and done, and the lesson and stage chosen, are kept for the next run.
class EndgamesTopic : public StudyTopic {
    Q_OBJECT
public:
    explicit EndgamesTopic(BoardView *view, QObject *parent = nullptr);
    QString name() const override;
    QString chooseTitle() const override;
    QGroupBox *exerciseBox() const override { return box_; }
    QFrame *notesSection() const override { return notes_; }
    QWidget *chooser() const override { return chooser_; }
    QLabel *notesLabel() const override { return note_; }
    QString notes() const override;
    void start() override;
    // Leaves the stage as it is for the next start(), without a move being judged, a hint being searched or a wrong
    // move shown.
    void stop() override;
    StatusText status() const override;
    QString progress() const override;
    void forgetProgress() override;

    static constexpr int winMoves = 30;  // the moves to promote or mate in, playing to win
    static constexpr int holdMoves = 10; // the moves to hold, playing to draw
    // the position with files a and h swapped, and the rest the same
    static std::string mirrored(const std::string &fen);
    // whether `side` plays to win: it has more material, counting a pawn 1, a knight or bishop 3, a rook 5, a queen 9
    static bool playsToWin(const chess::Board &board, chess::Color side);
    // Whether a score for the side after its move keeps the result it plays for: with `exact` a tablebase win or a
    // mate, or no tablebase loss or mate against it; else a win by 3 pawns or a mate, or a loss by under 2 pawns.
    static bool keepsResult(chess::Score score, bool win, bool exact);
    // whether the folder has the Syzygy table of the board's pieces
    static bool hasTable(const QString &folder, const chess::Board &board);

private:
    enum class Phase { Idle, Learning, Learned, Practising, Won, Held, OutOfMoves, Drawn, Stopped };
    const chess::Course &lesson(int index) const { return lessons_[size_t(index)]; }
    const chess::CourseLine &stage(int lesson, int index) const { return lessons_[size_t(lesson)].lines[size_t(index)]; }
    int chosenLesson() const;
    int chosenStage() const;
    chess::Board stageStart(int lesson, int index) const;
    QString stageKey(int lesson, int index) const;
    bool learned(int lesson, int index) const;
    int done(int lesson, int index) const;
    chess::Color userSide() const;
    bool win() const { return playsToWin(start_, userSide()); }
    void refreshList();
    void showStages();
    void showChosen();
    void startStage(int lesson, int index, bool learn);
    void beginPractice(bool samePosition);
    void again();
    void next();
    void hint();
    void moveChosen(int from, int to);
    void judged(int id, const std::vector<Stockfish::Line> &lines);
    void stockfishFailed(const QString &message);
    void search(const chess::Board &board);
    void reply();
    void play(chess::Move move, bool byUser, bool withSound = true);
    void showWrong(chess::Move move, const QString &reason);
    void ended(const QString &how);
    void finish();
    bool userTurn() const;
    bool running() const { return phase_ == Phase::Learning || phase_ == Phase::Practising; }
    void showBoard(bool animate = true);
    void showWidgets();
    QString drawReason(chess::Result result) const;
    QString drawNote(chess::Result result, const QString &played) const;
    QString learnNotes() const;
    std::vector<chess::NoteArrow> learnArrows() const;

    BoardView *view_;
    std::vector<chess::Course> lessons_;
    QGroupBox *box_;
    QFrame *notes_;
    QLabel *note_;
    QPushButton *hint_;
    QPushButton *again_;
    QPushButton *next_;
    QWidget *chooser_;
    CountChoice *lessonChoice_;
    QTreeWidget *stages_;
    QPushButton *learnButton_;
    QPushButton *practiseButton_;
    QTimer *replyTimer_; // the opponent's reply after a moment
    QTimer *wrongTimer_; // takes a wrong move back after a moment
    Stockfish *stockfish_ = nullptr;
    bool started_ = false;
    bool wasFlipped_ = false; // the board, before start()
    Phase phase_ = Phase::Idle;
    int lesson_ = 0;
    int stage_ = 0;
    bool learn_ = true;
    chess::Board start_; // of the stage being played
    chess::Board board_;
    chess::Move pending_{};   // the user's move Stockfish is judging
    chess::Move reply_{};     // the opponent's move to come in practice
    chess::Move wrongMove_{};
    QString wrongReason_; // for the status, while the wrong move is shown
    QString moveNote_;    // on the last of the user's wrong moves in practice
    QString end_;         // how the practice ended, for the status
    QString error_;       // why Stockfish stopped, for Phase::Stopped
    int searchId_ = 0;    // of the search waited for, 0 for none
    int lastId_ = 0;
    bool hintSearch_ = false; // the search is for the hint
    int moves_ = 0;           // the user's, in practice
    int wrongMoves_ = 0;
    int hinted_ = 0;    // moves with a hint
    int hintShown_ = 0; // for the move to play: 1 the piece, 2 the move
    chess::Move hintMove_{};
    std::mt19937 random_;
};
