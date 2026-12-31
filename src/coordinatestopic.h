#pragma once

#include <QElapsedTimer>
#include <vector>

#include "boardview.h"
#include "coordinates.h"
#include "studytopic.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTextBrowser;
class QTimer;
class QToolButton;
class QTreeWidget;

// The coordinates trainer, a topic of the Study mode: four drills, each learned trick by trick and practised in
// rounds against the clock, from White's side or Black's. The best score of each drill and side, and the drills
// learned, are kept for the next run. The board shows no pieces, except for the tricks about them, and no letters
// and numbers along its edges; the move drill shows a position with them, to play the move named in the status. A
// cheat sheet over the boxes lists the tricks of the drill shown, if wanted.
class CoordinatesTopic : public StudyTopic {
    Q_OBJECT
public:
    explicit CoordinatesTopic(BoardView *view, QObject *parent = nullptr);
    QString name() const override;
    QString chooseTitle() const override;
    QGroupBox *exerciseBox() const override { return box_; }
    QFrame *notesSection() const override { return notes_; }
    QWidget *chooser() const override { return chooser_; }
    QWidget *sheet() const override { return sheet_; }
    void start() override;
    // Leaves the drill as it is for the next start(), the round's clock stopped.
    void stop() override;
    StatusText status() const override;
    QString progress() const override;
    void forgetProgress() override;

    // a trick as the notes show it: its name in bold over its text and the sentence about its rings
    static QString trickText(const coordinates::Trick &trick);

private:
    // Learning: the questions of a trick, a trick's done, all are. Practising: a round, its end.
    enum class Phase { Idle, Learning, TrickDone, Learned, Running, Over };
    coordinates::Drill chosen() const;
    coordinates::Drill shownDrill() const;
    QString drillName(coordinates::Drill drill) const;
    bool answering() const { return phase_ == Phase::Learning || phase_ == Phase::Running; }
    void learn();
    void practise();
    void again();
    void nextTrick();
    void beginTrick();
    void squareClicked(int square, bool right);
    void moveChosen(int from, int to);
    void askMove();
    void next();
    void nameTyped(const QString &text);
    void answer(int square);
    void answerColour(bool light);
    void judge(bool right, const std::vector<BoardView::Arrow> &rings, const QString &note);
    void ask();
    void tick();
    void showBoard();
    void showNote(const QString &html);
    void showWidgets();
    void showSheet();
    void refreshList();
    QString bestKey(coordinates::Drill drill) const;

    BoardView *view_;
    QGroupBox *box_;
    QFrame *notes_;
    QLabel *note_;
    QLineEdit *answer_;
    QPushButton *light_;
    QPushButton *dark_;
    QPushButton *again_;
    QPushButton *nextTrick_;
    QWidget *chooser_;
    QTreeWidget *drills_;
    QCheckBox *black_;
    QPushButton *learn_;
    QPushButton *practise_;
    QWidget *sheet_;
    QToolButton *sheetToggle_;
    QTextBrowser *sheetText_;
    QString sheetHtml_; // shown, kept so that the scroll position stays while the tricks do
    bool sheetShown_ = false;
    QTimer *clock_;    // shows the time left of a round
    QTimer *feedback_; // takes the rings of the last answer away
    QElapsedTimer roundClock_; // since the round began or went on after another tab
    qint64 pausedMs_ = 0;      // the round's time before it was left for another tab
    qint64 roundElapsed() const { return pausedMs_ + roundClock_.elapsed(); }
    int roundMs_ = 30000;
    bool started_ = false;
    bool wasFlipped_ = false; // the board, before start()
    Phase phase_ = Phase::Idle;
    coordinates::Drill drill_ = coordinates::Drill::Find; // learned or practised
    int asked_ = -1;
    int score_ = 0;
    int best_ = 0; // before the round
    bool hadBest_ = false;
    size_t trick_ = 0;
    int found_ = 0;
    bool wrongShown_ = false; // the note on a wrong answer in place of the trick
    std::vector<BoardView::Arrow> rings_;
    std::vector<QString> missed_; // in the round, e.g. "d5 (e5)"
    // the move drill: the position and the move asked, the right move shown made, the time it is shown for, and
    // whether the board takes moves
    chess::Board board_;
    chess::Move move_{};
    bool moveShown_ = false;
    QTimer *moveTimer_;
    bool moveBoard_ = false;
};
