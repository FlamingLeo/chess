#pragma once

#include <optional>
#include <random>
#include <unordered_set>
#include <vector>

#include "boardview.h"
#include "courses.h"
#include "explainer.h"
#include "studytopic.h"

class QComboBox;
class QLabel;
class QPushButton;
class QTimer;
class QTreeWidget;

// The tactics, a topic of the Study mode: lessons of one motif each, such as the fork, from courses/tactics.txt.
// Learn plays one of a lesson's examples move by move with its notes, the move to play shown with an arrow. Practise
// plays a round of puzzles with the lesson's themes, from easier than the puzzle rating up to it: only the solution's
// moves count, or any mate, and a wrong move is taken back. With Stockfish installed, the notes say why each of the
// user's moves is right or wrong. A round solved without a wrong move or a hint counts as done. The examples learned,
// the rounds done and the lesson chosen are kept for the next run.
class TacticsTopic : public StudyTopic {
    Q_OBJECT
public:
    explicit TacticsTopic(BoardView *view, QObject *parent = nullptr);
    QString name() const override;
    QString chooseTitle() const override;
    QGroupBox *exerciseBox() const override { return box_; }
    QFrame *notesSection() const override { return notes_; }
    QWidget *chooser() const override { return chooser_; }
    QLabel *notesLabel() const override { return note_; }
    QString notes() const override;
    void start() override;
    // Leaves the exercise as it is for the next start(), without the opponent's move to come or a wrong move shown.
    void stop() override;
    StatusText status() const override;
    QString progress() const override;
    void forgetProgress() override;

    static constexpr int roundSize = 5;
    // the puzzle rating aimed at for a round's puzzle `index` with the solver's `rating`: 600 below it for the first,
    // then 150 higher for each
    static int roundRating(double rating, int index);

private:
    enum class Phase { Idle, Learning, Learned, Solving, Solved };
    const chess::Course &lesson(int index) const { return lessons_[size_t(index)]; }
    int exampleCount(int lesson) const { return int(lessons_[size_t(lesson)].lines.size()); }
    const chess::CourseLine &example(int lesson, int index) const { return lessons_[size_t(lesson)].lines[size_t(index)]; }
    int chosenLesson() const;
    int chosenRow() const; // the examples, then the puzzles
    QString lessonKey(int lesson) const;
    bool learned(int lesson, int index) const;
    int done(int lesson) const;
    void refreshList();
    void showRows();
    void showChosen();
    void learn(int lesson, int index);
    void practise(int lesson);
    void startPuzzle(int index);
    void again();
    void next();
    void hint();
    void moveChosen(int from, int to);
    void reply();
    void play(chess::Move move, bool byUser);
    void showWrong(chess::Move move);
    void finish();
    chess::Color userSide() const;
    bool userTurn() const;
    bool running() const { return phase_ == Phase::Learning || phase_ == Phase::Solving; }
    void showBoard(bool animate = true);
    void showWidgets();
    QString learnNotes() const;
    std::vector<chess::NoteArrow> learnArrows() const;
    void explainTry(chess::Move move, bool solution);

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
    QTreeWidget *rows_;
    QPushButton *learnButton_;
    QPushButton *practiseButton_;
    QTimer *replyTimer_; // the opponent's move after a moment
    QTimer *wrongTimer_; // takes a wrong move back after a moment
    MoveExplainer *explainer_;
    bool started_ = false;
    bool wasFlipped_ = false; // the board, before start()
    Phase phase_ = Phase::Idle;
    int lesson_ = 0;
    int example_ = 0;
    chess::Board start_; // of the example or puzzle
    chess::Board board_;
    std::vector<chess::Move> line_; // the example's moves, or the puzzle's with the opponent's first
    chess::Move wrongMove_{};
    // the round: its puzzles by index in the puzzle set, the one played, and how it is going
    std::vector<int> round_;
    int puzzle_ = 0;
    int solved_ = 0;          // without a wrong move or a hint, before this puzzle
    bool failed_ = false;     // this puzzle: a wrong move was made
    bool hinted_ = false;     // this puzzle: a hint was shown
    int hintShown_ = 0;       // for the move to play: 1 the piece, 2 the move
    std::unordered_set<std::string> played_; // by id, in this run
    // the user's last move in the puzzle, the position before it, whether it was the solution's, and why once
    // Stockfish has searched it
    struct Try {
        chess::Move move;
        chess::Board before;
        bool solution = false;
        std::optional<MoveExplainer::Explanation> explanation;
    };
    std::optional<Try> try_;
    int tries_ = 0; // the explainer's id of the last try
    std::mt19937 random_;
};
