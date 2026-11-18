#pragma once

#include <QObject>
#include <QStringList>
#include <deque>
#include <memory>
#include <vector>

#include "review.h"

class QProcess;

// Stockfish, the strongest chess engine, for reviewing games. It runs as its own program, stockfish (installed
// separately, see the README), spoken to over UCI, the text protocol of chess engines: the best few moves of each
// position, with their scores. Several programs of one thread each evaluate positions side by side, each position
// from a cleared memory, so its result does not depend on which program evaluated it or what it did before.
class Stockfish : public QObject {
    Q_OBJECT

public:
    // a move it considers: the score for the side to move, and the moves it expects (UCI), this one first
    struct Line {
        chess::Score score;
        QStringList moves;
    };
    static constexpr int multiPv = 3;           // moves evaluated per position
    static constexpr int nodes = 2'000'000;     // positions searched per position evaluated
    static constexpr int movesNodes = 300'000;  // positions searched per move scored by evaluateMoves
    // the stockfish program on the PATH, or "" if it is not installed
    static QString program();
    // half the processor's threads, so the game stays responsive
    static int defaultCount();

    // runs up to `count` programs
    explicit Stockfish(int count, QObject *parent = nullptr);
    ~Stockfish() override;

    // Queues the position after `moves` (UCI, e.g. "e2e4") from `fen`, before the queued ones if `first`; starts
    // another program if all are busy and there are fewer than `count`. Its lines come with evaluated, in the order
    // the programs finish.
    void evaluate(int id, const QString &fen, const QStringList &moves, bool first = false);
    // Queues the same for a line for each of `searchMoves` (UCI) instead of the best few, at the back.
    void evaluateMoves(int id, const QString &fen, const QStringList &moves, const QStringList &searchMoves);
    // The queued positions and the ones being evaluated do not come.
    void clear();

signals:
    // best first; empty if it found no move
    void evaluated(int id, const std::vector<Stockfish::Line> &lines);
    // A program could not be started or has ended; the message says why. All programs are stopped and the queue
    // is empty then; the next position starts them again.
    void failed(const QString &message);

private:
    struct Request {
        int id;
        QString fen;
        QStringList moves;
        QStringList searchMoves; // only these, a line each; the best multiPv if empty
    };
    // a running program and the position it evaluates
    struct Engine {
        QProcess *process = nullptr;
        bool searching = false;
        int searchId = 0;          // of the position being evaluated
        int lineCount = multiPv;   // lines it gives, its MultiPV setting
        bool dropped = false;      // its lines are not wanted any more
        std::vector<Line> lines;   // found so far, by multipv number
        QString errors;            // the end of the program's error output
    };
    Engine *start();
    void next();
    void send(Engine &engine, const QString &command);
    void readOutput(Engine &engine);
    void stopped(const QString &message);

    int count_;
    std::vector<std::unique_ptr<Engine>> engines_;
    std::deque<Request> queue_;
};
