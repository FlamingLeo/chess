#pragma once

#include <QElapsedTimer>
#include <memory>
#include <optional>
#include <random>
#include <vector>

#include "boardview.h"
#include "courses.h"
#include "mates.h"
#include "studytopic.h"

class QComboBox;
class QLabel;
class QPushButton;
class QThread;
class QTimer;
class QTreeWidget;

// The basic checkmates, a topic of the Study mode: lessons of one endgame each, in stages, from courses/checkmates.txt.
// Learn plays a stage's line move by move with its notes, the move to play shown with an arrow. Practise starts from a
// new position like the stage's start, Black defending as long as possible: any move that keeps a forced mate counts,
// with a note where it lets the king out of its box or makes the mate slower, and a move that throws the win away is
// taken back. Mate has to come within a limit of moves. The box the king is kept in is tinted on the board, and for
// the bishop and knight the corners where mate is possible are ringed. The stages learned and practised, and the
// lesson and stage chosen, are kept for the next run.
class CheckmatesTopic : public StudyTopic {
    Q_OBJECT
public:
    explicit CheckmatesTopic(BoardView *view, QObject *parent = nullptr);
    ~CheckmatesTopic() override;
    QString name() const override;
    QString chooseTitle() const override;
    QGroupBox *exerciseBox() const override { return box_; }
    QFrame *notesSection() const override { return notes_; }
    QWidget *chooser() const override { return chooser_; }
    QLabel *notesLabel() const override { return note_; }
    QString notes() const override;
    void start() override;
    // Leaves the stage as it is for the next start(), without Black's reply to come or a wrong move shown.
    void stop() override;
    StatusText status() const override;
    QString progress() const override;
    void forgetProgress() override;

    // the moves allowed where the fastest mate takes `fastest`: half as many again and two more, at most 50
    static int moveLimit(int fastest);

private:
    enum class Phase { Idle, Preparing, Learning, Learned, Practising, Mated, OutOfMoves };
    const chess::Course &lesson(int index) const { return lessons_[size_t(index)]; }
    const chess::CourseLine &stage(int lesson, int index) const { return lessons_[size_t(lesson)].lines[size_t(index)]; }
    int chosenLesson() const;
    int chosenStage() const;
    chess::Board stageStart(int lesson, int index) const;
    QString stageKey(int lesson, int index) const;
    bool learned(int lesson, int index) const;
    int done(int lesson, int index) const;
    void refreshList();
    void showStages();
    void showChosen();
    void startStage(int lesson, int index, bool learn);
    void prepare(mates::Material material);
    void beginPractice(bool samePosition);
    void again();
    void next();
    void hint();
    void moveChosen(int from, int to);
    void reply();
    void play(chess::Move move, bool byUser);
    void showWrong(chess::Move move, const QString &note);
    void finish();
    bool userTurn() const;
    bool running() const { return phase_ == Phase::Learning || phase_ == Phase::Practising; }
    void showBoard(bool animate = true);
    void showWidgets();
    QString verdictNote(chess::Move move, const mates::Verdict &verdict);
    QString wrongNote(chess::Move move, QString &reason);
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
    QTimer *replyTimer_; // Black's reply after a moment
    QTimer *wrongTimer_; // takes a wrong move back after a moment
    bool started_ = false;
    bool wasFlipped_ = false; // the board, before start()
    Phase phase_ = Phase::Idle;
    int lesson_ = 0;
    int stage_ = 0;
    bool learn_ = true;
    chess::Board start_; // of the stage being played
    chess::Board board_;
    chess::Move wrongMove_{};
    QString wrongReason_; // for the status, while the wrong move is shown
    QString moveNote_;    // on the last of the user's moves in practice
    int moves_ = 0;       // the user's, in practice
    int fastest_ = 0;
    int limit_ = 0;
    int wrongMoves_ = 0;
    int hinted_ = 0;   // moves with a hint
    int hintShown_ = 0; // for the move to play: 1 the piece, 2 the move
    chess::Move hintMove_{};
    std::mt19937 random_;
    std::shared_ptr<const mates::Table> table_;   // the last one worked out
    std::shared_ptr<const mates::Table> playing_; // the practice's
    QThread *worker_ = nullptr;
    std::shared_ptr<std::atomic<bool>> stopWorker_; // set to stop the worker early, the table left unused
    mates::Material working_{};                      // the worker's table
    std::optional<mates::Material> wanted_;          // the table to have
    QElapsedTimer preparing_;                        // since the practice began to wait for its table
};
