#include "mates.h"

#include <algorithm>
#include <array>
#include <bit>
#include <string>
#include <tuple>

using namespace chess;

namespace mates {

namespace {

constexpr uint64_t bit(int sq) { return uint64_t(1) << sq; }

int distance(int a, int b)
{
    return std::max(std::abs(fileOf(a) - fileOf(b)), std::abs(rankOf(a) - rankOf(b)));
}

// king and knight steps, and the squares between two on a line
struct Geometry {
    std::array<uint64_t, 64> king{}, knight{};
    std::array<std::array<uint64_t, 64>, 64> between{};
    std::array<std::array<bool, 64>, 64> straight{}, diagonal{};
    Geometry()
    {
        for (int a = 0; a < 64; ++a)
            for (int b = 0; b < 64; ++b) {
                const int df = fileOf(b) - fileOf(a), dr = rankOf(b) - rankOf(a);
                if (a == b)
                    continue;
                if (std::max(std::abs(df), std::abs(dr)) == 1)
                    king[a] |= bit(b);
                if (std::abs(df * dr) == 2)
                    knight[a] |= bit(b);
                straight[a][b] = df == 0 || dr == 0;
                diagonal[a][b] = std::abs(df) == std::abs(dr);
                if (straight[a][b] || diagonal[a][b]) {
                    const int sf = (df > 0) - (df < 0), sr = (dr > 0) - (dr < 0);
                    for (int f = fileOf(a) + sf, r = rankOf(a) + sr; f != fileOf(b) || r != rankOf(b); f += sf, r += sr)
                        between[a][b] |= bit(makeSquare(f, r));
                }
            }
    }
};

const Geometry &geometry()
{
    static const Geometry g;
    return g;
}

// whether a piece of `type` on `from` attacks `to`, with the pieces `occupied` in the way
bool attacks(int type, int from, int to, uint64_t occupied)
{
    const Geometry &g = geometry();
    switch (type) {
    case Knight:
        return g.knight[from] & bit(to);
    case Bishop:
        return g.diagonal[from][to] && !(g.between[from][to] & occupied);
    case Rook:
        return g.straight[from][to] && !(g.between[from][to] & occupied);
    case Queen:
        return (g.straight[from][to] || g.diagonal[from][to]) && !(g.between[from][to] & occupied);
    case King:
        return g.king[from] & bit(to);
    }
    return false;
}

const std::array<std::pair<int, int>, 8> directions = {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};

std::vector<int> piecesOf(Material material)
{
    switch (material) {
    case Material::Queen:
        return {Queen};
    case Material::Rook:
        return {Rook};
    case Material::TwoRooks:
        return {Rook, Rook};
    case Material::TwoBishops:
        return {Bishop, Bishop};
    case Material::BishopKnight:
        return {Bishop, Knight};
    }
    return {};
}

// In an index, the white king's square is the lowest six bits, Black's king's the next six, then White's other
// pieces in the order of piecesOf().
constexpr int kingSlot = 0, blackSlot = 1;

int squareIn(uint32_t index, int slot)
{
    return int(index >> (6 * slot)) & 63;
}

uint32_t withSquare(uint32_t index, int slot, int sq)
{
    return (index & ~(uint32_t(63) << (6 * slot))) | uint32_t(sq) << (6 * slot);
}

// Black's king, `bishop` the bishop's square or -1
Place place(int king, int bishop)
{
    for (int corner : {0, 7, 56, 63})
        if (distance(king, corner) <= 1) {
            if (bishop < 0)
                return Place::Corner;
            const bool lightCorner = (fileOf(corner) + rankOf(corner)) % 2 == 1;
            const bool lightBishop = (fileOf(bishop) + rankOf(bishop)) % 2 == 1;
            return lightCorner == lightBishop ? Place::RightCorner : Place::WrongCorner;
        }
    const int f = fileOf(king), r = rankOf(king);
    return f == 0 || f == 7 || r == 0 || r == 7 ? Place::Edge : Place::Middle;
}

} // namespace

std::optional<Material> materialOf(const Board &board)
{
    int queens = 0, rooks = 0, bishops = 0, knights = 0;
    for (int sq = 0; sq < 64; ++sq) {
        const int piece = board.at(sq);
        if (!piece || typeOf(piece) == King)
            continue;
        if (colorOf(piece) == Black)
            return std::nullopt;
        switch (typeOf(piece)) {
        case Queen:
            ++queens;
            break;
        case Rook:
            ++rooks;
            break;
        case Bishop:
            ++bishops;
            break;
        case Knight:
            ++knights;
            break;
        default:
            return std::nullopt;
        }
    }
    const std::array<int, 4> count{queens, rooks, bishops, knights};
    if (count == std::array<int, 4>{1, 0, 0, 0})
        return Material::Queen;
    if (count == std::array<int, 4>{0, 1, 0, 0})
        return Material::Rook;
    if (count == std::array<int, 4>{0, 2, 0, 0})
        return Material::TwoRooks;
    if (count == std::array<int, 4>{0, 0, 2, 0})
        return Material::TwoBishops;
    if (count == std::array<int, 4>{0, 0, 1, 1})
        return Material::BishopKnight;
    return std::nullopt;
}

Place placeOf(const Board &board)
{
    int bishop = -1;
    if (materialOf(board) == Material::BishopKnight)
        for (int sq = 0; sq < 64; ++sq)
            if (board.at(sq) == makePiece(White, Bishop))
                bishop = sq;
    return place(board.kingSquare(Black), bishop);
}

Table::Table(Material material, const std::atomic<bool> *stop)
    : material_(material), pieces_(piecesOf(material))
{
    const int slots = 2 + int(pieces_.size());
    const uint32_t size = uint32_t(1) << (6 * slots);
    white_.assign(size, -1);
    black_.assign(size, 255);
    const Geometry &g = geometry();
    // the type of each slot's piece
    std::vector<int> types{King, King};
    types.insert(types.end(), pieces_.begin(), pieces_.end());

    // White's pieces of a position, Black's king left out, and whether that king is attacked there
    const auto whiteSquares = [&](uint32_t index) {
        uint64_t occupied = bit(squareIn(index, kingSlot));
        for (int slot = 2; slot < slots; ++slot)
            occupied |= bit(squareIn(index, slot));
        return occupied;
    };
    const auto attacked = [&](uint32_t index, int target, uint64_t occupied, int skip) {
        for (int slot = 2; slot < slots; ++slot)
            if (slot != skip && attacks(types[size_t(slot)], squareIn(index, slot), target, occupied))
                return true;
        return false;
    };

    // Black to move: mated, or how many moves Black has, none of them taking a piece
    std::vector<uint32_t> lost;
    for (uint32_t index = 0; index < size; ++index) {
        if (stop && index % 65536 == 0 && *stop)
            return;
        const int wk = squareIn(index, kingSlot), bk = squareIn(index, blackSlot);
        uint64_t all = bit(wk) | bit(bk);
        bool distinct = !(g.king[wk] & bit(bk)) && wk != bk;
        for (int slot = 2; slot < slots && distinct; ++slot) {
            const uint64_t b = bit(squareIn(index, slot));
            distinct = !(all & b);
            all |= b;
        }
        if (!distinct)
            continue;
        const uint64_t occupied = whiteSquares(index);
        int moves = 0;
        bool escapes = false;
        for (uint64_t targets = g.king[bk]; targets && !escapes; targets &= targets - 1) {
            const int to = std::countr_zero(targets);
            if (g.king[wk] & bit(to) || to == wk)
                continue;
            int taken = -1;
            for (int slot = 2; slot < slots; ++slot)
                if (squareIn(index, slot) == to)
                    taken = slot;
            if (attacked(index, to, occupied, taken))
                continue;
            if (taken >= 0)
                escapes = true;
            else
                ++moves;
        }
        if (escapes)
            continue;
        if (moves > 0)
            black_[index] = uint8_t(128 + moves);
        else if (attacked(index, bk, occupied, -1)) {
            black_[index] = 0;
            lost.push_back(index);
        }
    }

    // Backwards from Black's positions lost in n moves: White's moves into them win in n + 1, and Black's positions
    // whose moves all lead to such wins are lost in n + 1.
    for (int n = 0; !lost.empty() && !(stop && *stop); ++n) {
        std::vector<uint32_t> won;
        for (uint32_t index : lost) {
            const int bk = squareIn(index, blackSlot);
            uint64_t all = whiteSquares(index) | bit(bk);
            for (int slot = 0; slot < slots; ++slot) {
                if (slot == blackSlot)
                    continue;
                const int type = types[size_t(slot)], to = squareIn(index, slot);
                // the squares the piece can have come from
                std::vector<int> froms;
                if (type == King || type == Knight) {
                    for (uint64_t from = (type == King ? g.king[to] : g.knight[to]) & ~all; from; from &= from - 1)
                        froms.push_back(std::countr_zero(from));
                } else {
                    for (auto [df, dr] : directions) {
                        if ((df != 0 && dr != 0) ? type == Rook : type == Bishop)
                            continue;
                        for (int f = fileOf(to) + df, r = rankOf(to) + dr; f >= 0 && f < 8 && r >= 0 && r < 8; f += df, r += dr) {
                            const int sq = makeSquare(f, r);
                            if (all & bit(sq))
                                break;
                            froms.push_back(sq);
                        }
                    }
                }
                for (int from : froms) {
                    if (type == King && g.king[from] & bit(bk))
                        continue;
                    const uint32_t before = withSquare(index, slot, from);
                    if (white_[before] >= 0 || attacked(before, bk, whiteSquares(before), -1))
                        continue;
                    white_[before] = int8_t(n + 1);
                    won.push_back(before);
                }
            }
        }
        lost.clear();
        for (uint32_t index : won) {
            const int wk = squareIn(index, kingSlot), bk = squareIn(index, blackSlot);
            const uint64_t occupied = whiteSquares(index);
            for (uint64_t from = g.king[bk] & ~occupied & ~g.king[wk]; from; from &= from - 1) {
                const uint32_t before = withSquare(index, blackSlot, std::countr_zero(from));
                uint8_t &value = black_[before];
                if (value > 128 && value != 255 && --value == 128) {
                    value = uint8_t(n + 1);
                    lost.push_back(before);
                }
            }
        }
    }
}

uint32_t Table::index(const Board &board) const
{
    uint32_t index = uint32_t(board.kingSquare(White)) | uint32_t(board.kingSquare(Black)) << 6;
    std::vector<bool> used(64);
    for (size_t slot = 0; slot < pieces_.size(); ++slot)
        for (int sq = 0; sq < 64; ++sq)
            if (!used[size_t(sq)] && board.at(sq) == makePiece(White, PieceType(pieces_[slot]))) {
                used[size_t(sq)] = true;
                index |= uint32_t(sq) << (6 * (slot + 2));
                break;
            }
    return index;
}

int Table::movesToMate(const Board &board) const
{
    if (materialOf(board) != material_)
        return -1;
    const uint32_t i = index(board);
    if (board.sideToMove() == White)
        return white_[i];
    return black_[i] < 128 ? black_[i] : -1;
}

int Table::longest() const
{
    return *std::max_element(white_.begin(), white_.end());
}

Board Table::position(uint32_t index) const
{
    std::array<char, 64> pieces{};
    pieces[size_t(squareIn(index, kingSlot))] = 'K';
    pieces[size_t(squareIn(index, blackSlot))] = 'k';
    for (size_t slot = 0; slot < pieces_.size(); ++slot)
        pieces[size_t(squareIn(index, int(slot) + 2))] = " PNBRQ"[pieces_[slot]];
    std::string fen;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const char c = pieces[size_t(makeSquare(file, rank))];
            if (!c) {
                ++empty;
                continue;
            }
            if (empty)
                fen += char('0' + empty);
            empty = 0;
            fen += c;
        }
        if (empty)
            fen += char('0' + empty);
        if (rank)
            fen += '/';
    }
    Board board;
    board.setFen(fen + " w - - 0 1");
    return board;
}

std::optional<Board> Table::randomPosition(int minMoves, int maxMoves, Place where, std::mt19937 &random) const
{
    // the bishop's slot, for the corners of the bishop and knight
    const int bishopSlot = material_ == Material::BishopKnight ? 2 : -1;
    std::vector<uint32_t> found;
    for (uint32_t index = 0; index < white_.size(); ++index)
        if (white_[index] >= minMoves && white_[index] <= maxMoves &&
            place(squareIn(index, blackSlot), bishopSlot < 0 ? -1 : squareIn(index, bishopSlot)) == where)
            found.push_back(index);
    if (found.empty())
        return std::nullopt;
    return position(found[std::uniform_int_distribution<size_t>(0, found.size() - 1)(random)]);
}

std::optional<Board> Table::practicePosition(const Board &start, std::mt19937 &random) const
{
    const int moves = movesToMate(start);
    if (moves < 0)
        return std::nullopt;
    return randomPosition(std::max(1, moves - 2), moves, placeOf(start), random);
}

uint64_t box(const Board &board)
{
    const int king = board.kingSquare(Black);
    uint64_t occupied = 0;
    for (int sq = 0; sq < 64; ++sq)
        if (board.at(sq) && sq != king)
            occupied |= bit(sq);
    uint64_t walls = occupied;
    for (int from = 0; from < 64; ++from) {
        const int piece = board.at(from);
        if (!piece || colorOf(piece) != White)
            continue;
        for (int to = 0; to < 64; ++to)
            if (to != from && attacks(typeOf(piece), from, to, occupied))
                walls |= bit(to);
    }
    uint64_t reached = bit(king), frontier = reached;
    while (frontier) {
        uint64_t next = 0;
        for (uint64_t f = frontier; f; f &= f - 1)
            next |= geometry().king[std::countr_zero(f)];
        frontier = next & ~walls & ~reached;
        reached |= frontier;
    }
    return reached;
}

Move bestDefence(const Table &table, Board &board)
{
    Move best{};
    int bestMoves = -2, bestDistance = 99;
    for (Move m : board.legalMoves()) {
        board.makeMove(m);
        const int left = table.movesToMate(board);
        board.unmakeMove();
        const int moves = left < 0 ? 1000 : left;
        const int fromMiddle = std::max(std::abs(2 * fileOf(m.to) - 7), std::abs(2 * rankOf(m.to) - 7));
        if (moves > bestMoves || (moves == bestMoves && fromMiddle < bestDistance)) {
            best = m;
            bestMoves = moves;
            bestDistance = fromMiddle;
        }
    }
    return best;
}

bool usesBox(Material material)
{
    return material != Material::BishopKnight;
}

namespace {

// White's winning moves with the moves to mate and the box after each
struct Win {
    Move move;
    int left, box;
};

std::vector<Win> wins(const Table &table, Board &board)
{
    std::vector<Win> out;
    for (Move m : board.legalMoves()) {
        board.makeMove(m);
        const int left = table.movesToMate(board);
        if (left >= 0)
            out.push_back({m, left, std::popcount(box(board))});
        board.unmakeMove();
    }
    return out;
}

Move best(const std::vector<Win> &moves, int boxBefore, bool boxed)
{
    const Win *found = nullptr;
    // the fastest first, then one keeping the box, then the smallest box
    const auto key = [&](const Win &w) { return std::tuple(w.left, boxed && w.box > boxBefore, w.box); };
    for (const Win &w : moves)
        if (!found || key(w) < key(*found))
            found = &w;
    return found ? found->move : Move{};
}

} // namespace

Move bestMove(const Table &table, Board &board)
{
    return best(wins(table, board), std::popcount(box(board)), usesBox(table.material()));
}

Verdict judge(const Table &table, Board &board, Move move)
{
    Verdict verdict;
    const std::vector<Win> moves = wins(table, board);
    const int boxBefore = std::popcount(box(board));
    const bool boxed = usesBox(table.material());
    verdict.best = best(moves, boxBefore, boxed);
    for (const Win &w : moves)
        if (verdict.fastest < 0 || w.left < verdict.fastest)
            verdict.fastest = w.left;
    bool canKeep = false;
    for (const Win &w : moves)
        canKeep = canKeep || (w.left == verdict.fastest && w.box <= boxBefore);
    for (const Win &w : moves)
        if (w.move == move) {
            verdict.movesLeft = w.left;
            verdict.escapes = boxed && canKeep && w.box > boxBefore;
            verdict.slow = w.left >= verdict.fastest + 2;
        }
    return verdict;
}

} // namespace mates
