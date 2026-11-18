#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <vector>

#include "board.h"

namespace chess {

constexpr int MateScore = 31000; // score of a mate on the board; a mate in n plies scores MateScore - n
constexpr int MaxPly = 128;

struct Limits {
    int depth = MaxPly; // maximum search depth in plies
    int timeMs = 0;     // 0 means no time limit
    int noise = 0;      // up to this many centipawns of random error per position, for weaker play
    uint64_t seed = 0;  // varies the noise between games
};

struct Level {
    const char *name;
    Limits limits;
};

extern const std::array<Level, 5> levels;

struct SearchResult {
    Move move{};    // null if the side to move has no legal move
    int score = 0;  // centipawns for the side to move
    int depth = 0;  // last depth searched completely
    uint64_t nodes = 0;
};

// Static evaluation in centipawns for the side to move.
int evaluate(const Board &board);

// Alpha-beta search with iterative deepening, quiescence search and a transposition table.
// One search at a time per engine; stop it from another thread through the flag passed to search().
class Engine {
public:
    explicit Engine(int tableBits = 20);

    SearchResult search(const Board &board, const Limits &limits, const std::atomic<bool> *stop = nullptr);
    void clear();

private:
    enum Bound : uint8_t { Exact, Lower, Upper };
    struct Entry {
        uint64_t key;
        Move move;
        int16_t score;
        int8_t depth;
        uint8_t bound;
    };

    int negamax(int depth, int alpha, int beta, int ply, bool allowNull);
    int quiesce(int alpha, int beta, int ply);
    int evaluateNoisy() const;
    void scoreMoves(MoveList &list, int *scores, Move ttMove, int ply) const;
    void checkTime();

    Board board_;
    std::vector<Entry> table_;
    uint64_t mask_;
    Move killers_[MaxPly][2]{};
    int history_[16][64]{};
    Limits limits_;
    Limits lastLimits_;
    const std::atomic<bool> *stop_ = nullptr;
    bool stopped_ = false;
    uint64_t nodes_ = 0;
    std::chrono::steady_clock::time_point deadline_;
};

} // namespace chess
