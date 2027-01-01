#include "checkmatestopic.h"

#include <QComboBox>
#include <QFile>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <bit>

#include "movetext.h"

using namespace chess;

namespace {

constexpr int replyDelayMs = 500;
constexpr int wrongDelayMs = 500;

// the notes' arrows as the openings show them, the corners of the bishop and knight, and the box
const QColor boxTint(20, 100, 255, 75);
const QColor cornerRing(21, 120, 27, 120);

QColor arrowColor(char color)
{
    return color == 'G' ? QColor(21, 120, 27, 75) : color == 'R' ? QColor(200, 40, 40, 75) : color == 'Y' ? QColor(225, 160, 0, 90) : QColor(40, 110, 200, 75);
}

QString text(const std::string &s)
{
    return QString::fromStdString(s);
}

std::vector<Course> readLessons()
{
    std::vector<Course> lessons;
    QFile file(QStringLiteral(":/courses/checkmates.txt"));
    if (file.open(QIODevice::ReadOnly) && !readCourses(file.readAll().toStdString(), lessons).empty())
        lessons.clear();
    return lessons;
}

QString pieceName(int piece)
{
    switch (typeOf(piece)) {
    case Queen:
        return QObject::tr("queen");
    case Rook:
        return QObject::tr("rook");
    case Bishop:
        return QObject::tr("bishop");
    default:
        return QObject::tr("knight");
    }
}

} // namespace

CheckmatesTopic::CheckmatesTopic(BoardView *view, QObject *parent)
    : StudyTopic(parent), view_(view), lessons_(readLessons()), random_(std::random_device{}())
{
    // the stage: its notes and buttons
    note_ = new NoteLabel;
    note_->setObjectName("mateNote");
    note_->setTextFormat(Qt::RichText);
    note_->setWordWrap(true);
    note_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    QSizePolicy policy = note_->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Ignored);
    note_->setSizePolicy(policy);
    notes_ = new QFrame;
    notes_->setObjectName("mateNotes");
    auto *notesLayout = new QVBoxLayout(notes_);
    notesLayout->setContentsMargins(8, 6, 8, 6);
    notesLayout->addWidget(note_);
    hint_ = new QPushButton(tr("Hint"));
    hint_->setObjectName("mateHint");
    hint_->setToolTip(tr("The piece to move; pressed again, the move"));
    again_ = new QPushButton(tr("Again"));
    again_->setObjectName("mateAgain");
    again_->setToolTip(tr("Start the stage again, from the same position"));
    next_ = new QPushButton(tr("Next stage"));
    next_->setObjectName("nextStage");
    next_->setProperty("accent", true);
    box_ = new QGroupBox(tr("Stage"));
    box_->setObjectName("mateBox");
    auto *boxLayout = new QVBoxLayout(box_);
    boxLayout->addWidget(notes_);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(hint_);
    buttons->addWidget(again_);
    buttons->addWidget(next_);
    boxLayout->addLayout(buttons);

    // the lesson, its stages with their states, and the ways to play one
    auto *lessonLabel = new QLabel(tr("Lesson:"));
    lessonLabel->setProperty("rowLabel", true);
    lessonChoice_ = new CountChoice;
    lessonChoice_->setObjectName("mateLesson");
    for (const Course &lesson : lessons_)
        lessonChoice_->addItem(text(lesson.name));
    lessonChoice_->setCurrentIndex(std::clamp(QSettings().value("checkmates/lesson").toInt(), 0, std::max(0, int(lessons_.size()) - 1)));
    stages_ = new QTreeWidget;
    stages_->setObjectName("mateStages");
    stages_->setColumnCount(2);
    stages_->setHeaderHidden(true);
    stages_->setRootIsDecorated(false);
    stages_->setUniformRowHeights(true);
    stages_->header()->setStretchLastSection(false);
    stages_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    stages_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    stages_->setToolTip(tr("Double-click a stage to learn it"));
    stages_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    learnButton_ = new QPushButton(tr("Learn"));
    learnButton_->setObjectName("learnStage");
    learnButton_->setToolTip(tr("The stage played move by move, with notes and the move to play marked"));
    practiseButton_ = new QPushButton(tr("Practise"));
    practiseButton_->setObjectName("practiseStage");
    practiseButton_->setToolTip(tr("Mate from a new position like the stage's, within a limit of moves"));
    chooser_ = new QWidget;
    auto *chooserLayout = new QVBoxLayout(chooser_);
    chooserLayout->setContentsMargins(0, 0, 0, 0);
    auto *lessonRow = new QHBoxLayout;
    lessonRow->addWidget(lessonLabel);
    lessonRow->addWidget(lessonChoice_, 1);
    chooserLayout->addLayout(lessonRow);
    chooserLayout->addWidget(stages_);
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

    connect(replyTimer_, &QTimer::timeout, this, &CheckmatesTopic::reply);
    connect(wrongTimer_, &QTimer::timeout, this, [this] {
        wrongMove_ = {};
        wrongReason_.clear();
        showBoard(false);
        emit changed();
    });
    connect(lessonChoice_, &QComboBox::currentIndexChanged, this, [this](int index) {
        QSettings().setValue("checkmates/lesson", index);
        showStages();
        // the next table, unless one is needed for the stage about to start
        if (started_ && !lessons_.empty() && phase_ != Phase::Preparing)
            prepare(*mates::materialOf(stageStart(index, 0)));
    });
    connect(stages_, &QTreeWidget::currentItemChanged, this, [this] {
        QSettings().setValue("checkmates/stage", chosenStage());
        showChosen();
    });
    connect(stages_, &QTreeWidget::itemDoubleClicked, this, [this] { startStage(chosenLesson(), chosenStage(), true); });
    connect(learnButton_, &QPushButton::clicked, this, [this] { startStage(chosenLesson(), chosenStage(), true); });
    connect(practiseButton_, &QPushButton::clicked, this, [this] { startStage(chosenLesson(), chosenStage(), false); });
    connect(hint_, &QPushButton::clicked, this, &CheckmatesTopic::hint);
    connect(again_, &QPushButton::clicked, this, &CheckmatesTopic::again);
    connect(next_, &QPushButton::clicked, this, &CheckmatesTopic::next);
    const int savedStage = QSettings().value("checkmates/stage").toInt();
    showStages();
    if (QTreeWidgetItem *item = stages_->topLevelItem(savedStage))
        stages_->setCurrentItem(item);
    showWidgets();
}

CheckmatesTopic::~CheckmatesTopic()
{
    // a table still being worked out is stopped
    if (worker_) {
        *stopWorker_ = true;
        worker_->wait();
        delete worker_;
    }
}

QString CheckmatesTopic::name() const
{
    return tr("Checkmates");
}

QString CheckmatesTopic::chooseTitle() const
{
    return tr("Choose a lesson");
}

int CheckmatesTopic::moveLimit(int fastest)
{
    return std::min(50, fastest + fastest / 2 + 2);
}

int CheckmatesTopic::chosenLesson() const
{
    return std::max(0, lessonChoice_->currentIndex());
}

int CheckmatesTopic::chosenStage() const
{
    return std::max(0, stages_->indexOfTopLevelItem(stages_->currentItem()));
}

Board CheckmatesTopic::stageStart(int lesson, int index) const
{
    Board board;
    board.setFen(stage(lesson, index).fen);
    return board;
}

QString CheckmatesTopic::stageKey(int lesson, int index) const
{
    return QStringLiteral("checkmates/%1/%2").arg(text(this->lesson(lesson).name), text(stage(lesson, index).name));
}

bool CheckmatesTopic::learned(int lesson, int index) const
{
    return QSettings().value(stageKey(lesson, index) + QStringLiteral("/learned")).toBool();
}

int CheckmatesTopic::done(int lesson, int index) const
{
    return QSettings().value(stageKey(lesson, index) + QStringLiteral("/done")).toInt();
}

QString CheckmatesTopic::progress() const
{
    return tr("Checkmates: the stages learned and done");
}

// each stage's settings, the lesson and stage chosen kept
void CheckmatesTopic::forgetProgress()
{
    QSettings settings;
    settings.beginGroup("checkmates");
    for (const QString &lesson : settings.childGroups())
        settings.remove(lesson);
    refreshList();
}

// the lessons with how many of their stages are learned, and the chosen lesson's stages with their states
void CheckmatesTopic::refreshList()
{
    for (int l = 0; l < int(lessons_.size()); ++l) {
        int count = 0;
        for (int s = 0; s < int(lesson(l).lines.size()); ++s)
            count += learned(l, s) || done(l, s) > 0;
        lessonChoice_->setItemText(l, tr("%1 (%2 of %3)").arg(text(lesson(l).name)).arg(count).arg(lesson(l).lines.size()));
    }
    const int l = chosenLesson();
    for (int s = 0; s < stages_->topLevelItemCount() && s < int(lesson(l).lines.size()); ++s) {
        const int times = done(l, s);
        stages_->topLevelItem(s)->setText(1, times > 1    ? tr("Done %1×").arg(times)
                                             : times == 1 ? tr("Done")
                                             : learned(l, s) ? tr("Learned")
                                                             : tr("New"));
    }
}

// the chosen lesson's stages, the first that is not done chosen
void CheckmatesTopic::showStages()
{
    if (lessons_.empty())
        return;
    const QSignalBlocker blocker(stages_);
    stages_->clear();
    const int l = chosenLesson();
    int first = -1;
    for (int s = 0; s < int(lesson(l).lines.size()); ++s) {
        stages_->addTopLevelItem(new QTreeWidgetItem({text(stage(l, s).name), QString()}));
        if (first < 0 && done(l, s) == 0)
            first = s;
    }
    stages_->setCurrentItem(stages_->topLevelItem(std::max(first, 0)));
    QSettings().setValue("checkmates/stage", chosenStage());
    refreshList();
    showChosen();
}

// the chosen stage's start, unless a stage is being played
void CheckmatesTopic::showChosen()
{
    if (!started_ || running() || phase_ == Phase::Preparing)
        return;
    phase_ = Phase::Idle;
    showWidgets();
    showBoard(false);
    emit changed();
}

void CheckmatesTopic::start()
{
    started_ = true;
    wasFlipped_ = view_->flipped();
    view_->setEditing(false);
    view_->setFlipped(false);
    connect(view_, &BoardView::moveChosen, this, &CheckmatesTopic::moveChosen);
    refreshList();
    showWidgets();
    // the stage left before goes on, Black's reply to come after a moment; a practice prepared meanwhile begins
    if (running() && board_.sideToMove() == Black)
        replyTimer_->start();
    showBoard(false);
    if (phase_ == Phase::Preparing) {
        const mates::Material material = *mates::materialOf(stageStart(lesson_, stage_));
        prepare(material);
        if (!worker_ && table_ && table_->material() == material)
            beginPractice(false);
    } else if (!lessons_.empty())
        prepare(*mates::materialOf(stageStart(chosenLesson(), 0)));
}

void CheckmatesTopic::stop()
{
    if (!started_)
        return;
    started_ = false;
    replyTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    disconnect(view_, &BoardView::moveChosen, this, &CheckmatesTopic::moveChosen);
    view_->setMovable({});
    view_->setHint(-1, -1);
    view_->setNoteArrows({});
    view_->setTinted(0);
    view_->setBadge(-1);
    view_->setFlipped(wasFlipped_);
}

// Works out the table of an endgame in the background, keeping the last one; a table being worked out that is no longer
// wanted is stopped.
void CheckmatesTopic::prepare(mates::Material material)
{
    wanted_ = material;
    if (worker_) {
        if (working_ != material)
            *stopWorker_ = true;
        return;
    }
    if (table_ && table_->material() == material)
        return;
    working_ = material;
    auto result = std::make_shared<std::shared_ptr<const mates::Table>>();
    stopWorker_ = std::make_shared<std::atomic<bool>>(false);
    worker_ = QThread::create([result, material, stop = stopWorker_] { *result = std::make_shared<const mates::Table>(material, stop.get()); });
    connect(worker_, &QThread::finished, this, [this, result] {
        if (!*stopWorker_)
            table_ = *result;
        worker_->deleteLater();
        worker_ = nullptr;
        if (!table_ || table_->material() != *wanted_)
            prepare(*wanted_);
        else if (started_ && phase_ == Phase::Preparing && table_->material() == mates::materialOf(stageStart(lesson_, stage_))) {
            if (preparing_.elapsed() >= notifyAfterMs)
                emit sound(Sound::Notify);
            beginPractice(false);
        }
    });
    worker_->start(QThread::LowPriority);
}

void CheckmatesTopic::startStage(int lesson, int index, bool learn)
{
    if (lessons_.empty())
        return;
    replyTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    lesson_ = lesson;
    stage_ = index;
    learn_ = learn;
    moveNote_.clear();
    hintShown_ = 0;
    if (chosenLesson() != lesson)
        lessonChoice_->setCurrentIndex(lesson);
    if (chosenStage() != index)
        stages_->setCurrentItem(stages_->topLevelItem(index));
    if (learn) {
        start_ = board_ = stageStart(lesson, index);
        phase_ = Phase::Learning;
        showWidgets();
        showBoard(false);
        emit changed();
        return;
    }
    const mates::Material material = *mates::materialOf(stageStart(lesson, index));
    if (table_ && table_->material() == material) {
        beginPractice(false);
        return;
    }
    phase_ = Phase::Preparing;
    preparing_.start();
    board_ = stageStart(lesson, index);
    prepare(material);
    showWidgets();
    showBoard(false);
    emit changed();
}

// A practice game, from a new position like the stage's start or from the last one again.
void CheckmatesTopic::beginPractice(bool samePosition)
{
    if (!samePosition) {
        playing_ = table_;
        start_ = playing_->practicePosition(stageStart(lesson_, stage_), random_).value_or(stageStart(lesson_, stage_));
    }
    board_ = start_;
    fastest_ = playing_->movesToMate(board_);
    limit_ = moveLimit(fastest_);
    moves_ = wrongMoves_ = hinted_ = hintShown_ = 0;
    moveNote_.clear();
    phase_ = Phase::Practising;
    showWidgets();
    showBoard(false);
    emit changed();
}

void CheckmatesTopic::again()
{
    if (phase_ == Phase::Idle || phase_ == Phase::Preparing)
        return;
    if (learn_ || !playing_) {
        startStage(lesson_, stage_, learn_);
        return;
    }
    replyTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    beginPractice(true);
}

// the stage after this one, in the next lesson after a lesson's last
void CheckmatesTopic::next()
{
    if (phase_ == Phase::Idle)
        return;
    int lesson = lesson_, index = stage_ + 1;
    if (index >= int(this->lesson(lesson).lines.size())) {
        lesson = (lesson + 1) % int(lessons_.size());
        index = 0;
    }
    startStage(lesson, index, learn_);
}

// the piece of the hint's move, then the move; the game counts as hinted
void CheckmatesTopic::hint()
{
    if (learn_ || !userTurn() || hintShown_ >= 2)
        return;
    if (hintShown_ == 0) {
        ++hinted_;
        hintMove_ = mates::bestMove(*playing_, board_);
    }
    ++hintShown_;
    showBoard(false);
    emit changed();
}

bool CheckmatesTopic::userTurn() const
{
    return running() && board_.sideToMove() == White && wrongMove_.isNull() && !replyTimer_->isActive();
}

void CheckmatesTopic::moveChosen(int from, int to)
{
    if (!userTurn())
        return;
    Move move{};
    for (Move m : board_.legalMoves())
        if (m.from == from && m.to == to)
            move = m;
    if (move.isNull())
        return;
    if (learn_) {
        const std::vector<Move> &line = stage(lesson_, stage_).moves;
        if (move != line[size_t(board_.plies())]) {
            showWrong(move, QString());
            return;
        }
        play(move, true);
        if (board_.plies() >= int(line.size()))
            finish();
        else
            replyTimer_->start();
        emit changed();
        return;
    }
    const mates::Verdict verdict = mates::judge(*playing_, board_, move);
    if (verdict.movesLeft < 0) {
        ++wrongMoves_;
        QString reason;
        moveNote_ = wrongNote(move, reason);
        showWrong(move, reason);
        return;
    }
    moveNote_ = verdictNote(move, verdict);
    hintShown_ = 0;
    play(move, true);
    ++moves_;
    if (board_.result() == Result::Checkmate)
        finish();
    else if (moves_ >= limit_) {
        phase_ = Phase::OutOfMoves;
        emit sound(Sound::Notify);
    } else
        replyTimer_->start();
    showWidgets();
    emit changed();
}

// Black's move: the line's while learning, else the longest defence
void CheckmatesTopic::reply()
{
    if (!running() || board_.sideToMove() != Black)
        return;
    const Move move = learn_ ? stage(lesson_, stage_).moves[size_t(board_.plies())] : mates::bestDefence(*playing_, board_);
    play(move, false);
    emit changed();
}

void CheckmatesTopic::play(Move move, bool byUser)
{
    board_.makeMove(move);
    for (Sound s : soundsAfterMove(board_, byUser))
        emit sound(s);
    showBoard();
}

void CheckmatesTopic::showWrong(Move move, const QString &reason)
{
    wrongMove_ = move;
    wrongReason_ = reason;
    Board tried = board_;
    tried.makeMove(move);
    for (Sound s : soundsAfterMove(tried, true))
        emit sound(s);
    wrongTimer_->start();
    showBoard();
    emit changed();
}

// The stage's end: learned, or in practice mated, which counts as done within the limit without a wrong move or a hint.
void CheckmatesTopic::finish()
{
    QSettings settings;
    if (learn_) {
        phase_ = Phase::Learned;
        settings.setValue(stageKey(lesson_, stage_) + QStringLiteral("/learned"), true);
    } else {
        phase_ = Phase::Mated;
        if (wrongMoves_ == 0 && hinted_ == 0 && moves_ <= limit_)
            settings.setValue(stageKey(lesson_, stage_) + QStringLiteral("/done"), done(lesson_, stage_) + 1);
    }
    refreshList();
    showWidgets();
}

void CheckmatesTopic::showWidgets()
{
    const bool playing = phase_ != Phase::Idle && phase_ != Phase::Preparing;
    hint_->setEnabled(playing && !learn_ && phase_ == Phase::Practising);
    again_->setEnabled(playing);
    next_->setEnabled(playing);
    next_->setToolTip(learn_ ? tr("Learn the next stage") : tr("Practise the next stage"));
    learnButton_->setEnabled(!lessons_.empty());
    practiseButton_->setEnabled(!lessons_.empty());
}

// The position, the move to play or the hint, the notes' arrows, the box tinted, and the corners of the bishop and
// knight ringed.
void CheckmatesTopic::showBoard(bool animate)
{
    if (!started_ || lessons_.empty())
        return;
    const bool idle = phase_ == Phase::Idle;
    Board shown = idle ? stageStart(chosenLesson(), chosenStage()) : board_;
    if (!wrongMove_.isNull())
        shown.makeMove(wrongMove_);
    view_->setPosition(shown, animate);
    view_->setBadge(wrongMove_.isNull() ? -1 : wrongMove_.to, Label::Miss);
    view_->setMovable(userTurn() ? board_.legalMoves() : std::vector<Move>{});
    // the move to play while learning, the hint while practising
    view_->setHint(-1, -1);
    if (userTurn() && learn_) {
        const Move next = stage(lesson_, stage_).moves[size_t(board_.plies())];
        view_->setHint(next.from, next.to, true);
    } else if (userTurn() && hintShown_ > 0) {
        view_->setHint(hintMove_.from, hintShown_ >= 2 ? hintMove_.to : hintMove_.from, true);
    }
    std::vector<BoardView::Arrow> arrows;
    if (phase_ == Phase::Learning && wrongMove_.isNull())
        for (const NoteArrow &a : learnArrows())
            arrows.push_back({a.from, a.to, arrowColor(a.color)});
    const std::optional<mates::Material> material = mates::materialOf(shown);
    if (material == mates::Material::BishopKnight) {
        int bishop = 0;
        for (int sq = 0; sq < 64; ++sq)
            if (shown.at(sq) == makePiece(White, Bishop))
                bishop = sq;
        for (int corner : {0, 7, 56, 63})
            if ((fileOf(corner) + rankOf(corner)) % 2 == (fileOf(bishop) + rankOf(bishop)) % 2)
                arrows.push_back({corner, corner, cornerRing});
    }
    view_->setNoteArrows(arrows);
    view_->setTinted(material && mates::usesBox(*material) && shown.result() != Result::Checkmate ? mates::box(shown) : 0, boxTint);
}

// the notes on Black's last move and on the move to play, as the openings show them
QString CheckmatesTopic::learnNotes() const
{
    const CourseLine &line = stage(lesson_, stage_);
    const int first = board_.plies() - (phase_ == Phase::Learning && board_.sideToMove() == White ? 1 : 2);
    QStringList notes;
    Board board = start_;
    for (int i = 0; i <= first + 1 && i < int(line.moves.size()); ++i) {
        const Move m = line.moves[size_t(i)];
        if (i >= first)
            if (const std::string note = lesson(lesson_).note(board, m); !note.empty())
                notes << markMove(QStringLiteral("%1%2 %3")
                                      .arg(board.fullmoveNumber())
                                      .arg(board.sideToMove() == White ? "." : "...")
                                      .arg(text(board.san(m)))) +
                             ' ' + text(note);
        board.makeMove(m);
    }
    return notes.join('\n');
}

std::vector<NoteArrow> CheckmatesTopic::learnArrows() const
{
    const CourseLine &line = stage(lesson_, stage_);
    const int first = board_.plies() - (board_.sideToMove() == White ? 1 : 2);
    std::vector<NoteArrow> arrows;
    Board board = start_;
    for (int i = 0; i <= first + 1 && i < int(line.moves.size()); ++i) {
        if (i >= first)
            for (const NoteArrow &a : lesson(lesson_).noteArrows(board, line.moves[size_t(i)]))
                arrows.push_back(a);
        board.makeMove(line.moves[size_t(i)]);
    }
    return arrows;
}

// a winning move that is not the method's: one letting the king out of its box, or a slower one
QString CheckmatesTopic::verdictNote(Move move, const mates::Verdict &verdict)
{
    const QString played = markMove(text(board_.san(move)));
    const QString best = markMove(text(board_.san(verdict.best)));
    if (verdict.escapes && verdict.slow)
        return tr("%1 wins too, but isn't the method: the king got out of the box. Mate in %2 now, in %3 after %4.")
            .arg(played)
            .arg(verdict.movesLeft)
            .arg(verdict.fastest)
            .arg(best);
    if (verdict.escapes)
        return tr("%1 wins too, but isn't the method: the king got out of the box. After %2 the king would have stayed in.").arg(played, best);
    if (verdict.slow)
        return tr("%1 wins too, but slowly: mate in %2 now, in %3 after %4.").arg(played).arg(verdict.movesLeft).arg(verdict.fastest).arg(best);
    return {};
}

// why a move throws the win away, and a short reason for the status
QString CheckmatesTopic::wrongNote(Move move, QString &reason)
{
    const QString played = markMove(text(board_.san(move)));
    Board tried = board_;
    tried.makeMove(move);
    if (tried.result() == Result::Stalemate) {
        reason = tr("Stalemate: a draw.");
        return tr("%1 would be stalemate: the king would have no move and not be in check, so the game would be a draw.").arg(played);
    }
    for (Move m : tried.legalMoves())
        if (m.isCapture()) {
            const QString piece = pieceName(tried.at(m.to));
            reason = tr("The king could take the %1.").arg(piece);
            Board taken = tried;
            taken.makeMove(m);
            if (mates::materialOf(taken))
                return tr("After %1 the king could take the %2. The other %2 could still mate, but this lesson is the mate with both.").arg(played, piece);
            return tr("After %1 the king could take the %2, and the rest cannot mate.").arg(played, piece);
        }
    reason = tr("No forced mate after that move.");
    return tr("After %1 White could no longer force mate without losing a piece.").arg(played);
}

QString CheckmatesTopic::notes() const
{
    if (lessons_.empty())
        return {};
    if (phase_ == Phase::Idle) {
        const int l = chosenLesson(), s = chosenStage();
        return text(lesson(l).about) + "\n\n" + text(stage(l, s).name) + ": " + text(stage(l, s).about);
    }
    const QString about = text(stage(lesson_, stage_).about);
    if (learn_) {
        const QString notes = learnNotes();
        return notes.isEmpty() ? about : notes;
    }
    if (!moveNote_.isEmpty())
        return moveNote_;
    if (phase_ == Phase::Practising && moves_ == 0)
        return about + "\n\n" +
               (mates::usesBox(*mates::materialOf(start_))
                    ? tr("Any move that keeps a forced mate counts. A note says when a move lets the king out of the box or makes the mate slower.")
                    : tr("Any move that keeps a forced mate counts. A note says when a move makes the mate slower."));
    return about;
}

StatusText CheckmatesTopic::status() const
{
    const auto movesText = [](int n) { return n == 1 ? tr("1 move") : tr("%1 moves").arg(n); };
    switch (phase_) {
    case Phase::Idle:
        return {tr("Choose a lesson"), {tr("Learn the method, then practise from new positions.")}, StatusTone::Neutral, QStringLiteral("i")};
    case Phase::Preparing:
        return {tr("Preparing"), {tr("Working out the mates of this endgame…")}, StatusTone::Busy};
    case Phase::Learned:
        return {tr("Stage learned"), {tr("Next: practise from new positions.")}, StatusTone::Good, QStringLiteral("\u2713")};
    case Phase::Mated: {
        const QString line = tr("Mated in %1 (fastest: %2).").arg(movesText(moves_)).arg(fastest_);
        if (wrongMoves_ == 0 && hinted_ == 0)
            return {tr("Mate!"), {line}, StatusTone::Good, QStringLiteral("\u2713")};
        const QString how = wrongMoves_ == 0 ? (hinted_ == 1 ? tr("With a hint.") : tr("With %1 hints.").arg(hinted_))
                            : wrongMoves_ == 1 ? tr("With 1 wrong move.")
                                               : tr("With %1 wrong moves.").arg(wrongMoves_);
        return {tr("Mate"), {line, how}, StatusTone::Draw, QStringLiteral("\u2713")};
    }
    case Phase::OutOfMoves:
        return {tr("Out of moves"), {tr("No mate within %1.").arg(movesText(limit_)), tr("Press Again to try the same position.")}, StatusTone::Bad,
                QStringLiteral("\u00d7")};
    case Phase::Learning:
    case Phase::Practising:
        break;
    }
    if (!wrongMove_.isNull())
        return {tr("Wrong move"), {learn_ ? tr("Play the move marked with the arrow.") : wrongReason_}, StatusTone::Bad, QStringLiteral("\u00d7")};
    const QString counter = tr("Move %1 of %2.").arg(moves_ + 1).arg(limit_);
    if (board_.sideToMove() == Black)
        return learn_ ? StatusText{tr("Right"), {tr("Keep going…")}, StatusTone::Good, QStringLiteral("\u2713")}
                      : StatusText{tr("Black's move…"), {tr("Move %1 of %2 played.").arg(moves_).arg(limit_)}, StatusTone::Busy, {}, Black};
    if (learn_)
        return {tr("Your move"), {tr("Play the move marked with the arrow.")}, StatusTone::Good, {}, White};
    QStringList details{counter};
    if (hintShown_ > 0)
        details << (hintShown_ >= 2 ? tr("Hint: the move is marked with an arrow.") : tr("Hint: the piece is circled."));
    return {tr("Your move"), details, StatusTone::Good, {}, White};
}
