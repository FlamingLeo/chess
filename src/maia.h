#pragma once

#include <QObject>
#include <QStringList>
#include <map>
#include <optional>

#include "review.h"

class QProcess;

// Maia-3, a neural network that plays the moves people of a chosen rating would play. It runs as its own
// program, spoken to over UCI, the text protocol of chess engines: the copy in the release packages, beside the game,
// or else maia3-uci (installed separately, see the README).
class Maia : public QObject {
    Q_OBJECT

public:
    // the Python of the copy beside the game, else the maia3-uci program on the PATH, or "" if neither is there
    static QString program();

    explicit Maia(QObject *parent = nullptr);
    ~Maia() override;

    // Starts the program, which then loads its model, unless it is running. Moves can be asked for at once.
    void start();
    // the rating of the players whose moves it plays, from the next move on
    void setElo(int elo);
    // Asks for a move in the position after `moves` (in UCI notation, e.g. "e2e4") from `fen`; starts the program
    // if it is not running. The move comes with moveFound.
    void go(const QString &fen, const QStringList &moves);
    // The move asked for does not come.
    void cancel();
    // a move was asked for and has not come
    bool busy() const { return asked_ > dropped_; }
    // started, its model not loaded yet
    bool loading() const { return loading_; }

signals:
    void loaded();
    void moveFound(const QString &move);
    // The program could not be started or has ended; the message says why.
    void failed(const QString &message);

private:
    void send(const QString &command);
    void readOutput();
    void stopped(const QString &message);

    QProcess *process_;
    int elo_ = 1500;
    int asked_ = 0;   // moves asked for that have not come
    int dropped_ = 0; // of these, the ones cancelled
    bool loading_ = false;
    QString errors_; // the end of the program's error output
};

// What Maia-3 makes of a game's moves at each rating of chess::ratingGrid: each side's scores, for the estimated
// ratings, and in each position before a move how likely the likely moves are
struct MaiaScores {
    chess::RatingCurve white, black;
    std::vector<chess::MoveChances> chances;
};

// Scores a game's moves with Maia-3 for the review. It runs maia/review.py (built into the game) on the Python that
// Maia-3 is installed with, once for each game.
class MaiaReview : public QObject {
    Q_OBJECT

public:
    // Maia-3's Python: the bundled one beside the game, else the one beside maia3-uci, or "" if Maia-3 is not there
    static QString python();

    explicit MaiaReview(QObject *parent = nullptr);
    ~MaiaReview() override;

    // Scores the moves (in UCI notation) from `fen` on `threads` processor threads; a game being scored is dropped.
    // The scores come with scored, at once for a game scored before in this run.
    void score(const QString &fen, const QStringList &moves, int threads);
    // The game being scored is dropped.
    void cancel();

signals:
    void scored(const MaiaScores &scores);
    // Maia-3 could not score the game; the message says why.
    void failed(const QString &message);

private:
    void finished(int code, bool crashed);
    void deliver();

    QProcess *process_ = nullptr;
    // the scores of each game scored in this run, by its first position and moves; the game asked for last; its
    // scores from before, still to come
    std::map<QString, MaiaScores> found_;
    QString key_;
    std::optional<MaiaScores> ready_;
};
