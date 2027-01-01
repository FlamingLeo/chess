#include "endgamestopic.h"

#include <QComboBox>
#include <QDir>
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

#include "movetext.h"

using namespace chess;

namespace {

constexpr int replyDelayMs = 500;
constexpr int wrongDelayMs = 500;

// the notes' arrows as the openings show them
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
    QFile file(QStringLiteral(":/courses/endgames.txt"));
    if (file.open(QIODevice::ReadOnly) && !readCourses(file.readAll().toStdString(), lessons).empty())
        lessons.clear();
    return lessons;
}

QString sideName(Color side)
{
    return side == White ? QObject::tr("White") : QObject::tr("Black");
}

// the legal move with that UCI name, null if there is none
Move fromUci(Board board, const QString &uci)
{
    for (Move m : board.legalMoves())
        if (text(uciName(m)) == uci)
            return m;
    return {};
}

// a move with its number, as in "2... Ke6"
QString numbered(Board board, Move move)
{
    return QStringLiteral("%1%2 %3").arg(board.fullmoveNumber()).arg(board.sideToMove() == White ? "." : "...").arg(text(board.san(move)));
}

// a side's pieces as a Syzygy table names them, e.g. "KRP"
QString tableSide(const Board &board, Color side)
{
    QString name = QStringLiteral("K");
    for (const auto &[type, letter] : {std::pair(Queen, 'Q'), {Rook, 'R'}, {Bishop, 'B'}, {Knight, 'N'}, {Pawn, 'P'}})
        for (int sq = 0; sq < 64; ++sq)
            if (board.at(sq) == makePiece(side, type))
                name += QLatin1Char(letter);
    return name;
}

} // namespace

EndgamesTopic::EndgamesTopic(BoardView *view, QObject *parent)
    : StudyTopic(parent), view_(view), lessons_(readLessons()), random_(std::random_device{}())
{
    // the stage: its notes and buttons
    note_ = new NoteLabel;
    note_->setObjectName("endgameNote");
    note_->setTextFormat(Qt::RichText);
    note_->setWordWrap(true);
    note_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    QSizePolicy policy = note_->sizePolicy();
    policy.setHorizontalPolicy(QSizePolicy::Ignored);
    note_->setSizePolicy(policy);
    notes_ = new QFrame;
    notes_->setObjectName("endgameNotes");
    auto *notesLayout = new QVBoxLayout(notes_);
    notesLayout->setContentsMargins(8, 6, 8, 6);
    notesLayout->addWidget(note_);
    hint_ = new QPushButton(tr("Hint"));
    hint_->setObjectName("endgameHint");
    hint_->setToolTip(tr("The piece to move; pressed again, the move"));
    again_ = new QPushButton(tr("Again"));
    again_->setObjectName("endgameAgain");
    again_->setToolTip(tr("Start the stage again, from the same position"));
    next_ = new QPushButton(tr("Next stage"));
    next_->setObjectName("nextEndgame");
    next_->setProperty("accent", true);
    box_ = new QGroupBox(tr("Stage"));
    box_->setObjectName("endgameBox");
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
    lessonChoice_->setObjectName("endgameLesson");
    for (const Course &lesson : lessons_)
        lessonChoice_->addItem(text(lesson.name));
    lessonChoice_->setCurrentIndex(std::clamp(QSettings().value("endgames/lesson").toInt(), 0, std::max(0, int(lessons_.size()) - 1)));
    stages_ = new QTreeWidget;
    stages_->setObjectName("endgameStages");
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
    learnButton_->setObjectName("learnEndgame");
    learnButton_->setToolTip(tr("The stage played move by move, with notes and the move to play marked"));
    practiseButton_ = new QPushButton(tr("Practise"));
    practiseButton_->setObjectName("practiseEndgame");
    practiseButton_->setToolTip(Stockfish::program().isEmpty() ? tr("Stockfish is not installed, see the README.")
                                                               : tr("Play a position like the stage's against Stockfish"));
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

    connect(replyTimer_, &QTimer::timeout, this, &EndgamesTopic::reply);
    connect(wrongTimer_, &QTimer::timeout, this, [this] {
        wrongMove_ = {};
        wrongReason_.clear();
        showBoard(false);
        emit changed();
    });
    connect(lessonChoice_, &QComboBox::currentIndexChanged, this, [this](int index) {
        QSettings().setValue("endgames/lesson", index);
        showStages();
    });
    connect(stages_, &QTreeWidget::currentItemChanged, this, [this] {
        QSettings().setValue("endgames/stage", chosenStage());
        showChosen();
    });
    connect(stages_, &QTreeWidget::itemDoubleClicked, this, [this] { startStage(chosenLesson(), chosenStage(), true); });
    connect(learnButton_, &QPushButton::clicked, this, [this] { startStage(chosenLesson(), chosenStage(), true); });
    connect(practiseButton_, &QPushButton::clicked, this, [this] { startStage(chosenLesson(), chosenStage(), false); });
    connect(hint_, &QPushButton::clicked, this, &EndgamesTopic::hint);
    connect(again_, &QPushButton::clicked, this, &EndgamesTopic::again);
    connect(next_, &QPushButton::clicked, this, &EndgamesTopic::next);
    const int savedStage = QSettings().value("endgames/stage").toInt();
    showStages();
    if (QTreeWidgetItem *item = stages_->topLevelItem(savedStage))
        stages_->setCurrentItem(item);
    showWidgets();
}

QString EndgamesTopic::name() const
{
    return tr("Endgames");
}

QString EndgamesTopic::chooseTitle() const
{
    return tr("Choose a lesson");
}

std::string EndgamesTopic::mirrored(const std::string &fen)
{
    const size_t space = fen.find(' ');
    std::string placement = fen.substr(0, space), result;
    size_t begin = 0;
    while (begin <= placement.size()) {
        const size_t end = std::min(placement.find('/', begin), placement.size());
        const std::string rank = placement.substr(begin, end - begin);
        result += std::string(rank.rbegin(), rank.rend()) + (end < placement.size() ? "/" : "");
        begin = end + 1;
    }
    return result + (space == std::string::npos ? std::string() : fen.substr(space));
}

bool EndgamesTopic::playsToWin(const Board &board, Color side)
{
    const auto material = [&board](Color color) {
        int sum = 0;
        for (int sq = 0; sq < 64; ++sq)
            if (board.at(sq) != NoPiece && colorOf(board.at(sq)) == color)
                switch (typeOf(board.at(sq))) {
                case Pawn:
                    sum += 1;
                    break;
                case Knight:
                case Bishop:
                    sum += 3;
                    break;
                case Rook:
                    sum += 5;
                    break;
                case Queen:
                    sum += 9;
                    break;
                default:
                    break;
                }
        return sum;
    };
    return material(side) > material(opposite(side));
}

bool EndgamesTopic::keepsResult(Score score, bool win, bool exact)
{
    if (score.mate)
        return score.value > 0;
    if (win)
        return exact ? score.value > 19000 : score.value >= 300;
    return exact ? score.value > -19000 : score.value > -200;
}

bool EndgamesTopic::hasTable(const QString &folder, const Board &board)
{
    const QString white = tableSide(board, White), black = tableSide(board, Black);
    const QDir dir(folder);
    return !folder.isEmpty() && (dir.exists(white + 'v' + black + ".rtbw") || dir.exists(black + 'v' + white + ".rtbw"));
}

int EndgamesTopic::chosenLesson() const
{
    return std::max(0, lessonChoice_->currentIndex());
}

int EndgamesTopic::chosenStage() const
{
    return std::max(0, stages_->indexOfTopLevelItem(stages_->currentItem()));
}

Board EndgamesTopic::stageStart(int lesson, int index) const
{
    Board board;
    board.setFen(stage(lesson, index).fen);
    return board;
}

QString EndgamesTopic::stageKey(int lesson, int index) const
{
    return QStringLiteral("endgames/%1/%2").arg(text(this->lesson(lesson).name), text(stage(lesson, index).name));
}

bool EndgamesTopic::learned(int lesson, int index) const
{
    return QSettings().value(stageKey(lesson, index) + QStringLiteral("/learned")).toBool();
}

int EndgamesTopic::done(int lesson, int index) const
{
    return QSettings().value(stageKey(lesson, index) + QStringLiteral("/done")).toInt();
}

// the side of the lesson being played, or else of the one chosen
Color EndgamesTopic::userSide() const
{
    return lesson(phase_ == Phase::Idle ? chosenLesson() : lesson_).side;
}

QString EndgamesTopic::progress() const
{
    return tr("Endgames: the stages learned and done");
}

// each stage's settings, the lesson and stage chosen kept
void EndgamesTopic::forgetProgress()
{
    QSettings settings;
    settings.beginGroup("endgames");
    for (const QString &lesson : settings.childGroups())
        settings.remove(lesson);
    refreshList();
}

// the lessons with how many of their stages are learned, and the chosen lesson's stages with their states
void EndgamesTopic::refreshList()
{
    for (int l = 0; l < int(lessons_.size()); ++l) {
        int count = 0;
        for (int s = 0; s < int(lesson(l).lines.size()); ++s)
            count += learned(l, s) || done(l, s) > 0;
        lessonChoice_->setItemText(l, tr("%1 (%2 of %3)").arg(text(lesson(l).name)).arg(count).arg(lesson(l).lines.size()));
    }
    if (lessons_.empty())
        return;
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
void EndgamesTopic::showStages()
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
    QSettings().setValue("endgames/stage", chosenStage());
    refreshList();
    showChosen();
}

// the chosen stage's start, unless a stage is being played
void EndgamesTopic::showChosen()
{
    if (!started_ || running())
        return;
    phase_ = Phase::Idle;
    showWidgets();
    showBoard(false);
    emit changed();
}

void EndgamesTopic::start()
{
    started_ = true;
    wasFlipped_ = view_->flipped();
    view_->setEditing(false);
    connect(view_, &BoardView::moveChosen, this, &EndgamesTopic::moveChosen);
    refreshList();
    showWidgets();
    // the stage left before goes on, the opponent's reply to come after a moment
    if (running() && !lessons_.empty() && board_.sideToMove() != userSide())
        replyTimer_->start();
    showBoard(false);
}

void EndgamesTopic::stop()
{
    if (!started_)
        return;
    started_ = false;
    replyTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    pending_ = {};
    if (hintSearch_ && searchId_ != 0)
        hintShown_ = 0;
    searchId_ = 0;
    if (stockfish_)
        stockfish_->clear();
    disconnect(view_, &BoardView::moveChosen, this, &EndgamesTopic::moveChosen);
    view_->setMovable({});
    view_->setHint(-1, -1);
    view_->setNoteArrows({});
    view_->setBadge(-1);
    view_->setFlipped(wasFlipped_);
}

void EndgamesTopic::startStage(int lesson, int index, bool learn)
{
    if (lessons_.empty() || (!learn && Stockfish::program().isEmpty()))
        return;
    replyTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    lesson_ = lesson;
    stage_ = index;
    learn_ = learn;
    if (chosenLesson() != lesson)
        lessonChoice_->setCurrentIndex(lesson);
    if (chosenStage() != index)
        stages_->setCurrentItem(stages_->topLevelItem(index));
    if (learn) {
        start_ = board_ = stageStart(lesson, index);
        moveNote_.clear();
        pending_ = reply_ = {};
        searchId_ = 0;
        hintShown_ = 0;
        phase_ = Phase::Learning;
        showWidgets();
        showBoard(false);
        emit changed();
        return;
    }
    beginPractice(false);
}

// A practice game, from the stage's position or one of its practice positions, seen in a mirror half the time, or
// from the last one again.
void EndgamesTopic::beginPractice(bool samePosition)
{
    if (!samePosition) {
        const CourseLine &line = stage(lesson_, stage_);
        std::vector<std::string> positions = line.practice;
        positions.push_back(line.fen);
        std::string fen = positions[std::uniform_int_distribution<size_t>(0, positions.size() - 1)(random_)];
        if (std::uniform_int_distribution<int>(0, 1)(random_) == 1)
            fen = mirrored(fen);
        if (!start_.setFen(fen))
            start_ = stageStart(lesson_, stage_);
    }
    replyTimer_->stop();
    wrongTimer_->stop();
    board_ = start_;
    pending_ = reply_ = wrongMove_ = {};
    searchId_ = 0;
    moves_ = wrongMoves_ = hinted_ = hintShown_ = 0;
    moveNote_.clear();
    end_.clear();
    error_.clear();
    phase_ = Phase::Practising;
    showWidgets();
    showBoard(false);
    emit changed();
}

void EndgamesTopic::again()
{
    if (phase_ == Phase::Idle)
        return;
    if (learn_) {
        startStage(lesson_, stage_, true);
        return;
    }
    beginPractice(true);
}

// the stage after this one, in the next lesson after a lesson's last
void EndgamesTopic::next()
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

// the piece of Stockfish's best move, then the move; the game counts as hinted
void EndgamesTopic::hint()
{
    if (learn_ || !userTurn() || hintShown_ >= 2 || searchId_ != 0)
        return;
    if (hintShown_ == 0) {
        ++hinted_;
        hintSearch_ = true;
        search(board_);
        emit changed();
        return;
    }
    ++hintShown_;
    showWidgets();
    showBoard(false);
    emit changed();
}

// asks Stockfish for its best line from the position
void EndgamesTopic::search(const Board &board)
{
    if (!stockfish_) {
        stockfish_ = new Stockfish(1, this);
        connect(stockfish_, &Stockfish::evaluated, this, &EndgamesTopic::judged);
        connect(stockfish_, &Stockfish::failed, this, &EndgamesTopic::stockfishFailed);
    }
    searchId_ = ++lastId_;
    stockfish_->evaluateLine(searchId_, text(board.fen()), {});
    showWidgets();
}

bool EndgamesTopic::userTurn() const
{
    return running() && board_.sideToMove() == userSide() && wrongMove_.isNull() && pending_.isNull() && !replyTimer_->isActive();
}

void EndgamesTopic::moveChosen(int from, int to)
{
    if (!userTurn())
        return;
    Move move{};
    for (Move m : board_.legalMoves())
        if (m.from == from && m.to == to && (move.isNull() || m.promotion == Queen))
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
    // a move that ends the game is judged here, any other by Stockfish
    Board after = board_;
    after.makeMove(move);
    const Result result = after.result();
    if (result == Result::Checkmate) {
        play(move, true);
        ++moves_;
        ended(tr("Mate in %1.").arg(moves_ == 1 ? tr("1 move") : tr("%1 moves").arg(moves_)));
        return;
    }
    if (result != Result::Ongoing) {
        if (win()) {
            ++wrongMoves_;
            moveNote_ = drawNote(result, markMove(text(board_.san(move))));
            showWrong(move, drawReason(result));
            return;
        }
        play(move, true);
        ++moves_;
        ended(drawReason(result));
        return;
    }
    pending_ = move;
    hintSearch_ = false;
    for (Sound s : soundsAfterMove(after, true))
        emit sound(s);
    search(after);
    showBoard();
    emit changed();
}

// Stockfish's line from the position after the user's move, or from the position for the hint
void EndgamesTopic::judged(int id, const std::vector<Stockfish::Line> &lines)
{
    if (id != searchId_)
        return;
    searchId_ = 0;
    if (hintSearch_) {
        hintMove_ = lines.empty() || lines[0].moves.isEmpty() ? Move{} : fromUci(board_, lines[0].moves[0]);
        hintShown_ = hintMove_.isNull() ? 0 : 1;
        showWidgets();
        showBoard(false);
        emit changed();
        return;
    }
    const Move move = pending_;
    pending_ = {};
    Board after = board_;
    after.makeMove(move);
    const Score score = lines.empty() ? Score{} : Score{lines[0].score.mate, -lines[0].score.value};
    const Move answer = lines.empty() || lines[0].moves.isEmpty() ? Move{} : fromUci(after, lines[0].moves[0]);
    const bool exact = hasTable(Stockfish::tablebases(), after);
    if (!keepsResult(score, win(), exact)) {
        ++wrongMoves_;
        const QString played = markMove(text(board_.san(move)));
        const QString opponent = sideName(opposite(userSide()));
        const QString reason = win() ? tr("%1 can draw now.").arg(opponent) : tr("%1 can win now.").arg(opponent);
        if (answer.isNull())
            moveNote_ = win() ? tr("After %1 %2 can draw.").arg(played, opponent) : tr("After %1 %2 wins.").arg(played, opponent);
        else if (win())
            moveNote_ = tr("After %1 %2 can draw with %3.").arg(played, opponent, markMove(numbered(after, answer)));
        else
            moveNote_ = tr("After %1 %2 wins with %3.").arg(played, opponent, markMove(numbered(after, answer)));
        wrongMove_ = move;
        wrongReason_ = reason;
        wrongTimer_->start();
        showWidgets();
        showBoard(false);
        emit changed();
        return;
    }
    moveNote_.clear();
    hintShown_ = 0;
    play(move, true, false);
    ++moves_;
    if (win() && move.promotion != NoPiece) {
        ended(tr("The pawn promotes after %1.").arg(moves_ == 1 ? tr("1 move") : tr("%1 moves").arg(moves_)));
        return;
    }
    if (!win() && moves_ >= holdMoves) {
        ended(tr("Held for %1 moves.").arg(moves_));
        return;
    }
    if (win() && moves_ >= winMoves) {
        phase_ = Phase::OutOfMoves;
        end_ = tr("No promotion within %1 moves.").arg(winMoves);
        emit sound(Sound::Notify);
        showWidgets();
        showBoard(false);
        emit changed();
        return;
    }
    if (answer.isNull()) {
        stockfishFailed(tr("Stockfish gave no move."));
        return;
    }
    reply_ = answer;
    replyTimer_->start();
    showWidgets();
    showBoard(false);
    emit changed();
}

// The practice cannot go on: the message says why.
void EndgamesTopic::stockfishFailed(const QString &message)
{
    if (phase_ != Phase::Practising)
        return;
    searchId_ = 0;
    pending_ = reply_ = {};
    replyTimer_->stop();
    phase_ = Phase::Stopped;
    error_ = message;
    showWidgets();
    showBoard(false);
    emit changed();
}

// the opponent's move: the line's while learning, else Stockfish's
void EndgamesTopic::reply()
{
    if (!running() || board_.sideToMove() == userSide())
        return;
    const Move move = learn_ ? stage(lesson_, stage_).moves[size_t(board_.plies())] : reply_;
    if (move.isNull())
        return;
    reply_ = {};
    play(move, false);
    // a draw by the rules ends the practice: held, or else failed
    if (!learn_ && board_.result() != Result::Ongoing && board_.result() != Result::Checkmate) {
        if (win()) {
            phase_ = Phase::Drawn;
            end_ = drawReason(board_.result());
            showWidgets();
        } else {
            ended(drawReason(board_.result()));
            return;
        }
    }
    emit changed();
}

void EndgamesTopic::play(Move move, bool byUser, bool withSound)
{
    board_.makeMove(move);
    if (withSound)
        for (Sound s : soundsAfterMove(board_, byUser))
            emit sound(s);
    showBoard();
}

void EndgamesTopic::showWrong(Move move, const QString &reason)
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

// the practice reached its goal: won or held
void EndgamesTopic::ended(const QString &how)
{
    end_ = how;
    finish();
    emit changed();
}

// The stage's end: learned, or in practice won or held, which counts as done without a wrong move or a hint.
void EndgamesTopic::finish()
{
    QSettings settings;
    if (learn_) {
        phase_ = Phase::Learned;
        settings.setValue(stageKey(lesson_, stage_) + QStringLiteral("/learned"), true);
    } else {
        phase_ = win() ? Phase::Won : Phase::Held;
        if (wrongMoves_ == 0 && hinted_ == 0)
            settings.setValue(stageKey(lesson_, stage_) + QStringLiteral("/done"), done(lesson_, stage_) + 1);
        if (board_.result() == Result::Ongoing)
            emit sound(Sound::Notify);
    }
    refreshList();
    showWidgets();
}

QString EndgamesTopic::drawReason(Result result) const
{
    switch (result) {
    case Result::Stalemate:
        return tr("A draw by stalemate.");
    case Result::InsufficientMaterial:
        return tr("A draw: not enough pieces left to mate.");
    case Result::Repetition:
        return tr("A draw by repetition.");
    case Result::FiftyMoves:
        return tr("A draw by the fifty-move rule.");
    default:
        return {};
    }
}

// why a move of the side playing to win would draw
QString EndgamesTopic::drawNote(Result result, const QString &played) const
{
    const QString opponent = sideName(opposite(userSide()));
    switch (result) {
    case Result::Stalemate:
        return tr("%1 would be stalemate: %2 would have no legal move and not be in check, so the game would be a draw.").arg(played, opponent);
    case Result::InsufficientMaterial:
        return tr("After %1 neither side could mate, so the game would be a draw.").arg(played);
    case Result::Repetition:
        return tr("%1 would repeat the position a third time, so the game would be a draw.").arg(played);
    default:
        return tr("%1 would make 50 moves each without a capture or a pawn move, so the game would be a draw.").arg(played);
    }
}

void EndgamesTopic::showWidgets()
{
    const bool playing = phase_ != Phase::Idle;
    hint_->setEnabled(phase_ == Phase::Practising && !learn_ && searchId_ == 0 && hintShown_ < 2);
    again_->setEnabled(playing);
    next_->setEnabled(playing);
    next_->setToolTip(learn_ ? tr("Learn the next stage") : tr("Practise the next stage"));
    learnButton_->setEnabled(!lessons_.empty());
    practiseButton_->setEnabled(!lessons_.empty() && !Stockfish::program().isEmpty());
}

// The position from the user's side, the move being judged or the wrong move, the move to play or the hint, and the
// notes' arrows.
void EndgamesTopic::showBoard(bool animate)
{
    if (!started_ || lessons_.empty())
        return;
    if (view_->flipped() != (userSide() == Black))
        view_->setFlipped(userSide() == Black);
    Board shown = phase_ == Phase::Idle ? stageStart(chosenLesson(), chosenStage()) : board_;
    if (!wrongMove_.isNull())
        shown.makeMove(wrongMove_);
    else if (!pending_.isNull())
        shown.makeMove(pending_);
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
    view_->setNoteArrows(arrows);
}

// the notes on the opponent's last move and on the move to play, as the openings show them
QString EndgamesTopic::learnNotes() const
{
    const CourseLine &line = stage(lesson_, stage_);
    const int first = board_.plies() - (phase_ == Phase::Learning && board_.sideToMove() == userSide() ? 1 : 2);
    QStringList notes;
    Board board = start_;
    for (int i = 0; i <= first + 1 && i < int(line.moves.size()); ++i) {
        const Move m = line.moves[size_t(i)];
        if (i >= first)
            if (const std::string note = lesson(lesson_).note(board, m); !note.empty())
                notes << markMove(numbered(board, m)) + ' ' + text(note);
        board.makeMove(m);
    }
    return notes.join('\n');
}

std::vector<NoteArrow> EndgamesTopic::learnArrows() const
{
    const CourseLine &line = stage(lesson_, stage_);
    const int first = board_.plies() - (board_.sideToMove() == userSide() ? 1 : 2);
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

QString EndgamesTopic::notes() const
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
    if (phase_ == Phase::Practising && moves_ == 0) {
        const QString opponent = sideName(opposite(userSide()));
        QString goal = win() ? tr("Play for the win: promote the pawn within %1 moves. Every move that keeps the win counts; a move that lets %2 draw is taken back.")
                                   .arg(winMoves)
                                   .arg(opponent)
                             : tr("Play for the draw: hold for %1 moves. Every move that keeps the draw counts; a move that lets %2 win is taken back.")
                                   .arg(holdMoves)
                                   .arg(opponent);
        if (!hasTable(Stockfish::tablebases(), start_))
            goal += ' ' + tr("Without the endgame tablebases, the moves are judged by Stockfish's evaluation, which is not always exact.");
        return about + "\n\n" + goal;
    }
    return about;
}

StatusText EndgamesTopic::status() const
{
    const Color user = lessons_.empty() ? White : userSide();
    switch (phase_) {
    case Phase::Idle:
        return {tr("Choose a lesson"), {tr("Learn the method, then practise against Stockfish.")}, StatusTone::Neutral, QStringLiteral("i")};
    case Phase::Learned:
        return {tr("Stage learned"), {tr("Next: practise against Stockfish.")}, StatusTone::Good, QStringLiteral("\u2713")};
    case Phase::Won:
    case Phase::Held: {
        const QString title = phase_ == Phase::Won ? tr("Won") : tr("Draw held");
        if (wrongMoves_ == 0 && hinted_ == 0)
            return {title + '!', {end_}, StatusTone::Good, QStringLiteral("\u2713")};
        const QString how = wrongMoves_ == 0 ? (hinted_ == 1 ? tr("With a hint.") : tr("With %1 hints.").arg(hinted_))
                            : wrongMoves_ == 1 ? tr("With 1 wrong move.")
                                               : tr("With %1 wrong moves.").arg(wrongMoves_);
        return {title, {end_, how}, StatusTone::Draw, QStringLiteral("\u2713")};
    }
    case Phase::Stopped:
        return {tr("Stockfish stopped"), {error_}, StatusTone::Bad, QStringLiteral("\u00d7")};
    case Phase::OutOfMoves:
    case Phase::Drawn:
        return {phase_ == Phase::OutOfMoves ? tr("Out of moves") : tr("Draw"), {end_, tr("Press Again to try the same position.")}, StatusTone::Bad,
                QStringLiteral("\u00d7")};
    case Phase::Learning:
    case Phase::Practising:
        break;
    }
    if (!wrongMove_.isNull())
        return {tr("Wrong move"), {learn_ ? tr("Play the move marked with the arrow.") : wrongReason_}, StatusTone::Bad, QStringLiteral("\u00d7")};
    if (!pending_.isNull())
        return {tr("Checking…"), {tr("Stockfish is judging the move.")}, StatusTone::Busy};
    const int limit = win() ? winMoves : holdMoves;
    if (board_.sideToMove() != user)
        return learn_ ? StatusText{tr("Right"), {tr("Keep going…")}, StatusTone::Good, QStringLiteral("\u2713")}
                      : StatusText{tr("%1's move…").arg(sideName(opposite(user))), {tr("Move %1 of %2 played.").arg(moves_).arg(limit)}, StatusTone::Busy, {}, opposite(user)};
    if (learn_)
        return {tr("Your move"), {tr("Play the move marked with the arrow.")}, StatusTone::Good, {}, user};
    QStringList details{win() ? tr("Win: move %1 of %2.").arg(moves_ + 1).arg(limit) : tr("Hold the draw: move %1 of %2.").arg(moves_ + 1).arg(limit)};
    if (searchId_ != 0 && hintSearch_)
        details << tr("Hint: Stockfish is searching…");
    else if (hintShown_ > 0)
        details << (hintShown_ >= 2 ? tr("Hint: the move is marked with an arrow.") : tr("Hint: the piece is circled."));
    return {tr("Your move"), details, StatusTone::Good, {}, user};
}
