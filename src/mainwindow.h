#pragma once

#include <QElapsedTimer>
#include <QStringList>
#include <QWidget>
#include <array>
#include <map>
#include <optional>

#include "courses.h"
#include "drawresign.h"
#include "explainer.h"
#include "insights.h"
#include "maia.h"
#include "openings.h"
#include "pgn.h"
#include "puzzles.h"
#include "review.h"
#include "stockfish.h"
#include "studytopic.h"

class BoardView;
class CheckList;
class CornerBadge;
class EvalGraph;
class InsightsWindow;
class Maia;
class MoveLine;
class RatingGraph;
class TimeGraph;
struct TextLook;
class QAction;
class QActionGroup;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QFrame;
class QGroupBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QRadioButton;
class QScrollArea;
class QStackedWidget;
class QTabBar;
class QTableWidget;
class QTimer;
class QToolButton;
class QTreeWidget;
class Sounds;

// a reason the review gives for a move by `mover`, as a sentence, e.g. "This hangs the knight on c3."
QString reasonText(const chess::Reason &reason, chess::Color mover);
// the verdict on a move, the move and the label's word marked, e.g. "Rh7 is a blunder"
QString verdict(chess::Label label, const QString &move);

class MainWindow : public QWidget {
    Q_OBJECT

public:
    MainWindow();
    ~MainWindow() override;

protected:
    // closing asks to save the game at stake first
    void closeEvent(QCloseEvent *event) override;

public:
    // Starts a game from the given position, the user playing `user` against Maia-3, with `moves` played from it
    // already (an opening course's line, or the analysis board's moves), which Take back does not take back. With
    // `wait` the game waits for New game, the user's first move or a premove before the opponent's first move.
    void newGame(chess::Color user, const std::string &fen = chess::Board::startFen, const std::vector<chess::Move> &moves = {},
                 bool wait = false);
    const chess::Board &board() const { return board_; }
    // Maia-3 is finding its move, or holding it back for the reply delay, or Stockfish is judging the position for
    // the opponent's turn or the user's draw offer
    bool botThinking() const;
    // Saves the game as PGN, or opens a saved one to replay it. Return "" on success, otherwise what went wrong.
    // A file with several games asks which one.
    QString saveGame(const QString &path);
    QString openGame(const QString &path);
    // Stockfish is reviewing the game, or has; finished when it has evaluated every position
    bool reviewing() const { return reviewing_; }
    bool reviewFinished() const;
    // moves from the start to the position on the board: fewer than played while looking back
    int shownPly() const { return viewPly_ >= 0 ? viewPly_ : board_.plies(); }
    // Maia-3 is scoring the reviewed game's moves
    bool maiaScoring() const { return maiaScoring_; }
    // the review's estimate of a side's rating
    std::optional<int> ratingEstimate(chess::Color side) const { return ratings_[side]; }
    // Stockfish is scoring Maia-3's likely moves for the practical chances and the moves by rating
    bool practicalScoring() const;
    // Stockfish is searching what good moves threaten, or the best moves in place of tricky ones
    bool threatsSearching() const;
    // A branch of the review: moves played from the game's position after branchPly moves in place of the game's next
    // move, -1 without one; the branch's moves shown, 0 while the game's position is; where the list shows a move of
    // it, in the list's viewport
    int branchPly() const { return branchPly_; }
    std::vector<chess::Move> branchMoves() const;
    int branchShown() const { return branchShown_; }
    QRect branchMoveRect(int index) const;
    // the puzzles built into the game, read on first use
    static const chess::PuzzleSet &puzzleSet();
    // the opening courses built into the game, read on first use
    static const std::vector<chess::Course> &courses();
    // Shows a puzzle by its index in puzzleSet(), or with `mistake` one of the user's mistakes instead, in the
    // puzzles; -1 for none.
    void showPuzzle(int index, const std::optional<chess::Mistake> &mistake = std::nullopt);
    bool inPuzzles() const { return puzzles_; }
    bool inAnalysis() const { return analysis_; }
    bool editingPosition() const { return editing_; }
    int puzzleIndex() const { return puzzleIndex_; }
    // a side's time left in ms in a game with a clock
    qint64 timeLeft(chess::Color side) const;
    // Sets a side's time left, as if it had used the rest.
    void setTimeLeft(chess::Color side, qint64 ms);
    // with human-like thinking time in a game with a clock, the time Maia-3 takes for the move it is thinking of, or
    // took for its last
    std::optional<qint64> thinkingMs() const { return thinkingMs_; }

private:
    using Tone = StatusTone;
    using Status = StatusText;
    // The status in its card, and in the window's title with the switch on.
    void showStatus(const Status &status, bool review);
    TextLook textLook(const QLabel *label, const QColor &background) const;

    void startClicked();
    // a new game from the settings, waiting or started
    void setUpGame(bool wait);
    void beginGame();
    void puzzlesClicked();
    void fillPuzzleFilters();
    void showDifficultyRanges();
    // Settings > Sound set: Built-in, the imported sets, then Import sounds…; the saved set ticked, or Built-in
    // without it
    void fillSoundSets();
    // imports the sound set in `folder` and chooses it; returns why it failed, empty if it did not
    QString importSoundSet(const QString &folder);
    // Settings > Reset progress…: deletes the kinds of progress ticked in a dialog
    void resetProgress();
    // the About box: the author, the code's page, whether the engines and tablebases were found, the Qt version and the credits
    void about();
    void nextPuzzle();
    void puzzleMove(chess::Move m);
    void puzzleStep();
    void hintClicked();
    void solutionClicked();
    void puzzleResult(bool solved);
    // a move tried in one of the user's mistakes, and Stockfish's judgement of it
    void mistakeMove(chess::Move m);
    void mistakeJudged();
    // whether the move tried in a mistake is on the board while Stockfish looks at it
    bool mistakeChecking() const;
    // the index in mistakes_ of the mistake shown; -1 if none, or if it was dropped
    int shownMistake() const;
    // The game's opening against the courses, once a game played here ends.
    void checkOpenings();
    // the opening check of the game in the review, if it has one
    struct CourseResult {
        std::vector<chess::Move> moves;
        int startPly = 0;
        chess::CourseFollow follow;
        std::vector<std::pair<int, int>> due; // the lines made due, by course and line
    };
    const CourseResult *reviewedCourses() const;
    void saveLineReviews();
    // Adds the user's mistakes in the reviewed game to mistakes_ once the review is done.
    void keepMistakes();
    void saveMistakes();
    // Leaves the puzzles, keeping the puzzle shown for keptPuzzle_.
    void stopPuzzles();
    // the last move tried in the puzzle that is not the solution's, in SAN, with why once Stockfish has searched it
    struct WrongTry {
        chess::Move move;
        QString san;
        std::optional<MoveExplainer::Explanation> explanation;
    };
    // the puzzle left for another tab, back as it was when Puzzles is clicked: its moves made and how it went
    struct KeptPuzzle {
        int index = -1;
        std::vector<chess::Move> moves;
        bool failed = false, hinted = false, done = false, solution = false, lastWrong = false, review = false, noneMissed = false;
        int hint = 0;
        std::optional<WrongTry> wrongTry = std::nullopt;
        std::optional<chess::Mistake> mistake = std::nullopt;
        bool noneMistake = false;
    };
    std::optional<KeptPuzzle> keptPuzzle_;
    // whether the user can make a move in the puzzle now
    bool puzzleTurn() const;
    Status puzzleStatus() const;
    void refreshPuzzle();
    // the due counts on the Study and Puzzles buttons and the Openings topic
    void refreshDue();
    int dueLines(int course) const;
    QString topicName(int index) const;
    // Asks why the puzzle's moves are good or bad once it is over, else searches the positions to come ahead.
    void explainPuzzle();
    // the opening courses: a line learned with its moves shown, practised from memory, or practised as one picked at
    // random of the lines learned in a course or in all of them
    enum class Study { Learn, Practise, MixCourse, MixAll };
    // the Study mode: the openings or another topic
    bool studying() const { return openings_ || topic_; }
    void studyClicked();
    void showTopic(int index);
    void stopTopic();
    void refreshTopic();
    void clearGame();
    void openingsClicked();
    void showCourse(int course);
    // the course chosen in the course list, -1 for none, and choosing one there; the list has the groups' headings too
    int chosenCourse() const;
    void chooseCourse(int course);
    void startLine(int course, int line, Study study, bool preview = false);
    // The line chosen in the list, as Learn starts it, but the opponent's first move waits for Learn or Practise.
    void previewLine(int line);
    void mixLine(bool all);
    void lineMove(chess::Move m);
    void lineStep();
    void lineFinished();
    void nextLineClicked();
    void lineHintClicked();
    // Leaves Study, the line shown kept by keepLine().
    void stopStudy();
    // Keeps the line shown, with its moves, for keptLine_; once, before the board is cleared or Study is left.
    void keepLine();
    // the line left for another tab, back as it was with Study: its course, index and how it is played, whether it is
    // only shown, the moves made, the wrong moves, the hint shown, whether a hint was shown and whether it is done
    struct KeptLine {
        int course = -1, line = -1;
        Study study = Study::Learn;
        bool preview = false;
        std::vector<chess::Move> moves;
        int wrong = 0, hint = 0;
        bool hinted = false, done = false;
    };
    std::optional<KeptLine> keptLine_;
    // whether the user can make a move in the line now
    bool lineTurn() const;
    Status lineStatus() const;
    // the notes on a line's moves `first` and `first` + 1, and their arrows
    QString lineNoteText(const chess::Course &course, const chess::CourseLine &line, int first) const;
    std::vector<chess::NoteArrow> lineNoteArrows(const chess::Course &course, const chess::CourseLine &line, int first) const;
    // the first of the two moves whose notes show: learning, on the user's turn, the opponent's last move, so that the
    // next move's note shows too; else the move before the last
    int lineNoteFirst() const;
    // "New", "Due", "Tomorrow", "In 3 days" or "Mastered"
    QString lineState(int course, int line) const;
    bool learned(int course, int line) const;
    void refreshOpenings();
    void moveChosen(int from, int to);
    int askPromotion(int to, chess::Color side);
    void play(chess::Move m);
    void startBotIfItsTurn();
    void botMoved(chess::Move m);
    void playPremove();
    void stopBot();
    void userMove(chess::Move m);
    void showWrongMove(chess::Move m);
    void takeBack();
    void resign();
    // Draw offers and resigning, with the setting on and Stockfish installed: Stockfish's score of the position on
    // the board, asked for at each of the opponent's turns, beside its move, and when the user offers a draw.
    bool drawsOn() const;
    enum class Judging { None, Turn, Offer };
    void judge(Judging kind);
    // its score for the side to move, empty if it found none
    void judged(std::optional<chess::Score> score);
    // Offers a draw, or accepts the opponent's.
    void offerDrawClicked();
    void agreeDraw();
    // ends the game once the opponent has resigned or a draw is agreed
    void endByDecision();
    void clearDrawOffers();
    // The analysis board: the game's moves from its first position, both sides moved by the user, with Stockfish's
    // best lines for the shown position. A move at an earlier position replaces the moves after it. The Analysis
    // tab also shows an opened game, with the same lines, and reviews.
    void analysisClicked();
    // The analysis board with the moves on the board; an opened game is no longer kept.
    void startAnalysis(bool show = true);
    // the game opened in the Analysis tab, kept while another tab is shown until a game begins in Play: its text,
    // where it came from, the move shown and whether the board was turned
    struct OpenedGame {
        std::string text;
        QString source, kind, file;
        int viewPly = -1;
        bool flipped = false;
    };
    std::optional<OpenedGame> opened_;
    // The cross on the status card: the opened game closed, the analysis board from the usual position.
    void closeGame();
    void stopAnalysis();
    void analysisMove(chess::Move m);
    void startAnalysisEngines();
    void askAnalysis(chess::Board shown);
    // Stockfish's lines for the shown position, none if empty, with their depth
    void showAnalysisLines(const chess::Board &shown, const std::vector<Stockfish::Line> &lines);
    bool analysisShown() const;
    void refreshAnalysis(chess::Board shown);
    Status analysisStatus(chess::Board shown) const;
    // the position editor of the analysis board: pieces placed on the squares, the side to move and castling
    void editClicked();
    void setEditPosition(const chess::Board &board);
    void editSquare(int square, bool remove);
    void refreshEditor();
    void editDone();
    // Stops the clock that runs, then starts the clock of the side to move once each side has made a move after the
    // opening, unless the game is over.
    void startClock();
    void stopClock();
    // repaints the clocks, ends the game when the running one reaches 0 and gives the ten-second warning
    void tickClock();
    void showClocks();
    // the side's time has run out
    void flag(chess::Color side);
    // the longest the opponent may take for its move on its clock; no limit while its clock does not run
    qint64 moveBudgetMs() const;
    // the user's score in the game once it is over: 1 for a win, 0.5 for a draw, 0 for a loss
    double userScore();
    // updates the user's rating against Maia-3 once a game that counts is over
    void rateGame();
    // the rating Maia-3 plays at: the one chosen, or the user's level, their rating against it between 600 and 2600
    int maiaElo() const;
    void refreshLevel();
    // Starts a game from the position on the board, the user playing the side at the bottom, with the moves before it,
    // which Take back does not take back. For a finished or opened game, at a position that is not over.
    void playOn();
    bool canPlayOn();
    // the board at the shown move, or the position of a move tried again
    chess::Board shownBoard() const;
    bool gameOver();
    void showPly(int ply);
    // the game as PGN stores it: the players, the result once it is over, the moves with their clock times and,
    // while reviewing and `withReview`, the evaluations and the labels' marks
    chess::Game gameRecord(bool withReview = true);
    void saveClicked();
    // the path chosen in the Save game dialog, "" if cancelled
    QString askSavePath();
    // Writes `text` to the file; returns "" on success, otherwise what went wrong.
    QString writeGameFile(const QString &path, const std::string &text);
    // The game in Play that replacing it now would lose, as PGN: one with a move of the user's, neither saved as it
    // is nor kept for Insights; while another tab is shown, the kept game as it was left.
    struct LeftGame {
        std::string pgn;
        bool finished = false;
    };
    std::optional<LeftGame> gameAtStake();
    // Asks whether to save the game at stake before it is replaced, where Ask before leaving a game is on. False: stay.
    bool leaveGame();
    bool askSave(const LeftGame &game);
    // The game in Play left for another tab, back as it was with Play: its position and moves, the move shown and the
    // side at the bottom, whether it waits, its clocks as they stopped, how it ended, the draw offers, the ratings,
    // what was saved and kept of it, its key and what replacing it would lose. Maia-3's move and the premoves are
    // dropped and come again.
    struct KeptPlay {
        chess::Board board;
        chess::Color user = chess::White, firstSide = chess::White;
        int firstMoveNumber = 1, openingPlies = 0, viewPly = -1;
        std::vector<QString> sans;
        bool waiting = false, flipped = false;
        std::vector<double> clocks;
        double increment = 0;
        qint64 baseMs = 0, incrementMs = 0;
        std::array<qint64, 2> timeLeft{};
        std::optional<chess::Color> flagged, resigned;
        bool warned = false, drawAgreed = false, opponentOffer = false, userOffered = false, rated = false;
        chess::DrawOrResign drawOrResign;
        int askedElo = -1, ratedElo = -1;
        std::string savedPgn, savedPlainPgn;
        QString keptPath, historyError;
        std::string key;
        std::optional<LeftGame> stake;
    };
    std::optional<KeptPlay> keptPlay_;
    // Keeps the game in Play, where it is shown or reviewed, with its clocks stopped, until Play restores it or a new
    // game replaces it; called before another mode takes the board.
    void keepPlay();
    void restorePlay();
    // the key of the game in Play, shown or kept
    std::string playKey() const;
    // A question with Save…, Don't save and Cancel, and Don't ask again, which turns `setting` off; for Save…, `text`
    // saved in the file chosen. False: cancelled.
    bool askSaveText(const char *name, const QString &title, const QString &question, const QString &loss, const std::string &text,
                     QAction *setting);
    // The analysis board left for another tab, as it was, until a game begins: its moves from its first position and
    // their clocks, the move and side shown, whether the editor was open, the game it was started from, as its key,
    // its text, whether it has moves of its own that are not saved, and the texts saved last.
    struct KeptAnalysis {
        chess::Board board;
        std::vector<QString> sans;
        std::vector<double> clocks;
        chess::Color firstSide = chess::White;
        int firstMoveNumber = 1;
        int viewPly = -1;
        bool flipped = false;
        bool editing = false;
        std::string origin;
        std::string pgn;
        bool changed = false;
        std::string savedPgn, savedPlainPgn;
    };
    std::optional<KeptAnalysis> keptAnalysis_;
    std::string analysisOrigin_; // the game the analysis board was started from, as its key
    void keepAnalysis();
    void restoreAnalysis();
    // the analysis board differs from the game it was started from, or the editor from its position, and is not saved
    bool analysisChanged();
    // Before what the Analysis tab holds is closed, where Ask before closing the analysis is on: by a new game, an
    // analysis board with moves of its own (with Save…), a review of the game in Play or an opened game; by another
    // game opened or quitting, the analysis board. A review is not asked about where the question about saving its
    // game comes. False: stay.
    enum class Closing { NewGame, Replace };
    bool closeAnalysis(Closing why);
    void openClicked();
    void pasteClicked();
    // Opens the game or position in the analysis box's field, which empties; says what is wrong if it cannot.
    void loadInput();
    // The game history: the game that just ended kept in its file, if keeping is on, for a game against Maia-3 with a
    // move of the user's after any book moves; a game ended again after Take back keeps its file. A review of a kept
    // game is added to its file once Stockfish and Maia-3 are done with it.
    void keepGame();
    void keepReview();
    void insightsClicked();
    void phasePuzzles(int phase);
    // opens a kept game to replay and review it
    void openKept(const QString &path);
    // Opens a game of a PGN text, asking which one if there are several, or a position in FEN. `source` names the
    // text in errors, `kind` starts the status, as in "Saved game".
    QString openText(const std::string &text, const QString &source, const QString &kind, const QString &file = {});
    chess::Board positionAt(int ply) const;
    // the side to move after `ply` moves
    chess::Color sideAt(int ply) const { return ply % 2 == 0 ? firstSide_ : chess::opposite(firstSide_); }
    void reviewClicked();
    void stopReview();
    // The review left for another tab, of a game played here or an opened game, or by Close review: the game, as its
    // first position and moves, and the move shown, so that Analysis shows the review again.
    void leaveReview();
    std::optional<std::pair<std::string, int>> leftReview_;
    std::string gameKey() const;
    // Stockfish's help while playing, by the switches of Settings > While playing: whether a game shows it, asking
    // for what it shows, dropping what was asked, and showing it
    bool helping() const;
    void askLive();
    void clearLive();
    void showLive(const chess::Board &shown);
    void evaluated(int id, const std::vector<chess::EngineLine> &lines);
    void updateReview();
    std::optional<double> whiteWin(int ply) const;
    void askPractical(int ply);
    void askChart(int ply);
    void askThreat(int ply);
    void askBestThreat(int ply);
    bool trickyCandidate(const chess::Board &board, chess::Move move, std::optional<chess::Label> label, int ply) const;
    std::optional<double> practicalWin(int ply) const;
    // a score as the comment shows it: its text from White's side, and who it says is ahead, 1 White, -1 Black, 0
    // neither
    struct Chip {
        QString text;
        int ahead = 0;
    };
    static Chip scoreChip(chess::Score score, chess::Color side);
    // a phase of the game in the start position's table: its name, the move it starts with and each side's accuracy in
    // it, none for a side without moves there
    struct PhaseRow {
        QString name, from;
        std::array<std::optional<double>, 2> accuracy;
    };
    // What the review says about a move or the start position: its label if it has one, a title; the evaluation
    // before and after a move; Maia-3's rating, how often players of it play the move and the best one, and what
    // players get in practice from the position before the move and after it, with what those mean; the move's time;
    // why; the best line's moves and the
    // opponent's best reply where they are shown; at the start each phase's row. A move's rows show a dash where
    // they have nothing, or "…" while Maia-3's and the practical chances are being scored; others are blank.
    struct Comment {
        std::optional<chess::Label> label = {};
        QString title = {};
        bool move = false;
        std::vector<Chip> evaluation = {};
        int rating = 0;
        QString maia = {};
        std::optional<Chip> practical = {}, practicalAfter = {};
        QString maiaTip = {};
        QString practicalTip = {};
        QString time = {};
        QString course = {}, courseTip = {};
        QString why = {};
        QString best = {};
        bool nextBest = false; // `best` is the next best line, the move being Stockfish's best
        QString reply = {};
        std::optional<Chip> replyScore = {}; // shown in the review
        bool replyCited = false; // `why` names moves or material of the reply's line, which the review then keeps
        std::vector<chess::ReasonArrow> arrows = {}; // for why
        std::vector<PhaseRow> phases = {};
        std::optional<chess::GameSummary> summary = {}; // at the start of a finished review, for the summary side
        int chart = -1; // the game's move whose position the moves by rating are for, -1 for none
        bool loading = false; // the review has not got to it yet
    };
    Comment moveComment(int ply) const;
    // the Course row of the game's move at `i` in a review with an opening check, with the course's arrows where the
    // user's move left the courses
    void addCourseFacts(Comment &comment, int i) const;
    void showComment(const Comment &comment);
    // a comment's arrows on the board, faint under the best move's: red for threats, green for defences, yellow for
    // plans; none clears only those the review or a puzzle showed. With `tried`, that move first, as a grey arrow.
    void showNoteArrows(const std::vector<chess::ReasonArrow> &arrows, chess::Move tried = {});
    void showByRating(int i, const QColor &background);
    // the comment box's height for a move with `rows` rows of facts, with the start position's sections `startExtra`
    // higher for the summary
    void sizeComment(int rows, bool tabs, int startExtra = 0);
    static void showChip(QLabel *label, const std::optional<Chip> &chip, const QString &none);
    // a style sheet for a section named `name` outside the review's comment: a thin border around the base colour
    QString sectionSheet(const char *name) const;
    // text in a dim colour that can still be read on the base colour, in italics, as rich text
    QString dimText(const QString &text) const;
    bool byRatingLoading(int i) const;
    void refreshReview(const chess::Board &shown);
    void refreshPanel();
    void refreshModeBar();
    void showRating();
    int chanceRating(chess::Color side) const;
    std::optional<double> moveSeconds(int i) const;
    std::vector<PhaseRow> phaseRows() const;
    // The review's summary of a finished review of a game: what a side's moves showed. The side shown is the
    // user's in a game against Maia-3, else the one at the bottom of the board. A summary tag's tooltip, and what a
    // problem opens to practise: puzzles of a theme or phase, the Endgames topic, or the course line (the Openings
    // topic where the review left none).
    chess::Color summarySide() const;
    std::optional<chess::GameSummary> gameSummary(chess::Color side) const;
    QString findingTip(const chess::Finding &finding) const;
    void practise(const chess::Finding &finding);
    // new puzzles of a theme, "" for any, and a phase, -1 for any, with only those ticked in the Theme and Phase lists
    void practisePuzzles(const QString &theme, int phase);
    void nextKeyMove();
    void retryClicked();
    void tryMove(chess::Move m);
    // A move in the review's shown position: the game's next move or the branch's goes forward to it; another starts
    // a branch there in place of the one before, or cuts the branch there and goes on with it. branchMove plays it,
    // lineClicked the moves of the best line or reply up to the one clicked, stepBranch only goes on.
    void branchMove(chess::Move m);
    void stepBranch(chess::Move m);
    void lineClicked(bool reply, int index);
    // The best line from the position before the shown move (the next best for a brilliant move that is the best),
    // or with `reply` the best reply from the shown position, in a review Stockfish's live line where the comment shows it:
    // the position it starts from and its moves; none where there is no such line. With the mouse over one of its
    // moves (`preview_`, with the line's text then) the board shows the position after it.
    std::optional<std::pair<chess::Board, std::vector<chess::Move>>> shownLine(bool reply) const;
    void lineHovered(bool reply, int index);
    std::optional<std::pair<chess::Board, chess::Board>> previewBoards() const;
    void showBranch(int shown);
    // the position after the branch's first `count` moves
    chess::Board branchPosition(int count) const;
    void askBranch(size_t index);
    void updateBranch();
    Comment branchComment() const;
    // the comment on a move Stockfish has judged, named as in "2. Nf3", made in `before`; `threat` and
    // `opponentThreat` are Stockfish's lines with the mover to move again after it and with the opponent to move
    // before it, where it searched those; `trap` says why a tricky move is tricky, where that is known; with
    // `answerHidden` neither the best line nor a reason naming the best move
    Comment judgedComment(const QString &name, const chess::Board &before, chess::Move move, chess::Label label, const chess::Evaluation &evalBefore,
                          const chess::Evaluation &evalAfter, const chess::Evaluation *threat, const chess::Evaluation *opponentThreat,
                          const QString &trap = {}, bool answerHidden = false) const;
    static void setReplies(Comment &comment, const chess::Board &after, const chess::Evaluation &replies);
    // in a review, Stockfish's live lines for the shown position once it has searched as many positions as the
    // review's search did; null before
    const chess::Evaluation *liveReplies() const;
    // the row of the branch in the move list, -1 without one; the row and column of the game's move `index`, below
    // the branch's row if it is under it
    int branchRow() const;
    std::pair<int, int> moveCell(int index) const;
    // the shown move in the move list, or its end while the latest position is shown
    void scrollToShown();
    void fitBranchRow();
    // the shown position sounds as its move did when played, without the game's end; back a move as a plain move
    void showSound(chess::Board shown, bool back);
    QString moveName(int index) const;
    int userMoves() const;
    void refresh();
    // after the piece set or the squares changed: everything showing them drawn again, the board and move list by
    // refresh()
    void boardLookChanged();
    // the editor's buttons' pieces, on a light square, the chosen one on a selected one
    void paletteIcons();
    Status gameStatus(chess::Result result) const;

    chess::Board board_;
    chess::Color user_ = chess::White;
    chess::Color firstSide_ = chess::White;
    int firstMoveNumber_ = 1;
    std::vector<QString> sans_;

    QElapsedTimer botClock_; // since Maia-3's turn began
    QTimer *botDelay_;
    QTimer *premoveDelay_;              // until the opponent's piece has landed, for the first premove
    std::vector<chess::Move> premoves_; // the user's premoves, to be made in turn
    chess::Move botMove_{};  // found, waiting for the delay to pass
    Maia *maia_;
    QString maiaError_; // why Maia-3 stopped, shown on its turn
    std::optional<chess::Color> resigned_; // the side that resigned
    bool drawAgreed_ = false;
    // draw offers and resigning: what Stockfish is asked for, its answers carrying the number of the request and
    // older ones dropped; the opponent's move waiting for the answer; the opponent's turns counted toward a draw offer
    // or resigning; a draw offered by the opponent with its last move, or by the user since their last move
    Stockfish *judge_;
    Judging judging_ = Judging::None;
    int judgeId_ = 0;
    std::optional<chess::Move> heldMove_;
    chess::DrawOrResign drawOrResign_;
    bool opponentOffer_ = false;
    bool userOffered_ = false;
    int viewPly_ = -1;     // the position looked back at, in moves from the start; -1 for the latest
    bool waiting_ = false; // set up, waiting for New game, the user's first move or a premove
    bool replay_ = false;  // an opened saved game: its moves can be looked at, not played on
    std::string replayResult_; // the replayed game's result as PGN writes it, such as "1-0"
    Status replayStatus_;                 // what the status says during a replay
    bool noteArrowsShown_ = false;        // the board shows a review comment's arrows
    std::array<QString, 2> replayNames_; // the replayed game's players, by colour
    std::optional<chess::Color> replayUser_; // the replayed game's player named "You"
    QString replayDate_;                     // the replayed game's date, as "2026-12-30", or ""
    std::vector<double> clocks_; // the game's clock times after each move, as in chess::Game
    double increment_ = 0;       // seconds added to a clock after each move
    // the clocks: each side's time at the start and the time added after each of its moves in ms, 0 for a game
    // without; each side's time left when its clock last stopped, the side whose clock runs and since when; the side
    // whose time ran out
    qint64 baseMs_ = 0;
    qint64 incrementMs_ = 0;
    std::array<qint64, 2> timeLeft_{};
    std::optional<chess::Color> clockSide_;
    QElapsedTimer turnClock_;
    QTimer *clockTimer_; // until the running clock's face changes
    std::optional<chess::Color> flagged_;
    bool warned_ = false; // the ten-second warning was given, until the user's time is above 15 s again
    std::optional<qint64> thinkingMs_;
    Sounds *sounds_;

    // the review: Stockfish's evaluation of each position from the first, the moves' labels and the accuracy
    Stockfish *stockfish_;
    bool stockfishInstalled_;
    bool maiaInstalled_;
    QString stockfishError_;
    bool reviewing_ = false;
    QElapsedTimer reviewClock_; // since the review began, until all of it is done
    std::vector<std::optional<chess::Evaluation>> evals_;
    std::vector<std::optional<chess::Label>> labels_;
    std::optional<std::array<double, 2>> accuracy_;
    // the game's phases, and each side's accuracy in the opening, the middlegame and the endgame, once the game's
    // accuracy is known; empty for a side without moves in a phase
    chess::Phases phases_;
    std::array<std::array<std::optional<double>, 2>, 3> phaseAccuracy_{};
    int bookMoves_ = 0;
    // trying a move again: the position it was made in, the move tried, what it is and Stockfish's lines after it
    int retryPly_ = -1;
    chess::Move retryMove_{};
    std::optional<chess::Label> retryLabel_;
    std::optional<chess::Evaluation> retryEval_;
    int retryId_ = 0; // Stockfish's evaluations for retries have negative ids, the latest one is wanted
    // what Maia-3 makes of the reviewed game's moves: whether it is installed, scoring them, what it found and why it
    // could not; each side's moves and estimated rating
    MaiaReview *maiaReview_;
    bool maiaReviewInstalled_;
    bool maiaScoring_ = false;
    std::optional<MaiaScores> maiaScores_;
    QString maiaReviewError_;
    std::array<int, 2> sideMoves_{};
    std::array<std::optional<int>, 2> ratings_;
    std::array<int, 2> gameRatings_{}; // the players' ratings in an opened game, 0 where it has none
    // for the practical chances, Stockfish's lines for the moves practicalMoves adds in each position before a move:
    // empty where it adds none, unknown until scored; no entries before Maia-3 has scored the game
    std::vector<std::optional<chess::Evaluation>> practicalEvals_;
    // for the moves by rating, Stockfish's lines for the other moves ratingMoves gives, the same way
    std::vector<std::optional<chess::Evaluation>> chartEvals_;
    // what each good move threatens: Stockfish's line in threatPosition after it, empty where there is nothing to
    // search, unknown until searched and for the other moves
    std::vector<std::optional<chess::Evaluation>> threatEvals_;
    std::vector<bool> threatAsked_;
    // what the best move threatens, where the move played may be Tricky, the same way
    std::vector<std::optional<chess::Evaluation>> bestThreatEvals_;
    std::vector<bool> bestThreatAsked_;
    // while playing, the review's evaluations, labels and threats above are filled as the switches need them: the
    // positions asked for, the moves they were asked for, and what the side that just moved threatens on the user's
    // turn, as the position searched (empty for none), the number of its request and Stockfish's line
    std::vector<bool> liveAsked_;
    std::vector<chess::Move> liveLine_;
    QString liveThreatRequest_;
    int liveThreatId_ = 0;
    std::optional<chess::Evaluation> liveThreatEval_;
    // the branch: each move with Stockfish's evaluation of the position after it, its label and what it threatens as
    // for the game's moves, and the ids of Stockfish's requests for them, so that answers for moves since cut from
    // the branch are dropped
    struct BranchMove {
        chess::Move move;
        std::optional<chess::Evaluation> eval = {};
        std::optional<chess::Label> label = {};
        std::optional<chess::Evaluation> threat = {};
        bool threatAsked = false;
        int evalId = 0;
        int threatId = 0;
    };
    int branchPly_ = -1;
    std::vector<BranchMove> branch_;
    int branchShown_ = 0;
    int branchRequests_ = 0;

    BoardView *view_;
    QFrame *statusCard_;
    QLabel *statusIcon_;
    QLabel *status_;
    QLabel *statusDetail_;
    QToolButton *statusSave_;
    QToolButton *closeGame_; // on the status card of an opened game
    QLabel *statusSaved_; // "Saved" beside statusSave_ while the game is as last saved
    std::string savedPgn_; // the game last saved, as its text; "" if none or a game started since
    std::string savedPlainPgn_; // the same without the review's evaluations and marks
    QLabel *opening_;
    QTableWidget *moves_;
    QComboBox *maiaElo_; // the user's level first, then the ratings
    // the Settings menu: the choices of the reply delay and the animation, each with its value in ms as data, and the
    // settings it turns on and off
    QActionGroup *delay_;
    QActionGroup *animation_;
    QAction *humanTime_;
    QAction *drawsResign_;
    QAction *sound_;
    QMenu *soundSetMenu_;
    QActionGroup *soundSet_; // each set's name as data, empty for the built-in sounds
    QAction *pieceIcons_;
    QAction *activityTitle_;
    QAction *boardLook_;
    QAction *keepGames_;
    QAction *askToSave_;
    QAction *askToClose_;
    QAction *liveBar_;
    QAction *liveFeedback_;
    QAction *liveBest_;
    QAction *liveThreat_;
    // what the analysis board, opened games and reviews show
    QAction *viewBar_;
    QAction *viewBest_;
    QAction *viewThreat_; // Show threat's
    QAction *viewNoteArrows_;
    QAction *viewLines_;
    QAction *courseCheck_; // the opening check against the courses at the end of a game
    // the Game menu
    QAction *newGame_;
    QAction *open_;
    QAction *paste_;
    QAction *save_;
    QAction *insightsAction_;
    // the mode bar, with puzzlesButton_ and analysisButton_
    QPushButton *playButton_;
    QPushButton *takeBack_;
    QPushButton *resign_;
    QPushButton *offerDraw_;
    QPushButton *playOn_;
    QPushButton *analysisPlayOn_; // Play on, on the analysis board
    QPushButton *flip_;
    QToolButton *back_;
    QToolButton *forward_;
    QPushButton *review_;
    QPushButton *nextKey_;
    QPushButton *retry_;
    QPushButton *reviewEdit_; // Edit position, in a review
    QGroupBox *gameBox_; // the game's buttons, or the review's
    QWidget *newGameBox_;
    QWidget *reviewBox_;
    // White's chances over the game, or each move's time where the game has clock times
    QTabBar *graphTabs_;
    QStackedWidget *graphs_;
    EvalGraph *graph_;
    TimeGraph *timeGraph_;
    QLabel *accuracyCells_[2];   // by side
    QLabel *countCells_[2][chess::labelCount]; // by side and label
    QLabel *rating_;
    int badgeSize_;              // of the badges beside the review's text
    QFrame *commentBox_;
    QLabel *commentBadge_;
    QLabel *commentTitle_;
    QFrame *factsBox_;           // the rows of the evaluation, Maia-3, in practice and time
    QLabel *evaluationLabel_;
    QLabel *evaluationBefore_;
    QLabel *evaluationArrow_;
    QLabel *evaluationAfter_;
    QWidget *maiaRow_;
    QWidget *replyRow_;
    QLabel *maiaLabel_;
    QLabel *maiaText_;
    QWidget *practicalRow_;
    QLabel *practicalLabel_;
    QLabel *practical_;
    QLabel *practicalArrow_;
    QLabel *practicalAfter_;
    QWidget *timeRow_;
    QLabel *timeLabel_;
    QLabel *timeText_;
    QWidget *courseRow_;
    QLabel *courseLabel_;
    QLabel *courseText_;
    QFrame *whyBox_;
    QLabel *whyIcon_;
    QLabel *why_;
    QFrame *bestBox_;            // the best line and reply
    QLabel *bestLabel_;
    QLabel *replyLabel_;
    QLabel *replyScore_;
    MoveLine *bestLine_;
    MoveLine *replyLine_;
    QFrame *phasesBox_;          // at the start, in the place of why and the lines
    // in a review with Maia-3, the move's page or the moves by rating in the place of the sections above, and
    // whether the user chose the latter
    QTabBar *commentTabs_;
    QWidget *byRatingPage_;
    QFrame *loadingBox_;
    QLabel *loading_;
    QFrame *ratingBox_;
    RatingGraph *ratingGraph_;
    QFrame *noteBox_;
    QLabel *note_;
    bool byRatingChosen_ = false;
    std::array<std::array<QLabel *, 4>, 4> phaseCells_;
    // under the phases, the summary's rows: what went well and what to work on, each a caption, up to three tags and
    // a dash for none; the findings the tags to work on show
    std::array<QLabel *, 2> summaryCaptions_;
    std::array<QWidget *, 2> summaryRows_;
    std::array<QLabel *, 2> summaryNone_;
    std::array<QLabel *, 2> summaryMore_;
    std::array<QLabel *, chess::summaryLimit> goodTags_;
    std::array<QPushButton *, chess::summaryLimit> workTags_;
    std::vector<chess::Finding> shownWork_;
    struct Preview {
        bool reply;
        int index;
        QString line;
    };
    std::optional<Preview> preview_;
    bool previewShown_ = false; // the board shows a move under the mouse
    int commentRowHeight_;
    int sectionsHeight_ = 0; // the comment's sections together, under the title and tabs
    int phaseRowHeight_ = 0; // a row of the start's phases
    int commentHeadHeight_;
    QComboBox *color_;
    QComboBox *time_;
    int openingPlies_ = 0; // the moves at the start of the game that Take back does not take back
    QPushButton *start_;

    // the analysis board, and its position editor. Stockfish's lines are asked for each position shown, its
    // start FEN and moves kept to tell when it changes; lines of an earlier one, by id, are dropped.
    bool analysis_ = false;
    bool editing_ = false;
    Stockfish *analysisEngine_ = nullptr; // started when first needed
    int analysisId_ = 0;
    QString analysisRequest_;
    chess::Evaluation analysisLines_;
    int analysisDepth_ = 0;
    qint64 analysisNodes_ = 0; // positions searched for analysisLines_
    // the deepest lines found in this run for each position searched, by its request
    std::map<QString, std::vector<Stockfish::Line>> analysisFound_;
    bool replyLive_ = false;   // the review's reply is liveReplies()'s
    QString analysisError_;
    QPushButton *analysisButton_;
    QGroupBox *analysisBox_;
    QLabel *analysisInfo_;
    // the best lines in a section: each one's evaluation in a chip, then its moves
    QFrame *analysisLinesBox_;
    std::array<QLabel *, 3> analysisScoreLabels_;
    std::array<QLabel *, 3> analysisLineLabels_;
    // with Show threat, Stockfish's line where the side that just moved is to move again, from a program of its own
    // (one thread), asked for each position shown as the lines are; unknown until it comes
    QCheckBox *showThreat_;
    QLabel *analysisThreatLine_;
    Stockfish *analysisThreatEngine_ = nullptr;
    int analysisThreatId_ = 0;
    QString analysisThreatRequest_;
    std::optional<chess::Evaluation> analysisThreat_;
    QPushButton *editPosition_;
    QLineEdit *analysisInput_;
    QPushButton *analysisReview_; // Review game, for an opened game
    QGroupBox *editorBox_;
    QButtonGroup *editPieces_; // by piece
    QComboBox *editSide_;
    std::array<QCheckBox *, 4> castle_; // by castling right: White short, White long, Black short, Black long
    std::array<int, 64> editSquares_{};
    QString editError_;

    // the user's rating against Maia-3. A game counts if it was started with New game, no move was taken back, each
    // side made a move, and Maia-3 played every move of the opponent's at one rating. The rating of the opponent's move
    // asked for, -1 if none; the rating of the opponent's moves played, -1 before the first and 0 if not one. The
    // rating is not shown.
    chess::Rating maiaRating_;
    bool rated_ = false;
    int askedElo_ = -1;
    int ratedElo_ = -1;

    // the puzzles: whether they are shown, the puzzle by its index in puzzleSet() and its moves from its position
    // (the opponent's first), how it is going; the rating (not shown), the puzzles played, the puzzles missed and when
    // each comes back
    bool puzzles_ = false;
    int puzzleIndex_ = -1;
    std::vector<chess::Move> puzzleMoves_;
    bool puzzleFailed_ = false;   // a wrong move was made, or a hint or the solution shown: it counts as not solved
    bool puzzleHinted_ = false;   // a hint was shown
    int puzzleHint_ = 0;          // the hint shown for the user's next move: 1 the piece, 2 the move
    bool puzzleDone_ = false;     // solved, or the solution has been shown to its end
    bool showingSolution_ = false;
    bool lastMoveWrong_ = false;  // the user's last try
    bool puzzleReview_ = false;   // the puzzle was missed before and is due to come back
    bool noneMissed_ = false;     // shown in New, as no other missed puzzle was due in Missed
    bool noneMistake_ = false;    // shown in New, as no other mistake was due in My mistakes
    // the user's mistakes from reviewed games, and the one shown instead of a puzzle
    std::vector<chess::Mistake> mistakes_;
    bool mistakesPlayed_ = false; // whether My mistakes was played, from when the mistakes due count on Puzzles
    std::optional<chess::Mistake> mistake_;
    // why the puzzle's moves are good or bad, by their index, once it is over; the last wrong move and the count of
    // wrong moves, for the explainer's id of the last
    MoveExplainer *explainer_;
    std::map<int, MoveExplainer::Explanation> puzzleNotes_;
    size_t notesMeasured_ = 0; // the notes the Puzzle box's height fits
    std::optional<WrongTry> wrongTry_;
    int wrongTries_ = 0;
    chess::Move wrongMove_{};     // in a puzzle or an opening line, shown until it is taken back
    QTimer *puzzleTimer_;         // until the opponent's next move, or the solution's
    QTimer *wrongTimer_;          // until the wrong move is taken back
    chess::Rating puzzleRating_;
    std::unordered_set<std::string> puzzlesPlayed_; // by id
    std::map<std::string, chess::Review> puzzleReviews_; // by id
    // the names of the openings puzzles come from, by index in puzzleSet().openings()
    std::vector<QString> puzzleTagNames_;
    // lichess's puzzle difficulties: the middles of their ranges of ratings, from the puzzle rating, and how far each
    // range goes to either side
    static constexpr std::array<int, 5> difficultyOffsets{-600, -300, 0, 300, 600};
    static constexpr int difficultySpread = 150;
    QPushButton *puzzlesButton_;
    CornerBadge *puzzlesBadge_;
    InsightsWindow *insights_ = nullptr;
    QString keptPath_;     // the file of the game on the board if it is kept, "" if not
    QString historyError_; // why it could not be kept
    QWidget *puzzleBox_;
    QRadioButton *newPuzzles_;
    QRadioButton *missedPuzzles_;
    QRadioButton *myMistakes_;
    CheckList *puzzleDifficulty_;
    CheckList *puzzleTheme_;
    CheckList *puzzleLength_;
    CheckList *puzzlePhase_;
    QFrame *puzzleFacts_; // the section around puzzleInfo_
    QLabel *puzzleInfo_;
    QPushButton *hint_;
    QPushButton *solution_;
    QPushButton *nextPuzzle_;

    // the opening courses: whether they are shown, the line on the board by its course and its index there (-1 for
    // none) and how it is played; its wrong moves, the hint shown for the user's next move (1 the piece, 2 the move),
    // whether a hint was shown, whether it is done, and whether it is only shown, from previewLine. The lines learned,
    // by course and line name, with when each comes back, none once mastered; kept for the next run.
    bool openings_ = false;
    int lineCourse_ = -1;
    int lineIndex_ = -1;
    Study study_ = Study::Learn;
    int lineWrong_ = 0;
    int lineHint_ = 0;
    bool lineHinted_ = false;
    bool lineDone_ = false;
    bool linePreview_ = false;
    QTimer *lineTimer_; // until the opponent's next move
    std::map<std::pair<std::string, std::string>, std::optional<chess::Review>> lineReviews_;
    // the opening check of the last game played here, and whether it has counted
    std::optional<CourseResult> courseResult_;
    bool courseChecked_ = false;
    QPushButton *studyButton_;
    CornerBadge *studyBadge_;
    QWidget *studyBox_;
    QGroupBox *lineBox_;
    QFrame *lineFacts_; // the section around lineNote_
    QLabel *lineNote_;
    QScrollArea *lineNoteScroll_; // around lineNote_, six lines high
    QPushButton *lineHintButton_;
    QPushButton *lineAgain_;
    QPushButton *linePlayOn_;
    QPushButton *nextLine_;
    QGroupBox *chooseBox_; // the topics and the topic's choices
    QComboBox *topicChoice_;
    QWidget *openingsChooser_;
    QStackedWidget *choosers_; // the openings' chooser and each topic's, as high as the openings'
    CountChoice *courseChoice_;
    QTreeWidget *courseLines_;
    QPushButton *learnLine_;
    QPushButton *practiseLine_;
    QPushButton *mixCourse_;
    QPushButton *mixAll_;
    // the Study mode's topics besides the openings, in the Topic list after them, and the one shown
    std::vector<StudyTopic *> topics_;
    StudyTopic *topic_ = nullptr;
};
