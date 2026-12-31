#include "coordinatestopic.h"

#include <QCheckBox>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSettings>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <random>

#include "mainwindow.h"
#include "puzzles.h"

using namespace chess;
using coordinates::Drill;

namespace {

constexpr int questionsPerTrick = 4;
constexpr Drill drills[] = {Drill::Find, Drill::Name, Drill::Colour, Drill::Move};

const QColor rightRing(21, 120, 27, 210);
const QColor wrongRing(200, 40, 40, 210);
const QColor trickRing(225, 160, 0, 150);
const QColor alsoRing(40, 110, 230, 170);

QString text(const std::string &s)
{
    return QString::fromStdString(s).toHtmlEscaped();
}

QString drillKey(Drill drill)
{
    return drill == Drill::Find     ? QStringLiteral("find")
           : drill == Drill::Name   ? QStringLiteral("name")
           : drill == Drill::Colour ? QStringLiteral("colour")
                                    : QStringLiteral("move");
}

} // namespace

CoordinatesTopic::CoordinatesTopic(BoardView *view, QObject *parent)
    : StudyTopic(parent), view_(view)
{
    // the drill: its notes, the answers for naming a square and its colour, and its buttons
    note_ = new NoteLabel;
    note_->setObjectName("drillNote");
    note_->setTextFormat(Qt::RichText);
    note_->setWordWrap(true);
    note_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    QSizePolicy policy = note_->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Ignored);
    note_->setSizePolicy(policy);
    notes_ = new QFrame;
    notes_->setObjectName("drillNotes");
    auto *notesLayout = new QVBoxLayout(notes_);
    notesLayout->setContentsMargins(8, 6, 8, 6);
    notesLayout->addWidget(note_);
    answer_ = new QLineEdit;
    answer_->setObjectName("squareAnswer");
    answer_->setPlaceholderText(tr("Type the square, e.g. e4"));
    answer_->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[a-hA-H][1-8]")), answer_));
    light_ = new QPushButton(tr("Light"));
    light_->setObjectName("lightAnswer");
    light_->setShortcut(Qt::Key_L);
    light_->setToolTip(tr("Light (L)"));
    dark_ = new QPushButton(tr("Dark"));
    dark_->setObjectName("darkAnswer");
    dark_->setShortcut(Qt::Key_D);
    dark_->setToolTip(tr("Dark (D)"));
    again_ = new QPushButton(tr("Again"));
    again_->setObjectName("drillAgain");
    again_->setToolTip(tr("Start the trick or the round again"));
    nextTrick_ = new QPushButton(tr("Next trick"));
    nextTrick_->setObjectName("nextTrick");
    nextTrick_->setProperty("accent", true);
    box_ = new QGroupBox(tr("Drill"));
    box_->setObjectName("drillBox");
    auto *boxLayout = new QVBoxLayout(box_);
    boxLayout->addWidget(notes_);
    boxLayout->addWidget(answer_);
    auto *colours = new QHBoxLayout;
    colours->addWidget(light_);
    colours->addWidget(dark_);
    boxLayout->addLayout(colours);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(again_);
    buttons->addWidget(nextTrick_);
    boxLayout->addLayout(buttons);

    // the cheat sheet: the tricks of the drill shown, under a title that shows or hides them
    sheetToggle_ = new QToolButton;
    sheetToggle_->setObjectName("cheatSheet");
    sheetToggle_->setText(tr("Cheat sheet"));
    sheetToggle_->setToolTip(tr("Show or hide the tricks of the drill"));
    sheetToggle_->setAutoRaise(true);
    sheetShown_ = QSettings().value("coordinates/sheet", false).toBool();
    sheetToggle_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    sheetText_ = new QTextBrowser;
    sheetText_->setObjectName("cheatSheetText");
    sheetText_->setMinimumHeight(3 * sheetText_->fontMetrics().lineSpacing() + 2 * sheetText_->frameWidth());
    sheet_ = new QWidget;
    auto *sheetLayout = new QVBoxLayout(sheet_);
    sheetLayout->setContentsMargins(0, 0, 0, 0);
    sheetLayout->addWidget(sheetToggle_, 0, Qt::AlignLeft);
    sheetLayout->addWidget(sheetText_, 1);

    // the drills with their states, the side, and the ways to play one
    drills_ = new QTreeWidget;
    drills_->setObjectName("drills");
    drills_->setColumnCount(2);
    drills_->setHeaderHidden(true);
    drills_->setRootIsDecorated(false);
    drills_->setUniformRowHeights(true);
    drills_->header()->setStretchLastSection(false);
    drills_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    drills_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    drills_->setToolTip(tr("Double-click a drill to learn it"));
    drills_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    for (Drill drill : drills)
        drills_->addTopLevelItem(new QTreeWidgetItem({drillName(drill), QString()}));
    drills_->setCurrentItem(drills_->topLevelItem(std::clamp(QSettings().value("coordinates/drill").toInt(), 0, int(std::size(drills)) - 1)));
    black_ = new QCheckBox(tr("From Black's side"));
    black_->setObjectName("blackSide");
    black_->setToolTip(tr("The board turned around, with best scores of its own"));
    black_->setChecked(QSettings().value("coordinates/black").toBool());
    learn_ = new QPushButton(tr("Learn"));
    learn_->setObjectName("learnDrill");
    learn_->setToolTip(tr("The tricks for the drill, one at a time, each with a few questions"));
    practise_ = new QPushButton(tr("Practise"));
    practise_->setObjectName("practiseDrill");
    practise_->setToolTip(tr("As many right answers as you can give in 30 seconds"));
    chooser_ = new QWidget;
    auto *chooserLayout = new QVBoxLayout(chooser_);
    chooserLayout->setContentsMargins(0, 0, 0, 0);
    chooserLayout->addWidget(drills_);
    chooserLayout->addWidget(black_);
    auto *studyButtons = new QHBoxLayout;
    studyButtons->addWidget(learn_);
    studyButtons->addWidget(practise_);
    chooserLayout->addLayout(studyButtons);

    clock_ = new QTimer(this);
    clock_->setInterval(100);
    feedback_ = new QTimer(this);
    feedback_->setSingleShot(true);
    feedback_->setInterval(700);
    moveTimer_ = new QTimer(this);
    moveTimer_->setSingleShot(true);
    moveTimer_->setInterval(600);

    connect(clock_, &QTimer::timeout, this, &CoordinatesTopic::tick);
    connect(moveTimer_, &QTimer::timeout, this, [this] {
        ask();
        emit changed();
    });
    connect(feedback_, &QTimer::timeout, this, [this] {
        rings_.clear();
        showBoard();
    });
    connect(answer_, &QLineEdit::textEdited, this, &CoordinatesTopic::nameTyped);
    connect(light_, &QPushButton::clicked, this, [this] { answerColour(true); });
    connect(dark_, &QPushButton::clicked, this, [this] { answerColour(false); });
    connect(sheetToggle_, &QToolButton::clicked, this, [this] {
        sheetShown_ = !sheetShown_;
        QSettings().setValue("coordinates/sheet", sheetShown_);
        showSheet();
    });
    connect(again_, &QPushButton::clicked, this, &CoordinatesTopic::again);
    connect(nextTrick_, &QPushButton::clicked, this, &CoordinatesTopic::nextTrick);
    connect(learn_, &QPushButton::clicked, this, &CoordinatesTopic::learn);
    connect(practise_, &QPushButton::clicked, this, &CoordinatesTopic::practise);
    connect(drills_, &QTreeWidget::itemDoubleClicked, this, &CoordinatesTopic::learn);
    connect(drills_, &QTreeWidget::currentItemChanged, this, [this] {
        QSettings().setValue("coordinates/drill", int(chosen()));
        if (phase_ == Phase::Idle)
            showWidgets();
        emit changed();
    });
    // a round ends without a score, as its best is the other side's
    connect(black_, &QCheckBox::toggled, this, [this](bool black) {
        QSettings().setValue("coordinates/black", black);
        refreshList();
        if (!started_)
            return;
        view_->setFlipped(black);
        if (phase_ == Phase::Running || phase_ == Phase::Over) {
            clock_->stop();
            phase_ = Phase::Idle;
            asked_ = -1;
            rings_.clear();
            showWidgets();
            showBoard();
            emit changed();
        }
    });
    refreshList();
    showWidgets();
}

QString CoordinatesTopic::name() const
{
    return tr("Coordinates");
}

QString CoordinatesTopic::chooseTitle() const
{
    return tr("Choose a drill");
}

QString CoordinatesTopic::drillName(Drill drill) const
{
    return drill == Drill::Find     ? tr("Find the square")
           : drill == Drill::Name   ? tr("Name the square")
           : drill == Drill::Colour ? tr("Light or dark")
                                    : tr("Play the move");
}

Drill CoordinatesTopic::chosen() const
{
    return drills[std::max(0, drills_->indexOfTopLevelItem(drills_->currentItem()))];
}

// the drill learned or practised, else the one chosen
Drill CoordinatesTopic::shownDrill() const
{
    return phase_ == Phase::Idle ? chosen() : drill_;
}

QString CoordinatesTopic::trickText(const coordinates::Trick &trick)
{
    const std::string note = trick.ringNote.empty() ? trick.text : trick.text + ' ' + trick.ringNote;
    return QStringLiteral("<b>%1</b><br>%2").arg(text(trick.name), text(note));
}

QString CoordinatesTopic::bestKey(Drill drill) const
{
    return QStringLiteral("coordinates/best/%1/%2").arg(drillKey(drill), black_->isChecked() ? QStringLiteral("black") : QStringLiteral("white"));
}

void CoordinatesTopic::start()
{
    started_ = true;
    wasFlipped_ = view_->flipped();
    rings_.clear();
    // the round left before goes on
    if (phase_ == Phase::Running) {
        roundClock_.start();
        clock_->start();
    }
    moveBoard_ = false;
    view_->setEditing(true);
    view_->setMovable({});
    view_->setCoordinatesShown(false);
    view_->setFlipped(black_->isChecked());
    connect(view_, &BoardView::squareClicked, this, &CoordinatesTopic::squareClicked);
    connect(view_, &BoardView::moveChosen, this, &CoordinatesTopic::moveChosen);
    refreshList();
    showWidgets();
    showBoard();
}

void CoordinatesTopic::stop()
{
    if (!started_)
        return;
    started_ = false;
    if (phase_ == Phase::Running)
        pausedMs_ = roundElapsed();
    clock_->stop();
    feedback_->stop();
    rings_.clear();
    // the next question of the move drill, for when the topic comes back
    if (moveTimer_->isActive()) {
        moveTimer_->stop();
        ask();
    }
    disconnect(view_, &BoardView::squareClicked, this, &CoordinatesTopic::squareClicked);
    disconnect(view_, &BoardView::moveChosen, this, &CoordinatesTopic::moveChosen);
    view_->setMovable({});
    view_->setEditing(false);
    view_->setCoordinatesShown(true);
    view_->setBlank(false);
    view_->setPrompt(QString());
    view_->setHint(-1, -1);
    view_->setNoteArrows({});
    view_->setFlipped(wasFlipped_);
}

StatusText CoordinatesTopic::status() const
{
    const Color side = black_->isChecked() ? Black : White;
    const std::vector<coordinates::Trick> &tricks = coordinates::tricks(drill_);
    switch (phase_) {
    case Phase::Idle:
        return {tr("Choose a drill"), {tr("Learn the tricks, or practise against the clock.")}, StatusTone::Neutral, QStringLiteral("i")};
    case Phase::Learning:
        return {drill_ == Drill::Move && !move_.isNull() ? tr("Play %1").arg(QString::fromStdString(Board(board_).san(move_))) : drillName(drill_),
                {tr("Trick %1 of %2: %3. Found %4 of %5.")
                     .arg(trick_ + 1)
                     .arg(tricks.size())
                     .arg(QString::fromStdString(tricks[trick_].name))
                     .arg(found_)
                     .arg(questionsPerTrick)},
                StatusTone::Good,
                {},
                side};
    case Phase::TrickDone:
        return {tr("Trick learned"), {tr("Next trick: %1.").arg(QString::fromStdString(tricks[trick_ + 1].name))}, StatusTone::Good, QStringLiteral("\u2713")};
    case Phase::Learned:
        return {tr("Drill learned"), {tr("Next: practise against the clock.")}, StatusTone::Good, QStringLiteral("\u2713")};
    case Phase::Running: {
        const int left = int((roundMs_ - roundElapsed() + 999) / 1000);
        const QString title = drill_ == Drill::Move && !move_.isNull() ? tr("Play %1").arg(QString::fromStdString(Board(board_).san(move_))) : drillName(drill_);
        return {title, {tr("Score %1 · %2 s left").arg(score_).arg(std::max(left, 0))}, StatusTone::Good, {}, side};
    }
    case Phase::Over:
        if (!hadBest_ ? score_ > 0 : score_ > best_)
            return {tr("Time's up"), {tr("Score %1. A new best!").arg(score_)}, StatusTone::Good, QStringLiteral("\u2713")};
        return {tr("Time's up"),
                {hadBest_ ? tr("Score %1. Best: %2.").arg(score_).arg(best_) : tr("Score %1.").arg(score_)},
                StatusTone::Draw,
                QStringLiteral("\u2713")};
    }
    return {};
}

// the tricks from the first, each with its questions
void CoordinatesTopic::learn()
{
    drill_ = chosen();
    trick_ = 0;
    beginTrick();
}

void CoordinatesTopic::beginTrick()
{
    clock_->stop();
    moveTimer_->stop();
    phase_ = Phase::Learning;
    found_ = 0;
    wrongShown_ = false;
    rings_.clear();
    asked_ = -1;
    showNote(trickText(coordinates::tricks(drill_)[trick_]));
    ask();
    emit changed();
}

void CoordinatesTopic::nextTrick()
{
    if (phase_ != Phase::TrickDone)
        return;
    ++trick_;
    beginTrick();
}

// a round of the chosen drill, from the whole board
void CoordinatesTopic::practise()
{
    drill_ = chosen();
    moveTimer_->stop();
    phase_ = Phase::Running;
    score_ = 0;
    hadBest_ = QSettings().contains(bestKey(drill_));
    best_ = QSettings().value(bestKey(drill_)).toInt();
    missed_.clear();
    rings_.clear();
    asked_ = -1;
    showNote(QString());
    pausedMs_ = 0;
    roundClock_.start();
    clock_->start();
    ask();
    emit changed();
}

// the same drill again, also where another is chosen since
void CoordinatesTopic::again()
{
    drills_->setCurrentItem(drills_->topLevelItem(int(drill_)));
    if (phase_ == Phase::Running || phase_ == Phase::Over)
        practise();
    else if (phase_ == Phase::Learned)
        learn();
    else if (phase_ != Phase::Idle)
        beginTrick();
}

void CoordinatesTopic::squareClicked(int square, bool right)
{
    if (!right && drill_ == Drill::Find)
        answer(square);
}

void CoordinatesTopic::nameTyped(const QString &typed)
{
    if (typed.size() < 2)
        return;
    answer_->clear();
    if (drill_ == Drill::Name)
        answer(makeSquare(typed[0].toLower().unicode() - 'a', typed[1].unicode() - '1'));
}

// Right: the square ringed in green. Wrong: the answer ringed in red, practising also the right square in green.
void CoordinatesTopic::answer(int square)
{
    if (!answering())
        return;
    const bool right = square == asked_;
    if (right)
        judge(true, {{asked_, asked_, rightRing}}, QString());
    else if (phase_ == Phase::Running)
        judge(false, {{asked_, asked_, rightRing}, {square, square, wrongRing}}, text(coordinates::squareNote(asked_, square)));
    else
        judge(false, {{square, square, wrongRing}}, text(coordinates::squareNote(asked_, square)));
}

// the square ringed in green or red where it is; wrong, its colour counted out
void CoordinatesTopic::answerColour(bool light)
{
    if (!answering() || drill_ != Drill::Colour)
        return;
    const bool right = coordinates::isLight(asked_) == light;
    judge(right, {{asked_, asked_, right ? rightRing : wrongRing}}, right ? QString() : text(coordinates::colourNote(asked_)));
}

// The move drill's answer. Right: the move made on the board, its square ringed in green. Wrong: its square ringed in
// red with the note on the asked move's name, practising also the asked move as a green arrow.
void CoordinatesTopic::moveChosen(int from, int to)
{
    if (!answering() || drill_ != Drill::Move || moveShown_ || moveTimer_->isActive())
        return;
    Move played{};
    for (Move m : board_.legalMoves())
        if (m.from == from && m.to == to && (played.isNull() || m == move_))
            played = m;
    if (played.isNull())
        return;
    if (played.from == move_.from && played.to == move_.to) {
        moveShown_ = true;
        judge(true, {{move_.to, move_.to, rightRing}}, QString());
        return;
    }
    std::vector<BoardView::Arrow> rings{{played.to, played.to, wrongRing}};
    if (phase_ == Phase::Running)
        rings.push_back({move_.from, move_.to, rightRing});
    judge(false, rings, text(coordinates::moveNote(board_, move_, played)));
}

// a position from a puzzle after the opponent's first move, with the board's side to move, and a move there of the
// trick's kind, or of any kind practising; the usual position if none is found
void CoordinatesTopic::askMove()
{
    static std::mt19937 random{std::random_device{}()};
    const PuzzleSet &set = MainWindow::puzzleSet();
    const Color side = black_->isChecked() ? Black : White;
    move_ = {};
    for (int tries = 0; tries < 10000 && move_.isNull() && set.size() > 0; ++tries) {
        const auto kind = phase_ == Phase::Learning ? coordinates::tricks(drill_)[trick_].moveKind
                                                    : coordinates::MoveKind(std::uniform_int_distribution<int>(1, 5)(random));
        const Puzzle &puzzle = set[std::uniform_int_distribution<size_t>(0, set.size() - 1)(random)];
        const std::vector<Move> moves = puzzleMoves(puzzle);
        if (moves.empty())
            continue;
        Board board;
        board.setFen(puzzle.fen);
        board.makeMove(moves.front());
        if (board.sideToMove() != side)
            continue;
        board_.setFen(board.fen());
        move_ = coordinates::pickMove(board_, kind);
    }
    if (move_.isNull()) {
        board_ = Board();
        if (side == Black)
            board_.makeMove(board_.legalMoves().front());
        move_ = coordinates::pickMove(board_, coordinates::MoveKind::Plain);
    }
    asked_ = move_.to;
}

// the next question: in the move drill after the answer was shown for a moment
void CoordinatesTopic::next()
{
    if (drill_ != Drill::Move) {
        ask();
        return;
    }
    moveTimer_->start();
    showBoard();
}

// The answer's rings for a moment, a wrong one's note. Practising, the score and the next square; learning, the same
// square again after a wrong answer, after a right one the next until the trick has its right answers.
void CoordinatesTopic::judge(bool right, const std::vector<BoardView::Arrow> &rings, const QString &note)
{
    rings_ = rings;
    feedback_->start();
    if (!right)
        showNote(note);
    if (phase_ == Phase::Running) {
        if (right)
            ++score_;
        else
            missed_.push_back(QString::fromStdString(drill_ == Drill::Move ? Board(board_).san(move_) : squareName(asked_)));
        next();
    } else if (!right) {
        wrongShown_ = true;
        showBoard();
    } else {
        if (wrongShown_)
            showNote(trickText(coordinates::tricks(drill_)[trick_]));
        wrongShown_ = false;
        if (++found_ < questionsPerTrick) {
            next();
        } else {
            const bool last = trick_ + 1 == coordinates::tricks(drill_).size();
            phase_ = last ? Phase::Learned : Phase::TrickDone;
            if (last) {
                QSettings().setValue("coordinates/learned/" + drillKey(drill_), true);
                refreshList();
            }
            asked_ = -1;
            showBoard();
            showWidgets();
        }
    }
    emit changed();
}

// the next square: of the trick learned, or of the whole board; in the move drill the next position and move
void CoordinatesTopic::ask()
{
    if (!answering())
        return;
    moveShown_ = false;
    if (drill_ == Drill::Move)
        askMove();
    else
        asked_ = coordinates::pick(phase_ == Phase::Learning ? coordinates::tricks(drill_)[trick_].asks : std::vector<int>{}, asked_);
    showBoard();
    showWidgets();
}

// the time left; at the end the score, the best kept, the squares missed
void CoordinatesTopic::tick()
{
    if (phase_ != Phase::Running)
        return;
    if (roundElapsed() < roundMs_) {
        emit changed();
        return;
    }
    clock_->stop();
    moveTimer_->stop();
    phase_ = Phase::Over;
    asked_ = -1;
    emit sound(Sound::Notify);
    if (!hadBest_ || score_ > best_)
        QSettings().setValue(bestKey(drill_), std::max(score_, best_));
    refreshList();
    QStringList missed;
    for (const QString &square : missed_)
        if (!missed.contains(square))
            missed << square;
    if (drill_ == Drill::Move)
        showNote(missed.isEmpty() ? tr("No move missed.") : tr("<b>Moves missed:</b> %1.").arg(missed.join(QStringLiteral(", ")).toHtmlEscaped()));
    else
        showNote(missed.isEmpty() ? tr("No square missed.") : tr("<b>Squares missed:</b> %1.").arg(missed.join(QStringLiteral(", "))));
    showBoard();
    showWidgets();
    emit changed();
}

// the asked square's name over the board, or the square ringed to name it; the trick's squares, the last answer's
// rings; the trick's pieces; the squares without colour for the colours
void CoordinatesTopic::showBoard()
{
    if (!started_)
        return;
    const Drill drill = shownDrill();
    const bool asking = answering() && asked_ >= 0;
    // the move drill's position, after the right move while it is shown, with the letters and numbers, taking moves
    // while asking; the other drills' board takes clicks on squares
    const bool moves = drill == Drill::Move && phase_ != Phase::Idle && !move_.isNull();
    if (moves != moveBoard_) {
        moveBoard_ = moves;
        view_->setEditing(!moves);
        view_->setCoordinatesShown(moves);
        if (!moves)
            view_->setMovable({});
    }
    if (moves) {
        Board shown = board_;
        if (moveShown_)
            shown.makeMove(move_);
        view_->setPrompt(QString());
        view_->setHint(-1, -1);
        view_->setBlank(false);
        view_->setNoteArrows(rings_);
        view_->setPosition(shown, moveShown_);
        view_->setMovable(answering() && !moveShown_ && !moveTimer_->isActive() ? board_.legalMoves() : std::vector<Move>{});
        return;
    }
    view_->setPrompt(asking && drill != Drill::Name ? QString::fromStdString(squareName(asked_)) : QString());
    if (asking && drill == Drill::Name)
        view_->setHint(asked_, asked_, true);
    else
        view_->setHint(-1, -1);
    view_->setBlank(phase_ != Phase::Idle && drill == Drill::Colour);
    std::vector<BoardView::Arrow> rings;
    const bool trickShown = phase_ == Phase::Learning || phase_ == Phase::TrickDone;
    if (trickShown) {
        const coordinates::Trick &trick = coordinates::tricks(drill_)[trick_];
        for (int s : trick.marked)
            rings.push_back({s, s, trickRing});
        for (int s : trick.alsoMarked)
            rings.push_back({s, s, alsoRing});
    }
    rings.insert(rings.end(), rings_.begin(), rings_.end());
    view_->setNoteArrows(rings);
    std::array<int, 64> pieces{};
    if (trickShown && coordinates::tricks(drill_)[trick_].pieces) {
        const Board start;
        for (int s = 0; s < 64; ++s)
            pieces[size_t(s)] = start.at(s);
    }
    view_->setPieces(pieces);
}

void CoordinatesTopic::showNote(const QString &html)
{
    note_->setText(html);
}

// The answers of the drill shown, usable while answering, and its notes while nothing runs; the buttons
void CoordinatesTopic::showWidgets()
{
    const Drill drill = shownDrill();
    if (phase_ == Phase::Idle) {
        static const char *descriptions[] = {
            QT_TR_NOOP("A square's name is shown on the board: click that square."),
            QT_TR_NOOP("A square is ringed on the board: type its name, such as e4."),
            QT_TR_NOOP("A square's name is shown over a board without colours: answer Light or Dark, or press L or D."),
            QT_TR_NOOP("A position is shown and the status names a move, such as Nf3: play it on the board."),
        };
        showNote(tr(descriptions[int(drill)]) + QStringLiteral("<br><br>") +
                 tr("<b>Learn:</b> the tricks, one at a time.<br><b>Practise:</b> as many right answers as you can give in 30 seconds."));
    }
    // hidden before shown, as each show lays out the window at once
    const bool naming = drill == Drill::Name, colours = drill == Drill::Colour;
    if (!naming)
        answer_->hide();
    if (!colours) {
        light_->hide();
        dark_->hide();
    }
    answer_->setVisible(naming);
    light_->setVisible(colours);
    dark_->setVisible(colours);
    for (QWidget *widget : std::initializer_list<QWidget *>{answer_, light_, dark_})
        widget->setEnabled(answering());
    if (drill == Drill::Name && answering() && started_)
        answer_->setFocus();
    again_->setEnabled(phase_ != Phase::Idle);
    nextTrick_->setEnabled(phase_ == Phase::TrickDone);
    showSheet();
}

// the tricks, or only the title, which then leaves the room over the boxes empty
void CoordinatesTopic::showSheet()
{
    sheetToggle_->setArrowType(sheetShown_ ? Qt::DownArrow : Qt::RightArrow);
    sheet_->setSizePolicy(QSizePolicy::Preferred, sheetShown_ ? QSizePolicy::Expanding : QSizePolicy::Fixed);
    QString html;
    for (const coordinates::Trick &trick : coordinates::tricks(shownDrill()))
        html += QStringLiteral("<p style=\"margin-top:0; margin-bottom:6px\"><b>%1</b><br>%2</p>").arg(text(trick.name), text(trick.text));
    if (html != sheetHtml_) {
        sheetHtml_ = html;
        sheetText_->setHtml(html);
    }
    sheetText_->setVisible(sheetShown_);
}

QString CoordinatesTopic::progress() const
{
    return tr("Coordinates: the best scores and the drills learned");
}

void CoordinatesTopic::forgetProgress()
{
    QSettings settings;
    settings.remove("coordinates/best");
    settings.remove("coordinates/learned");
    best_ = 0;
    hadBest_ = false;
    refreshList();
}

// each drill's state for the side: its best score, else learned or new
void CoordinatesTopic::refreshList()
{
    QSettings settings;
    for (int i = 0; i < int(std::size(drills)); ++i) {
        const Drill drill = drills[i];
        const QString state = settings.contains(bestKey(drill))                              ? tr("Best %1").arg(settings.value(bestKey(drill)).toInt())
                              : settings.value("coordinates/learned/" + drillKey(drill)).toBool() ? tr("Learned")
                                                                                              : tr("New");
        drills_->topLevelItem(i)->setText(1, state);
    }
}
