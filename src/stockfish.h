#pragma once

#include <QObject>
#include <QStringList>
#include <deque>
#include <map>
#include <optional>
#include <memory>
#include <vector>

#include "review.h"

class QProcess;

// Stockfish, the strongest chess engine, for reviewing games and the analysis board. It runs as its own program,
// stockfish (installed separately, see the README), spoken to over UCI, the text protocol of chess engines: the best
// few moves of each position, with their scores. For a review, several programs of one thread each evaluate
// positions side by side, each position from a cleared memory, so its result does not depend on which program
// evaluated it or what it did before; a position evaluated again in this run comes at once with the lines found
// before. For the analysis board, one program of several threads looks at one position after another, deeper and
// deeper.
class Stockfish : public QObject {
    Q_OBJECT

public:
    // a move it considers: the score for the side to move, the moves it expects (UCI), this one first, how many
    // moves deep it searched and how many positions, 0 where it did not say
    struct Line {
        chess::Score score;
        QStringList moves;
        int depth = 0;
        qint64 nodes = 0;
    };
    static constexpr int multiPv = 3;           // moves evaluated per position
    static constexpr int nodes = 2'000'000;     // positions searched per position evaluated
    static constexpr int movesNodes = 300'000;  // positions searched per move scored by evaluateMoves
    static constexpr int analysisDepth = 24;    // how deep analyse searches
    // the stockfish program beside the game, as the release packages have it, else the one on the PATH, or "" if
    // neither is there
    static QString program();
    // half the processor's threads, so the game stays responsive
    static int defaultCount();
    // the folder of Syzygy endgame tablebases each program is given, ~/.local/share/syzygy, or "" if it does not
    // exist
    static QString tablebases();

    // runs up to `count` programs of `threads` threads each
    explicit Stockfish(int count, QObject *parent = nullptr, int threads = 1);
    ~Stockfish() override;

    // Queues the position after `moves` (UCI, e.g. "e2e4") from `fen`, before the queued ones if `first`; starts
    // another program if all are busy and there are fewer than `count`. Its lines come with evaluated, in the order
    // the programs finish.
    void evaluate(int id, const QString &fen, const QStringList &moves, bool first = false);
    // Queues the same for a line for each of `searchMoves` (UCI) instead of the best few, at the back.
    void evaluateMoves(int id, const QString &fen, const QStringList &moves, const QStringList &searchMoves);
    // Queues the same for the best line only, searched as long as one of evaluateMoves's, at the back.
    void evaluateLine(int id, const QString &fen, const QStringList &moves);
    // Queues the position for the analysis board, at the back: searched to analysisDepth, keeping what the program
    // found in positions before, with the best `lineCount` lines (at most multiPv) coming with evaluated after each
    // depth (the deepest of those read at once) and when the search ends.
    void analyse(int id, const QString &fen, const QStringList &moves, int lineCount);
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
        int analysisLines = 0;   // for analyse, the lines asked for
        bool single = false;     // for evaluateLine
        // what the lines found depend on, for all but analyse
        QString key() const;
    };
    // a running program and the position it evaluates
    struct Engine {
        QProcess *process = nullptr;
        bool searching = false;
        int searchId = 0;          // of the position being evaluated
        int lineCount = multiPv;   // lines it gives, its MultiPV setting
        bool analysis = false;     // the search is analyse's
        bool dropped = false;      // its lines are not wanted any more
        QString key;               // the request's key, empty for analyse
        std::vector<Line> lines;   // found so far, by multipv number
        QString errors;            // the end of the program's error output
    };
    Engine *start();
    // queues the request, or answers it with the lines found for the same request before
    void queue(const Request &request, bool first = false);
    void deliver();
    void next();
    void send(Engine &engine, const QString &command);
    void readOutput(Engine &engine);
    void stopped(const QString &message);

    int count_;
    int threads_;
    std::vector<std::unique_ptr<Engine>> engines_;
    std::deque<Request> queue_;
    // the lines found for each request but analyse's, by key; the answers from them still to come
    std::map<QString, std::vector<Line>> found_;
    std::deque<std::pair<int, std::vector<Line>>> ready_;
};

// the lines with their moves as moves of `board`, each up to its first move that is not possible there; lines whose
// first move is not possible are left out
chess::Evaluation toEvaluation(const chess::Board &board, const std::vector<Stockfish::Line> &lines);
