#include "engine.h"

#include <algorithm>
#include <cstdlib>

namespace chess {

const std::array<Level, 5> levels = {{
    {"Beginner", {1, 1000, 150, 0}},
    {"Easy", {2, 1000, 60, 0}},
    {"Medium", {4, 1000, 20, 0}},
    {"Hard", {MaxPly, 1000, 0, 0}},
    {"Expert", {MaxPly, 3000, 0, 0}},
}};

namespace {

using Clock = std::chrono::steady_clock;

constexpr int Infinity = 32000;
constexpr int MateBound = MateScore - MaxPly; // scores beyond this are mates

constexpr int pieceValue[7] = {0, 100, 320, 330, 500, 900, 0};
constexpr int phaseWeight[7] = {0, 0, 1, 1, 2, 4, 0};

// Piece-square tables from white's side, a8 first, after Tomasz Michniewski's Simplified Evaluation Function.
constexpr int pst[7][64] = {
    {},
    {// pawn
     0,  0,  0,  0,  0,  0,  0,  0,
     50, 50, 50, 50, 50, 50, 50, 50,
     10, 10, 20, 30, 30, 20, 10, 10,
     5,  5,  10, 25, 25, 10, 5,  5,
     0,  0,  0,  20, 20, 0,  0,  0,
     5,  -5, -10, 0, 0,  -10, -5, 5,
     5,  10, 10, -20, -20, 10, 10, 5,
     0,  0,  0,  0,  0,  0,  0,  0},
    {// knight
     -50, -40, -30, -30, -30, -30, -40, -50,
     -40, -20, 0,   0,   0,   0,   -20, -40,
     -30, 0,   10,  15,  15,  10,  0,   -30,
     -30, 5,   15,  20,  20,  15,  5,   -30,
     -30, 0,   15,  20,  20,  15,  0,   -30,
     -30, 5,   10,  15,  15,  10,  5,   -30,
     -40, -20, 0,   5,   5,   0,   -20, -40,
     -50, -40, -30, -30, -30, -30, -40, -50},
    {// bishop
     -20, -10, -10, -10, -10, -10, -10, -20,
     -10, 0,   0,   0,   0,   0,   0,   -10,
     -10, 0,   5,   10,  10,  5,   0,   -10,
     -10, 5,   5,   10,  10,  5,   5,   -10,
     -10, 0,   10,  10,  10,  10,  0,   -10,
     -10, 10,  10,  10,  10,  10,  10,  -10,
     -10, 5,   0,   0,   0,   0,   5,   -10,
     -20, -10, -10, -10, -10, -10, -10, -20},
    {// rook
     0,  0,  0,  0,  0,  0,  0,  0,
     5,  10, 10, 10, 10, 10, 10, 5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     -5, 0,  0,  0,  0,  0,  0,  -5,
     0,  0,  0,  5,  5,  0,  0,  0},
    {// queen
     -20, -10, -10, -5, -5, -10, -10, -20,
     -10, 0,   0,   0,  0,  0,   0,   -10,
     -10, 0,   5,   5,  5,  5,   0,   -10,
     -5,  0,   5,   5,  5,  5,   0,   -5,
     0,   0,   5,   5,  5,  5,   0,   -5,
     -10, 5,   5,   5,  5,  5,   0,   -10,
     -10, 0,   5,   0,  0,  0,   0,   -10,
     -20, -10, -10, -5, -5, -10, -10, -20},
    {// king, middlegame
     -30, -40, -40, -50, -50, -40, -40, -30,
     -30, -40, -40, -50, -50, -40, -40, -30,
     -30, -40, -40, -50, -50, -40, -40, -30,
     -30, -40, -40, -50, -50, -40, -40, -30,
     -20, -30, -30, -40, -40, -30, -30, -20,
     -10, -20, -20, -20, -20, -20, -20, -10,
     20,  20,  0,   0,   0,   0,   20,  20,
     20,  30,  10,  0,   0,   10,  30,  20},
};

constexpr int kingEndgame[64] = {
    -50, -40, -30, -20, -20, -30, -40, -50,
    -30, -20, -10, 0,   0,   -10, -20, -30,
    -30, -10, 20,  30,  30,  20,  -10, -30,
    -30, -10, 30,  40,  40,  30,  -10, -30,
    -30, -10, 30,  40,  40,  30,  -10, -30,
    -30, -10, 20,  30,  30,  20,  -10, -30,
    -30, -30, 0,   0,   0,   0,   -30, -30,
    -50, -30, -30, -30, -30, -30, -30, -50};

// passed pawn bonus by rank counted from the pawn's own side
constexpr int passedMg[8] = {0, 5, 10, 15, 25, 40, 60, 0};
constexpr int passedEg[8] = {0, 10, 20, 35, 60, 100, 150, 0};

constexpr int dirFile[8] = {0, 0, 1, -1, 1, 1, -1, -1};
constexpr int dirRank[8] = {1, -1, 0, 0, 1, -1, 1, -1};
constexpr int knightFile[8] = {1, 2, 2, 1, -1, -2, -2, -1};
constexpr int knightRank[8] = {2, 1, -1, -2, -2, -1, 1, 2};

bool onBoard(int file, int rank)
{
    return file >= 0 && file < 8 && rank >= 0 && rank < 8;
}

// squares a slider reaches: empty ones and the first enemy piece in each direction
int slideMobility(const Board &b, int sq, Color c, int firstDir, int endDir)
{
    int n = 0;
    for (int d = firstDir; d < endDir; ++d) {
        for (int f = fileOf(sq) + dirFile[d], r = rankOf(sq) + dirRank[d]; onBoard(f, r); f += dirFile[d], r += dirRank[d]) {
            const int p = b.at(makeSquare(f, r));
            if (!p) {
                ++n;
                continue;
            }
            n += colorOf(p) != c;
            break;
        }
    }
    return n;
}

int knightMobility(const Board &b, int sq, Color c)
{
    int n = 0;
    for (int i = 0; i < 8; ++i) {
        const int f = fileOf(sq) + knightFile[i], r = rankOf(sq) + knightRank[i];
        if (!onBoard(f, r))
            continue;
        const int p = b.at(makeSquare(f, r));
        n += !p || colorOf(p) != c;
    }
    return n;
}

bool hasPieces(const Board &b, Color c)
{
    for (int sq = 0; sq < 64; ++sq) {
        const int p = b.at(c == White ? sq : 63 - sq);
        if (p && colorOf(p) == c && typeOf(p) != Pawn && typeOf(p) != King)
            return true;
    }
    return false;
}

uint64_t mix(uint64_t z)
{
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

int toTable(int score, int ply)
{
    return score > MateBound ? score + ply : score < -MateBound ? score - ply : score;
}

int fromTable(int score, int ply)
{
    return score > MateBound ? score - ply : score < -MateBound ? score + ply : score;
}

Move pickNext(MoveList &list, int *scores, int i)
{
    int best = i;
    for (int j = i + 1; j < list.size; ++j)
        if (scores[j] > scores[best])
            best = j;
    std::swap(list.moves[i], list.moves[best]);
    std::swap(scores[i], scores[best]);
    return list.moves[i];
}

} // namespace

int evaluate(const Board &b)
{
    int mg[2] = {}, eg[2] = {}, phase = 0;
    int count[2][7] = {};
    int pawnsOnFile[2][8] = {};
    int lowestPawn[2][8], highestPawn[2][8];
    std::fill(&lowestPawn[0][0], &lowestPawn[0][0] + 16, 8);
    std::fill(&highestPawn[0][0], &highestPawn[0][0] + 16, -1);

    // count pieces and note where the pawns are
    for (int sq = 0; sq < 64; ++sq) {
        const int p = b.at(sq);
        if (!p)
            continue;
        const Color c = colorOf(p);
        ++count[c][typeOf(p)];
        if (typeOf(p) == Pawn) {
            const int f = fileOf(sq), r = rankOf(sq);
            ++pawnsOnFile[c][f];
            lowestPawn[c][f] = std::min(lowestPawn[c][f], r);
            highestPawn[c][f] = std::max(highestPawn[c][f], r);
        }
    }

    // a lone minor piece cannot mate
    const int heavy = count[0][Pawn] + count[1][Pawn] + count[0][Rook] + count[1][Rook] + count[0][Queen] + count[1][Queen];
    const int minors = count[0][Knight] + count[1][Knight] + count[0][Bishop] + count[1][Bishop];
    if (!heavy && minors <= 1)
        return 0;

    // material, piece squares, pawn structure, mobility, open files, pawn shield
    for (int sq = 0; sq < 64; ++sq) {
        const int p = b.at(sq);
        if (!p)
            continue;
        const Color c = colorOf(p);
        const PieceType t = typeOf(p);
        const int f = fileOf(sq), r = rankOf(sq);
        const int relRank = c == White ? r : 7 - r;
        const int index = c == White ? (7 - r) * 8 + f : r * 8 + f;
        mg[c] += pieceValue[t] + pst[t][index];
        eg[c] += pieceValue[t] + (t == King ? kingEndgame[index] : pst[t][index]);
        phase += phaseWeight[t];

        switch (t) {
        case Pawn: {
            bool passed = true;
            for (int ff = std::max(f - 1, 0); ff <= std::min(f + 1, 7); ++ff)
                if (c == White ? highestPawn[Black][ff] > r : lowestPawn[White][ff] < r)
                    passed = false;
            if (passed) {
                mg[c] += passedMg[relRank];
                eg[c] += passedEg[relRank];
            }
            if ((f == 0 || !pawnsOnFile[c][f - 1]) && (f == 7 || !pawnsOnFile[c][f + 1])) {
                mg[c] -= 10;
                eg[c] -= 15;
            }
            break;
        }
        case Knight: {
            const int n = knightMobility(b, sq, c) - 4;
            mg[c] += 4 * n;
            eg[c] += 4 * n;
            break;
        }
        case Bishop: {
            const int n = slideMobility(b, sq, c, 4, 8) - 6;
            mg[c] += 5 * n;
            eg[c] += 5 * n;
            break;
        }
        case Rook: {
            const int n = slideMobility(b, sq, c, 0, 4) - 7;
            mg[c] += 2 * n;
            eg[c] += 4 * n;
            if (!pawnsOnFile[c][f]) {
                const bool open = !pawnsOnFile[opposite(c)][f];
                mg[c] += open ? 20 : 10;
                eg[c] += open ? 10 : 5;
            }
            break;
        }
        case Queen: {
            const int n = slideMobility(b, sq, c, 0, 8) - 14;
            mg[c] += n;
            eg[c] += 2 * n;
            break;
        }
        case King:
            if (relRank == 0) {
                const int dir = c == White ? 1 : -1;
                const int pawn = makePiece(c, Pawn);
                for (int ff = std::max(f - 1, 0); ff <= std::min(f + 1, 7); ++ff) {
                    if (b.at(makeSquare(ff, r + dir)) == pawn)
                        mg[c] += 10;
                    else if (b.at(makeSquare(ff, r + 2 * dir)) == pawn)
                        mg[c] += 5;
                }
            }
            break;
        default:
            break;
        }
    }

    for (Color c : {White, Black}) {
        for (int f = 0; f < 8; ++f) {
            if (pawnsOnFile[c][f] > 1) {
                mg[c] -= 10 * (pawnsOnFile[c][f] - 1);
                eg[c] -= 20 * (pawnsOnFile[c][f] - 1);
            }
        }
        if (count[c][Bishop] >= 2) {
            mg[c] += 30;
            eg[c] += 50;
        }
        // against a bare king, drive it to the edge and bring the own king closer
        const Color them = opposite(c);
        const int theirs = count[them][Pawn] + count[them][Knight] + count[them][Bishop] + count[them][Rook] + count[them][Queen];
        const int ours = 320 * count[c][Knight] + 330 * count[c][Bishop] + 500 * count[c][Rook] + 900 * count[c][Queen];
        if (!theirs && ours >= 500) {
            const int lone = b.kingSquare(them), own = b.kingSquare(c);
            const int edge = std::max(3 - fileOf(lone), fileOf(lone) - 4) + std::max(3 - rankOf(lone), rankOf(lone) - 4);
            const int distance = std::abs(fileOf(lone) - fileOf(own)) + std::abs(rankOf(lone) - rankOf(own));
            eg[c] += 10 * edge + 4 * (14 - distance);
        }
    }

    phase = std::min(phase, 24);
    const int score = ((mg[White] - mg[Black]) * phase + (eg[White] - eg[Black]) * (24 - phase)) / 24;
    return b.sideToMove() == White ? score : -score;
}

Engine::Engine(int tableBits)
    : table_(size_t(1) << tableBits)
    , mask_((uint64_t(1) << tableBits) - 1)
{
    clear();
}

void Engine::clear()
{
    std::fill(table_.begin(), table_.end(), Entry{});
    for (auto &k : killers_)
        k[0] = k[1] = Move{};
    for (auto &row : history_)
        std::fill(std::begin(row), std::end(row), 0);
}

int Engine::evaluateNoisy() const
{
    int score = evaluate(board_);
    if (limits_.noise) {
        const int range = 2 * limits_.noise + 1;
        const int noise = int(mix(board_.key() ^ limits_.seed) % uint64_t(range)) - limits_.noise;
        score += board_.sideToMove() == White ? noise : -noise;
    }
    return score;
}

void Engine::checkTime()
{
    if ((stop_ && stop_->load(std::memory_order_relaxed)) || (limits_.timeMs > 0 && Clock::now() >= deadline_))
        stopped_ = true;
}

void Engine::scoreMoves(MoveList &list, int *scores, Move ttMove, int ply) const
{
    for (int i = 0; i < list.size; ++i) {
        const Move m = list.moves[i];
        int s;
        if (m == ttMove) {
            s = 1'000'000;
        } else if (m.isCapture()) {
            // most valuable victim first, then least valuable attacker
            const int victim = (m.flags & EnPassant) ? Pawn : typeOf(board_.at(m.to));
            s = 100'000 + 100 * victim - typeOf(board_.at(m.from)) + 1000 * m.promotion;
        } else if (m.promotion == Queen) {
            s = 99'000;
        } else if (m.promotion) {
            s = -1'000;
        } else if (m == killers_[ply][0]) {
            s = 90'000;
        } else if (m == killers_[ply][1]) {
            s = 80'000;
        } else {
            s = history_[board_.at(m.from)][m.to];
        }
        scores[i] = s;
    }
}

SearchResult Engine::search(const Board &board, const Limits &limits, const std::atomic<bool> *stop)
{
    const auto start = Clock::now();
    if (limits.noise != lastLimits_.noise || limits.seed != lastLimits_.seed)
        clear();
    lastLimits_ = limits;
    limits_ = limits;
    stop_ = stop;
    stopped_ = false;
    nodes_ = 0;
    deadline_ = start + std::chrono::milliseconds(limits.timeMs);
    board_ = board;
    for (auto &k : killers_)
        k[0] = k[1] = Move{};
    for (auto &row : history_)
        for (int &h : row)
            h /= 8;

    SearchResult result;
    std::vector<Move> moves = board_.legalMoves();
    if (moves.empty())
        return result;
    result.move = moves[0];
    if (moves.size() == 1)
        return result;

    // first iteration order: the remembered best move, then captures
    {
        MoveList list;
        for (Move m : moves)
            list.push(m);
        int scores[256];
        const Entry &e = table_[board_.key() & mask_];
        scoreMoves(list, scores, e.key == board_.key() ? e.move : Move{}, 0);
        for (int i = 0; i < list.size; ++i)
            moves[i] = pickNext(list, scores, i);
    }

    for (int depth = 1; depth <= limits.depth; ++depth) {
        int alpha = -Infinity;
        Move best{};
        int bestScore = -Infinity;
        for (size_t i = 0; i < moves.size(); ++i) {
            board_.makeMove(moves[i]);
            int score;
            if (i == 0) {
                score = -negamax(depth - 1, -Infinity, -alpha, 1, true);
            } else {
                score = -negamax(depth - 1, -alpha - 1, -alpha, 1, true);
                if (score > alpha && !stopped_)
                    score = -negamax(depth - 1, -Infinity, -alpha, 1, true);
            }
            board_.unmakeMove();
            if (stopped_)
                break;
            if (score > bestScore) {
                bestScore = score;
                best = moves[i];
                alpha = std::max(alpha, score);
            }
        }
        // moves of an interrupted iteration were searched completely too, so its best move counts
        if (!best.isNull()) {
            result.move = best;
            result.score = bestScore;
            std::rotate(moves.begin(), std::find(moves.begin(), moves.end(), best),
                        std::find(moves.begin(), moves.end(), best) + 1);
        }
        if (stopped_)
            break;
        result.depth = depth;
        if (std::abs(bestScore) >= MateScore - depth)
            break;
        // the next iteration would most likely not finish in time
        if (limits.timeMs > 0 && Clock::now() - start > std::chrono::milliseconds(limits.timeMs / 2))
            break;
    }
    result.nodes = nodes_;
    return result;
}

int Engine::negamax(int depth, int alpha, int beta, int ply, bool allowNull)
{
    const bool inCheck = board_.inCheck();
    // the fifty-move rule draws, unless the move that reached it mated
    if (board_.halfmoveClock() >= 100)
        return inCheck && board_.legalMoves().empty() ? -MateScore + ply : 0;
    if (inCheck)
        ++depth;
    if (depth <= 0)
        return quiesce(alpha, beta, ply);

    if ((++nodes_ & 2047) == 0)
        checkTime();
    if (stopped_)
        return 0;
    if (board_.repetitions() > 0)
        return 0;
    if (ply >= MaxPly - 1)
        return evaluateNoisy();

    // no line can be better than mating right now, or worse than being mated now
    alpha = std::max(alpha, -MateScore + ply);
    beta = std::min(beta, MateScore - ply - 1);
    if (alpha >= beta)
        return alpha;

    Entry &entry = table_[board_.key() & mask_];
    Move ttMove{};
    if (entry.key == board_.key()) {
        ttMove = entry.move;
        if (entry.depth >= depth) {
            const int s = fromTable(entry.score, ply);
            if (entry.bound == Exact || (entry.bound == Lower && s >= beta) || (entry.bound == Upper && s <= alpha))
                return s;
        }
    }

    // null move: if passing still holds beta, a real move will too
    if (allowNull && !inCheck && depth >= 3 && std::abs(beta) < MateBound && hasPieces(board_, board_.sideToMove())
        && evaluateNoisy() >= beta) {
        board_.makeNullMove();
        const int s = -negamax(depth - 1 - (depth > 6 ? 3 : 2), -beta, -beta + 1, ply + 1, false);
        board_.unmakeNullMove();
        if (stopped_)
            return 0;
        if (s >= beta)
            return beta;
    }

    MoveList list;
    board_.generate(list);
    int scores[256];
    scoreMoves(list, scores, ttMove, ply);

    const int alphaBefore = alpha;
    int bestScore = -Infinity, legal = 0;
    Move best{};
    for (int i = 0; i < list.size; ++i) {
        const Move m = pickNext(list, scores, i);
        if (!board_.makeMove(m))
            continue;
        ++legal;
        const bool quiet = !m.isCapture() && !m.promotion;
        int score;
        if (legal == 1) {
            score = -negamax(depth - 1, -beta, -alpha, ply + 1, true);
        } else {
            // late quiet moves get a shallower null-window search first
            int reduction = 0;
            if (depth >= 3 && legal > 3 && quiet && !inCheck && !board_.inCheck() && m != killers_[ply][0]
                && m != killers_[ply][1])
                reduction = legal > 8 ? 2 : 1;
            score = -negamax(depth - 1 - reduction, -alpha - 1, -alpha, ply + 1, true);
            if (score > alpha && reduction)
                score = -negamax(depth - 1, -alpha - 1, -alpha, ply + 1, true);
            if (score > alpha && score < beta)
                score = -negamax(depth - 1, -beta, -alpha, ply + 1, true);
        }
        board_.unmakeMove();
        if (stopped_)
            return 0;

        if (score > bestScore) {
            bestScore = score;
            best = m;
        }
        alpha = std::max(alpha, score);
        if (alpha >= beta) {
            if (quiet) {
                if (m != killers_[ply][0]) {
                    killers_[ply][1] = killers_[ply][0];
                    killers_[ply][0] = m;
                }
                int &h = history_[board_.at(m.from)][m.to];
                h += depth * depth;
                if (h > 50'000)
                    for (auto &row : history_)
                        for (int &v : row)
                            v /= 2;
            }
            break;
        }
    }

    if (!legal)
        return inCheck ? -MateScore + ply : 0;

    entry.key = board_.key();
    entry.move = best;
    entry.score = int16_t(toTable(bestScore, ply));
    entry.depth = int8_t(depth);
    entry.bound = bestScore >= beta ? Lower : bestScore > alphaBefore ? Exact : Upper;
    return bestScore;
}

int Engine::quiesce(int alpha, int beta, int ply)
{
    if ((++nodes_ & 2047) == 0)
        checkTime();
    if (stopped_)
        return 0;

    const int standPat = evaluateNoisy();
    if (ply >= MaxPly - 1 || standPat >= beta)
        return standPat;
    alpha = std::max(alpha, standPat);

    MoveList list;
    board_.generate(list, true);
    int scores[256];
    scoreMoves(list, scores, Move{}, ply);

    int bestScore = standPat;
    for (int i = 0; i < list.size; ++i) {
        const Move m = pickNext(list, scores, i);
        if (!board_.makeMove(m))
            continue;
        const int score = -quiesce(-beta, -alpha, ply + 1);
        board_.unmakeMove();
        if (stopped_)
            return 0;
        bestScore = std::max(bestScore, score);
        alpha = std::max(alpha, score);
        if (alpha >= beta)
            break;
    }
    return bestScore;
}

} // namespace chess
