#include "tacticstopic.h"

#include <QComboBox>
#include <QFile>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "mainwindow.h"
#include "movetext.h"
#include "puzzles.h"
#include "stockfish.h"

using namespace chess;

namespace {

constexpr int replyDelayMs = 500;
constexpr int wrongDelayMs = 500;

// the notes' arrows as the openings show them
QColor arrowColor(char color)
{
    return color == 'G' ? QColor(21, 120, 27, 75) : color == 'R' ? QColor(200, 40, 40, 75) : color == 'Y' ? QColor(225, 160, 0, 90) : QColor(40, 110, 200, 75);
}

// the arrows of why a move is right or wrong as the review shows them, and the wrong move in grey
QColor reasonColor(ReasonArrow::Kind kind)
{
    return kind == ReasonArrow::Kind::Threat ? QColor(200, 40, 40, 120) : kind == ReasonArrow::Kind::Defence ? QColor(21, 120, 27, 120) : QColor(225, 160, 0, 140);
}
const QColor triedColor(110, 110, 110, 150);

QString text(const std::string &s)
{
    return QString::fromStdString(s);
}

std::vector<Course> readLessons()
{
    std::vector<Course> lessons;
    QFile file(QStringLiteral(":/courses/tactics.txt"));
    if (file.open(QIODevice::ReadOnly) && !readCourses(file.readAll().toStdString(), lessons).empty())
        lessons.clear();
    return lessons;
}

} // namespace

TacticsTopic::TacticsTopic(BoardView *view, QObject *parent)
    : StudyTopic(parent), view_(view), lessons_(readLessons()), explainer_(new MoveExplainer(this)), random_(std::random_device{}())
{
    // the exercise: its notes and buttons
    note_ = new NoteLabel;
    note_->setObjectName("tacticsNote");
    note_->setTextFormat(Qt::RichText);
    note_->setWordWrap(true);
    note_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    QSizePolicy policy = note_->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Ignored);
    note_->setSizePolicy(policy);
    notes_ = new QFrame;
    notes_->setObjectName("tacticsNotes");
    auto *notesLayout = new QVBoxLayout(notes_);
    notesLayout->setContentsMargins(8, 6, 8, 6);
    notesLayout->addWidget(note_);
    hint_ = new QPushButton(tr("Hint"));
    hint_->setObjectName("tacticsHint");
    hint_->setToolTip(tr("The piece to move; pressed again, the move. The puzzle counts as not solved without help."));
    again_ = new QPushButton(tr("Again"));
    again_->setObjectName("tacticsAgain");
    again_->setToolTip(tr("The same example or puzzle again, from its start"));
    next_ = new QPushButton(tr("Next example"));
    next_->setObjectName("tacticsNext");
    next_->setProperty("accent", true);
    box_ = new QGroupBox(tr("Exercise"));
    box_->setObjectName("tacticsBox");
    auto *boxLayout = new QVBoxLayout(box_);
    boxLayout->addWidget(notes_);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(hint_);
    buttons->addWidget(again_);
    buttons->addWidget(next_);
    boxLayout->addLayout(buttons);

    // the lesson, its examples and puzzles with their states, and the ways to play them
    auto *lessonLabel = new QLabel(tr("Lesson:"));
    lessonLabel->setProperty("rowLabel", true);
    lessonChoice_ = new CountChoice;
    lessonChoice_->setObjectName("tacticsLesson");
    for (const Course &lesson : lessons_)
        lessonChoice_->addItem(text(lesson.name));
    lessonChoice_->setCurrentIndex(std::clamp(QSettings().value("tactics/lesson").toInt(), 0, std::max(0, int(lessons_.size()) - 1)));
    rows_ = new QTreeWidget;
    rows_->setObjectName("tacticsRows");
    rows_->setColumnCount(2);
    rows_->setHeaderHidden(true);
    rows_->setRootIsDecorated(false);
    rows_->setUniformRowHeights(true);
    rows_->header()->setStretchLastSection(false);
    rows_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    rows_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    rows_->setToolTip(tr("Double-click an example to learn it, or the puzzles to practise"));
    rows_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    learnButton_ = new QPushButton(tr("Learn"));
    learnButton_->setObjectName("learnTactic");
    learnButton_->setToolTip(tr("The example played move by move, with notes and the move to play marked"));
    practiseButton_ = new QPushButton(tr("Practise"));
    practiseButton_->setObjectName("practiseTactic");
    practiseButton_->setToolTip(tr("Five puzzles with this motif, from easier to harder"));
    chooser_ = new QWidget;
    auto *chooserLayout = new QVBoxLayout(chooser_);
    chooserLayout->setContentsMargins(0, 0, 0, 0);
    auto *lessonRow = new QHBoxLayout;
    lessonRow->addWidget(lessonLabel);
    lessonRow->addWidget(lessonChoice_, 1);
    chooserLayout->addLayout(lessonRow);
    chooserLayout->addWidget(rows_);
    auto *studyButtons = new QHBoxLayout;
    studyButtons->addWidget(learnButton_);
    studyButtons->addWidget(practiseButton_);
    chooserLayout->addLayout(studyButtons);

    replyTimer_ = new QTimer(this);
    replyTimer_->setSingleShot(true);
    replyTimer_->setInterval(replyDelayMs);
    wrongTimer_ = new QTimer(this);
    wrongTimer_->setSingleShot(true);
    wrongTimer_->setInterval(wrongDelayMs);

    connect(replyTimer_, &QTimer::timeout, this, &TacticsTopic::reply);
    connect(wrongTimer_, &QTimer::timeout, this, [this] {
        wrongMove_ = {};
        showBoard(false);
        emit changed();
    });
    connect(explainer_, &MoveExplainer::explained, this, [this](int id, const MoveExplainer::Explanation &explanation) {
        if (!try_ || id != tries_)
            return;
        try_->explanation = explanation;
        showBoard(false);
        emit changed();
    });
    connect(lessonChoice_, &QComboBox::currentIndexChanged, this, [this](int index) {
        QSettings().setValue("tactics/lesson", index);
        showRows();
    });
    connect(rows_, &QTreeWidget::currentItemChanged, this, [this] {
        QSettings().setValue("tactics/row", chosenRow());
        showWidgets();
        showChosen();
    });
    connect(rows_, &QTreeWidget::itemDoubleClicked, this, [this] {
        if (chosenRow() < exampleCount(chosenLesson()))
            learn(chosenLesson(), chosenRow());
        else
            practise(chosenLesson());
    });
    connect(learnButton_, &QPushButton::clicked, this, [this] { learn(chosenLesson(), chosenRow()); });
    connect(practiseButton_, &QPushButton::clicked, this, [this] { practise(chosenLesson()); });
    connect(hint_, &QPushButton::clicked, this, &TacticsTopic::hint);
    connect(again_, &QPushButton::clicked, this, &TacticsTopic::again);
    connect(next_, &QPushButton::clicked, this, &TacticsTopic::next);
    const int savedRow = QSettings().value("tactics/row").toInt();
    showRows();
    if (QTreeWidgetItem *item = rows_->topLevelItem(savedRow))
        rows_->setCurrentItem(item);
    showWidgets();
}

QString TacticsTopic::name() const
{
    return tr("Tactics");
}

QString TacticsTopic::chooseTitle() const
{
    return tr("Choose a lesson");
}

int TacticsTopic::roundRating(double rating, int index)
{
    return int(std::lround(rating)) - 600 + 150 * index;
}

int TacticsTopic::chosenLesson() const
{
    return std::max(0, lessonChoice_->currentIndex());
}

int TacticsTopic::chosenRow() const
{
    return std::max(0, rows_->indexOfTopLevelItem(rows_->currentItem()));
}

QString TacticsTopic::lessonKey(int lesson) const
{
    return QStringLiteral("tactics/") + text(this->lesson(lesson).name);
}

bool TacticsTopic::learned(int lesson, int index) const
{
    return QSettings().value(lessonKey(lesson) + '/' + text(example(lesson, index).name) + QStringLiteral("/learned")).toBool();
}

int TacticsTopic::done(int lesson) const
{
    return QSettings().value(lessonKey(lesson) + QStringLiteral("/done")).toInt();
}

QString TacticsTopic::progress() const
{
    return tr("Tactics: the examples learned and the rounds done");
}

// each lesson's settings, the lesson and row chosen kept
void TacticsTopic::forgetProgress()
{
    QSettings settings;
    settings.beginGroup("tactics");
    for (const QString &lesson : settings.childGroups())
        settings.remove(lesson);
    refreshList();
}

// the lessons with how many of their examples are learned and whether a round is done, and the chosen lesson's rows
// with their states
void TacticsTopic::refreshList()
{
    for (int l = 0; l < int(lessons_.size()); ++l) {
        int count = done(l) > 0;
        for (int e = 0; e < exampleCount(l); ++e)
            count += learned(l, e);
        lessonChoice_->setItemText(l, tr("%1 (%2 of %3)").arg(text(lesson(l).name)).arg(count).arg(exampleCount(l) + 1));
    }
    const int l = chosenLesson();
    for (int r = 0; r < rows_->topLevelItemCount(); ++r) {
        const int times = r < exampleCount(l) ? 0 : done(l);
        const QString state = r < exampleCount(l) ? (learned(l, r) ? tr("Learned") : tr("New"))
                              : times > 1         ? tr("Done %1×").arg(times)
                              : times == 1        ? tr("Done")
                                                  : tr("New");
        rows_->topLevelItem(r)->setText(1, state);
    }
}

// the chosen lesson's examples and its puzzles, the first example not learned chosen
void TacticsTopic::showRows()
{
    if (lessons_.empty())
        return;
    const QSignalBlocker blocker(rows_);
    rows_->clear();
    const int l = chosenLesson();
    int first = -1;
    for (int e = 0; e < exampleCount(l); ++e) {
        rows_->addTopLevelItem(new QTreeWidgetItem({text(example(l, e).name), QString()}));
        if (first < 0 && !learned(l, e))
            first = e;
    }
    rows_->addTopLevelItem(new QTreeWidgetItem({tr("Puzzles"), QString()}));
    rows_->setCurrentItem(rows_->topLevelItem(first < 0 ? exampleCount(l) : first));
    QSettings().setValue("tactics/row", chosenRow());
    refreshList();
    showWidgets();
    showChosen();
}

// the chosen row's start, unless an exercise is under way
void TacticsTopic::showChosen()
{
    if (!started_ || running())
        return;
    phase_ = Phase::Idle;
    try_.reset();
    showWidgets();
    showBoard(false);
    emit changed();
}

void TacticsTopic::start()
{
    started_ = true;
    wasFlipped_ = view_->flipped();
    view_->setEditing(false);
    connect(view_, &BoardView::moveChosen, this, &TacticsTopic::moveChosen);
    refreshList();
    showWidgets();
    // the exercise left before goes on, the opponent's move to come after a moment, and why the last try was right or
    // wrong if Stockfish had not said yet
    if (running() && board_.sideToMove() != userSide() && board_.plies() < int(line_.size()))
        replyTimer_->start();
    if (try_ && !try_->explanation && !Stockfish::program().isEmpty())
        explainer_->explain(++tries_, try_->before, try_->move, !try_->solution);
    showBoard(false);
}

void TacticsTopic::stop()
{
    if (!started_)
        return;
    started_ = false;
    replyTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    explainer_->clear();
    disconnect(view_, &BoardView::moveChosen, this, &TacticsTopic::moveChosen);
    view_->setMovable({});
    view_->setHint(-1, -1);
    view_->setNoteArrows({});
    view_->setBadge(-1);
    view_->setFlipped(wasFlipped_);
}

void TacticsTopic::learn(int lesson, int index)
{
    if (lessons_.empty() || index >= exampleCount(lesson))
        return;
    replyTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    explainer_->clear();
    try_.reset();
    lesson_ = lesson;
    example_ = index;
    if (chosenLesson() != lesson)
        lessonChoice_->setCurrentIndex(lesson);
    if (chosenRow() != index)
        rows_->setCurrentItem(rows_->topLevelItem(index));
    start_.setFen(example(lesson, index).fen);
    board_ = start_;
    line_ = example(lesson, index).moves;
    phase_ = Phase::Learning;
    showWidgets();
    showBoard(false);
    emit changed();
}

// A new round: a puzzle with the lesson's themes for each rating aimed at, none played before in this run.
void TacticsTopic::practise(int lesson)
{
    if (lessons_.empty())
        return;
    lesson_ = lesson;
    if (chosenLesson() != lesson)
        lessonChoice_->setCurrentIndex(lesson);
    if (chosenRow() != exampleCount(lesson))
        rows_->setCurrentItem(rows_->topLevelItem(exampleCount(lesson)));
    const PuzzleSet &set = MainWindow::puzzleSet();
    PuzzleFilter filter;
    for (const std::string &theme : this->lesson(lesson).themes)
        if (const auto at = std::find(set.themes().begin(), set.themes().end(), theme); at != set.themes().end())
            filter.themes.push_back(int(at - set.themes().begin()));
    const double rating = QSettings().value("puzzleRating", Rating{}.value).toDouble();
    round_.clear();
    for (int i = 0; i < roundSize; ++i) {
        const int aim = roundRating(rating, i);
        const int index = set.pickBetween(aim - 75, aim + 75, filter, played_, random_());
        if (index < 0)
            break;
        played_.insert(set[size_t(index)].id);
        round_.push_back(index);
    }
    solved_ = 0;
    if (round_.empty()) {
        phase_ = Phase::Idle;
        showWidgets();
        emit changed();
        return;
    }
    startPuzzle(0);
}

// The round's puzzle `index` from its start, the opponent's first move after a moment; Stockfish searches the
// positions to come for the notes.
void TacticsTopic::startPuzzle(int index)
{
    replyTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    explainer_->clear();
    try_.reset();
    puzzle_ = index;
    const Puzzle &puzzle = MainWindow::puzzleSet()[size_t(round_[size_t(index)])];
    start_.setFen(puzzle.fen);
    board_ = start_;
    line_ = puzzleMoves(puzzle);
    failed_ = hinted_ = false;
    hintShown_ = 0;
    phase_ = Phase::Solving;
    if (!Stockfish::program().isEmpty()) {
        Board board = start_;
        for (Move m : line_) {
            explainer_->prepare(board);
            board.makeMove(m);
        }
        explainer_->prepare(board);
    }
    replyTimer_->start();
    showWidgets();
    showBoard(false);
    emit changed();
}

// the same example or puzzle from its start; a puzzle played again keeps how it went the first time
void TacticsTopic::again()
{
    if (phase_ == Phase::Idle)
        return;
    if (phase_ == Phase::Learning || phase_ == Phase::Learned) {
        learn(lesson_, example_);
        return;
    }
    const bool failed = failed_, hinted = hinted_;
    const int solved = solved_;
    startPuzzle(puzzle_);
    failed_ = failed;
    hinted_ = hinted;
    solved_ = solved;
}

// the next example, or after the lesson's last its puzzles; the next puzzle, or after the round's last a new round
void TacticsTopic::next()
{
    if (phase_ == Phase::Learning || phase_ == Phase::Learned) {
        if (example_ + 1 < exampleCount(lesson_))
            learn(lesson_, example_ + 1);
        else
            practise(lesson_);
    } else if (phase_ == Phase::Solving || phase_ == Phase::Solved) {
        if (puzzle_ + 1 < int(round_.size()))
            startPuzzle(puzzle_ + 1);
        else
            practise(lesson_);
    }
}

// the piece of the solution's next move, then the move; the puzzle counts as not solved without help
void TacticsTopic::hint()
{
    if (phase_ != Phase::Solving || !userTurn() || hintShown_ >= 2)
        return;
    hinted_ = true;
    ++hintShown_;
    showBoard(false);
    showWidgets();
    emit changed();
}

Color TacticsTopic::userSide() const
{
    const Color first = start_.sideToMove();
    return phase_ == Phase::Learning || phase_ == Phase::Learned ? first : first == White ? Black : White;
}

bool TacticsTopic::userTurn() const
{
    return running() && board_.sideToMove() == userSide() && wrongMove_.isNull() && !replyTimer_->isActive() && board_.plies() < int(line_.size());
}

void TacticsTopic::moveChosen(int from, int to)
{
    if (!userTurn())
        return;
    Move move{};
    for (Move m : board_.legalMoves())
        if (m.from == from && m.to == to && (m.promotion == NoPiece || m.promotion == Queen))
            move = m;
    // the solution's promotion where it is another piece
    const Move expected = line_[size_t(board_.plies())];
    if (expected.from == from && expected.to == to)
        move = expected;
    if (move.isNull())
        return;
    if (phase_ == Phase::Learning) {
        if (move != expected) {
            showWrong(move);
            return;
        }
        play(move, true);
        if (board_.plies() >= int(line_.size()))
            finish();
        else
            replyTimer_->start();
        emit changed();
        return;
    }
    if (!solves(board_, move, expected)) {
        failed_ = true;
        explainTry(move, false);
        showWrong(move);
        return;
    }
    explainTry(move, true);
    hintShown_ = 0;
    play(move, true);
    if (board_.plies() >= int(line_.size()) || board_.result() == Result::Checkmate)
        finish();
    else
        replyTimer_->start();
    showWidgets();
    emit changed();
}

// Keeps the user's move in the puzzle and asks Stockfish why it is right or wrong.
void TacticsTopic::explainTry(Move move, bool solution)
{
    try_ = Try{move, board_, solution, std::nullopt};
    if (!Stockfish::program().isEmpty())
        explainer_->explain(++tries_, board_, move, !solution);
}

// the opponent's move: the example's or the puzzle's
void TacticsTopic::reply()
{
    if (!running() || board_.sideToMove() == userSide() || board_.plies() >= int(line_.size()))
        return;
    play(line_[size_t(board_.plies())], false);
    showWidgets();
    emit changed();
}

void TacticsTopic::play(Move move, bool byUser)
{
    board_.makeMove(move);
    for (Sound s : soundsAfterMove(board_, byUser))
        emit sound(s);
    showBoard();
}

void TacticsTopic::showWrong(Move move)
{
    wrongMove_ = move;
    Board tried = board_;
    tried.makeMove(move);
    for (Sound s : soundsAfterMove(tried, true))
        emit sound(s);
    wrongTimer_->start();
    showBoard();
    emit changed();
}

// The exercise's end: the example learned, or the puzzle solved, which counts without a wrong move or a hint; a round
// all solved so counts as done.
void TacticsTopic::finish()
{
    QSettings settings;
    if (phase_ == Phase::Learning) {
        phase_ = Phase::Learned;
        settings.setValue(lessonKey(lesson_) + '/' + text(example(lesson_, example_).name) + QStringLiteral("/learned"), true);
    } else {
        phase_ = Phase::Solved;
        solved_ += !failed_ && !hinted_;
        if (puzzle_ + 1 == int(round_.size()) && solved_ == int(round_.size()))
            settings.setValue(lessonKey(lesson_) + QStringLiteral("/done"), done(lesson_) + 1);
        if (puzzle_ + 1 == int(round_.size()) && board_.result() == Result::Ongoing)
            emit sound(Sound::Notify);
    }
    refreshList();
    showWidgets();
}

void TacticsTopic::showWidgets()
{
    const bool learning = phase_ == Phase::Learning || phase_ == Phase::Learned || phase_ == Phase::Idle;
    hint_->setEnabled(phase_ == Phase::Solving && userTurn() && hintShown_ < 2);
    again_->setEnabled(phase_ != Phase::Idle);
    next_->setEnabled(phase_ != Phase::Idle);
    if (learning)
        next_->setText(example_ + 1 < exampleCount(lesson_) ? tr("Next example") : tr("Practise"));
    else
        next_->setText(puzzle_ + 1 < int(round_.size()) ? tr("Next puzzle") : tr("New round"));
    next_->setToolTip(learning ? tr("Learn the lesson's next example, or practise with puzzles after the last") : tr("The round's next puzzle, or a new round"));
    learnButton_->setEnabled(!lessons_.empty() && chosenRow() < exampleCount(chosenLesson()));
    practiseButton_->setEnabled(!lessons_.empty());
}

// The position from the user's side, a wrong move crossed out; the move to play while learning and the hint while
// practising; the notes' arrows, or why the last move of the user's is right or wrong with that move in grey where it
// was wrong.
void TacticsTopic::showBoard(bool animate)
{
    if (!started_ || lessons_.empty())
        return;
    Board shown = board_;
    if (phase_ == Phase::Idle) {
        const int l = chosenLesson(), r = chosenRow() < exampleCount(l) ? chosenRow() : 0;
        shown.setFen(example(l, r).fen);
        view_->setFlipped(shown.sideToMove() == Black);
    } else {
        view_->setFlipped(userSide() == Black);
    }
    if (!wrongMove_.isNull())
        shown.makeMove(wrongMove_);
    view_->setPosition(shown, animate);
    view_->setBadge(wrongMove_.isNull() ? -1 : wrongMove_.to, Label::Miss);
    view_->setMovable(userTurn() ? board_.legalMoves() : std::vector<Move>{});
    view_->setHint(-1, -1);
    if (userTurn() && phase_ == Phase::Learning) {
        const Move next = line_[size_t(board_.plies())];
        view_->setHint(next.from, next.to, true);
    } else if (userTurn() && hintShown_ > 0) {
        const Move next = line_[size_t(board_.plies())];
        view_->setHint(next.from, hintShown_ >= 2 ? next.to : next.from, true);
    }
    std::vector<BoardView::Arrow> arrows;
    if (phase_ == Phase::Learning && wrongMove_.isNull())
        for (const NoteArrow &a : learnArrows())
            arrows.push_back({a.from, a.to, arrowColor(a.color)});
    // the reasons' arrows are for the position after the move: a wrong one taken back, or a right one before the reply
    if (try_ && try_->explanation && board_.plies() == try_->before.plies() + (try_->solution ? 1 : 0)) {
        if (!try_->solution)
            arrows.push_back({try_->move.from, try_->move.to, triedColor});
        for (const ReasonArrow &a : try_->explanation->arrows)
            arrows.push_back({a.from, a.to, reasonColor(a.kind)});
    }
    view_->setNoteArrows(arrows);
}

// the notes on the opponent's last move and on the move to play, as the openings show them
QString TacticsTopic::learnNotes() const
{
    const Course &course = lesson(lesson_);
    const int first = board_.plies() - (phase_ == Phase::Learning && board_.sideToMove() == userSide() ? 1 : 2);
    QStringList notes;
    Board board = start_;
    for (int i = 0; i <= first + 1 && i < int(line_.size()); ++i) {
        const Move m = line_[size_t(i)];
        if (i >= first)
            if (const std::string note = course.note(board, m); !note.empty())
                notes << markMove(QStringLiteral("%1%2 %3")
                                      .arg(board.fullmoveNumber())
                                      .arg(board.sideToMove() == White ? "." : "...")
                                      .arg(text(board.san(m)))) +
                             ' ' + text(note);
        board.makeMove(m);
    }
    return notes.join('\n');
}

std::vector<NoteArrow> TacticsTopic::learnArrows() const
{
    const Course &course = lesson(lesson_);
    const int first = board_.plies() - (board_.sideToMove() == userSide() ? 1 : 2);
    std::vector<NoteArrow> arrows;
    Board board = start_;
    for (int i = 0; i <= first + 1 && i < int(line_.size()); ++i) {
        if (i >= first)
            for (const NoteArrow &a : course.noteArrows(board, line_[size_t(i)]))
                arrows.push_back(a);
        board.makeMove(line_[size_t(i)]);
    }
    return arrows;
}

QString TacticsTopic::notes() const
{
    if (lessons_.empty())
        return {};
    if (phase_ == Phase::Idle) {
        const int l = chosenLesson(), r = chosenRow();
        const QString row = r < exampleCount(l) ? text(example(l, r).name) + ": " + text(example(l, r).about)
                                                : tr("Puzzles: five puzzles with this motif, from easier to harder. All five solved without a wrong move or a "
                                                     "hint count as done.");
        return text(lesson(l).about) + "\n\n" + row;
    }
    if (phase_ == Phase::Learning || phase_ == Phase::Learned) {
        const QString notes = learnNotes();
        return notes.isEmpty() ? text(example(lesson_, example_).about) : notes;
    }
    // why the user's last move is right or wrong, while Stockfish searches only that a wrong one is not the puzzle's
    if (try_) {
        const QString san = text(Board(try_->before).san(try_->move));
        if (try_->explanation) {
            if (const QString note = MoveExplainer::puzzleNote(san, try_->solution, *try_->explanation); !note.isEmpty())
                return note;
        } else if (!try_->solution && !Stockfish::program().isEmpty()) {
            return tr("%1 is not the puzzle's move. Checking why\u2026").arg(markMove(san));
        }
    }
    return text(lesson(lesson_).about);
}

StatusText TacticsTopic::status() const
{
    const QString counter = tr("Puzzle %1 of %2.").arg(puzzle_ + 1).arg(round_.size());
    switch (phase_) {
    case Phase::Idle:
        return {tr("Choose a lesson"), {tr("Learn the examples, then practise with puzzles.")}, StatusTone::Neutral, QStringLiteral("i")};
    case Phase::Learned:
        return {tr("Example learned"), {example_ + 1 < exampleCount(lesson_) ? tr("Next: the next example.") : tr("Next: practise with puzzles.")},
                StatusTone::Good, QStringLiteral("\u2713")};
    case Phase::Solved: {
        if (puzzle_ + 1 == int(round_.size())) {
            if (solved_ == int(round_.size()))
                return {tr("Round done!"), {tr("All %1 solved without help.").arg(round_.size())}, StatusTone::Good, QStringLiteral("\u2713")};
            return {tr("Round done"), {tr("%1 of %2 solved without help.").arg(solved_).arg(round_.size())}, StatusTone::Draw, QStringLiteral("\u2713")};
        }
        if (hinted_)
            return {tr("Solved with a hint"), {counter}, StatusTone::Draw, QStringLiteral("\u2713")};
        if (failed_)
            return {tr("Solved after a wrong move"), {counter}, StatusTone::Draw, QStringLiteral("\u2713")};
        return {tr("Solved!"), {counter}, StatusTone::Good, QStringLiteral("\u2713")};
    }
    case Phase::Learning:
    case Phase::Solving:
        break;
    }
    const bool learning = phase_ == Phase::Learning;
    if (!wrongMove_.isNull())
        return {tr("Wrong move"), {learning ? tr("Play the move marked with the arrow.") : tr("Try something else.")}, StatusTone::Bad, QStringLiteral("\u00d7")};
    if (learning)
        return board_.sideToMove() == userSide() ? StatusText{tr("Your move"), {tr("Play the move marked with the arrow.")}, StatusTone::Good, {}, userSide()}
                                                 : StatusText{tr("Right"), {tr("Keep going\u2026")}, StatusTone::Good, QStringLiteral("\u2713")};
    StatusText status = board_.plies() >= 2
                            ? StatusText{tr("Best move!"), {tr("Keep going\u2026")}, StatusTone::Good, QStringLiteral("\u2713")}
                            : StatusText{tr("Your move"), {counter + ' ' + tr("Find the best move for %1.").arg(userSide() == White ? tr("White") : tr("Black"))},
                                         StatusTone::Good, {}, userSide()};
    if (hintShown_ > 0)
        status.details << (hintShown_ >= 2 ? tr("Hint: the move is marked with an arrow.") : tr("Hint: the piece is circled."));
    return status;
}
