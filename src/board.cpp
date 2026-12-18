#include "board.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace chess {

namespace {

uint64_t splitmix(uint64_t &state)
{
    uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

// Directions 0 to 3 are straight (rook), 4 to 7 diagonal (bishop).
constexpr int dirFile[8] = {0, 0, 1, -1, 1, 1, -1, -1};
constexpr int dirRank[8] = {1, -1, 0, 0, 1, -1, 1, -1};
constexpr int knightFile[8] = {1, 2, 2, 1, -1, -2, -2, -1};
constexpr int knightRank[8] = {2, 1, -1, -2, -2, -1, 1, 2};

struct Tables {
    uint64_t piece[16][64];
    uint64_t side;
    uint64_t castling[16];
    uint64_t ep[8];
    int8_t knight[64][9]; // target squares, ended by -1
    int8_t king[64][9];
    int8_t ray[64][8][8]; // squares in each direction, nearest first, ended by -1
    int castlingMask[64]; // rights kept when a piece moves from or to the square

    Tables()
    {
        uint64_t seed = 0x5eed;
        for (auto &row : piece)
            for (uint64_t &k : row)
                k = splitmix(seed);
        side = splitmix(seed);
        for (uint64_t &k : castling)
            k = splitmix(seed);
        for (uint64_t &k : ep)
            k = splitmix(seed);

        for (int sq = 0; sq < 64; ++sq) {
            const int f = fileOf(sq), r = rankOf(sq);
            int n = 0, k = 0;
            for (int i = 0; i < 8; ++i) {
                const int kf = f + knightFile[i], kr = r + knightRank[i];
                if (kf >= 0 && kf < 8 && kr >= 0 && kr < 8)
                    knight[sq][n++] = int8_t(makeSquare(kf, kr));
                const int gf = f + dirFile[i], gr = r + dirRank[i];
                if (gf >= 0 && gf < 8 && gr >= 0 && gr < 8)
                    king[sq][k++] = int8_t(makeSquare(gf, gr));
            }
            knight[sq][n] = -1;
            king[sq][k] = -1;
            for (int d = 0; d < 8; ++d) {
                int len = 0;
                for (int rf = f + dirFile[d], rr = r + dirRank[d]; rf >= 0 && rf < 8 && rr >= 0 && rr < 8;
                     rf += dirFile[d], rr += dirRank[d])
                    ray[sq][d][len++] = int8_t(makeSquare(rf, rr));
                ray[sq][d][len] = -1;
            }
            castlingMask[sq] = 15;
        }
        castlingMask[0] = 15 & ~WhiteLong;
        castlingMask[7] = 15 & ~WhiteShort;
        castlingMask[4] = 15 & ~(WhiteShort | WhiteLong);
        castlingMask[56] = 15 & ~BlackLong;
        castlingMask[63] = 15 & ~BlackShort;
        castlingMask[60] = 15 & ~(BlackShort | BlackLong);
    }
};

const Tables tables;

constexpr char pieceLetters[] = " PNBRQK";

} // namespace

std::string squareName(int sq)
{
    return {char('a' + fileOf(sq)), char('1' + rankOf(sq))};
}

bool possibleMaterial(const std::array<int, 64> &squares)
{
    int count[2][7] = {};
    for (int p : squares)
        if (p)
            ++count[colorOf(p)][typeOf(p)];
    for (const int *n : count) {
        const int promoted = std::max(0, n[Queen] - 1) + std::max(0, n[Rook] - 2) + std::max(0, n[Bishop] - 2)
            + std::max(0, n[Knight] - 2);
        if (n[Pawn] + promoted > 8)
            return false;
    }
    return true;
}

std::string uciName(Move m)
{
    std::string s = squareName(m.from) + squareName(m.to);
    if (m.promotion)
        s += " pnbrqk"[m.promotion];
    return s;
}

Board::Board()
{
    setFen(startFen);
}

bool Board::setFen(const std::string &fen)
{
    std::istringstream in(fen);
    std::vector<std::string> field;
    for (std::string token; in >> token;)
        field.push_back(token);
    if (field.size() < 4 || field.size() > 6)
        return false;

    // piece placement, rank 8 first
    std::array<int8_t, 64> squares{};
    int rank = 7, file = 0;
    for (char c : field[0]) {
        if (c == '/') {
            if (file != 8 || rank == 0)
                return false;
            --rank;
            file = 0;
        } else if (c >= '1' && c <= '8') {
            file += c - '0';
            if (file > 8)
                return false;
        } else {
            static const char letters[] = "PNBRQKpnbrqk";
            const char *p = std::strchr(letters, c);
            if (!p || !c || file > 7)
                return false;
            const int index = int(p - letters);
            squares[makeSquare(file++, rank)] = int8_t(makePiece(index < 6 ? White : Black, PieceType(index % 6 + 1)));
        }
    }
    if (rank != 0 || file != 8)
        return false;

    int kingCount[2] = {}, kings[2] = {};
    for (int sq = 0; sq < 64; ++sq) {
        const int p = squares[sq];
        if (typeOf(p) == King) {
            ++kingCount[colorOf(p)];
            kings[colorOf(p)] = sq;
        }
        if (typeOf(p) == Pawn && (rankOf(sq) == 0 || rankOf(sq) == 7))
            return false;
    }
    if (kingCount[White] != 1 || kingCount[Black] != 1)
        return false;

    std::array<int, 64> pieces;
    std::copy(squares.begin(), squares.end(), pieces.begin());
    if (!possibleMaterial(pieces))
        return false;

    Color side;
    if (field[1] == "w")
        side = White;
    else if (field[1] == "b")
        side = Black;
    else
        return false;

    int castling = 0;
    if (field[2] != "-") {
        static const char rights[] = "KQkq";
        for (char c : field[2]) {
            const char *p = std::strchr(rights, c);
            if (!p || !c)
                return false;
            castling |= 1 << (p - rights);
        }
    }
    // drop rights whose king or rook is not on its starting square
    if (squares[4] != makePiece(White, King))
        castling &= ~(WhiteShort | WhiteLong);
    if (squares[7] != makePiece(White, Rook))
        castling &= ~WhiteShort;
    if (squares[0] != makePiece(White, Rook))
        castling &= ~WhiteLong;
    if (squares[60] != makePiece(Black, King))
        castling &= ~(BlackShort | BlackLong);
    if (squares[63] != makePiece(Black, Rook))
        castling &= ~BlackShort;
    if (squares[56] != makePiece(Black, Rook))
        castling &= ~BlackLong;

    int ep = -1;
    if (field[3] != "-") {
        const std::string &s = field[3];
        if (s.size() != 2 || s[0] < 'a' || s[0] > 'h' || s[1] != (side == White ? '6' : '3'))
            return false;
        ep = makeSquare(s[0] - 'a', s[1] - '1');
    }

    int counters[2] = {0, 1};
    for (size_t i = 4; i < field.size(); ++i) {
        const std::string &s = field[i];
        int &value = counters[i - 4];
        auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
        if (error != std::errc() || end != s.data() + s.size() || value < (i == 4 ? 0 : 1))
            return false;
    }

    const Board previous = *this;
    squares_ = squares;
    side_ = side;
    castling_ = castling;
    halfmove_ = counters[0];
    fullmove_ = counters[1];
    kings_ = {kings[White], kings[Black]};
    history_.clear();

    // keep the en passant square only if the pushed pawn is there and an enemy pawn can capture it
    ep_ = -1;
    if (ep >= 0) {
        const int pushed = side == White ? ep - 8 : ep + 8;
        if (!squares_[ep] && squares_[pushed] == makePiece(opposite(side), Pawn) && canTakeEnPassant(ep, side))
            ep_ = ep;
    }

    // the side that just moved cannot be in check
    if (attacked(kings_[opposite(side_)], side_)) {
        *this = previous;
        return false;
    }
    key_ = computeKey();
    return true;
}

std::string Board::fen() const
{
    std::string s;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const int p = squares_[makeSquare(file, rank)];
            if (!p) {
                ++empty;
                continue;
            }
            if (empty)
                s += char('0' + empty);
            empty = 0;
            const char c = pieceLetters[typeOf(p)];
            s += colorOf(p) == White ? c : char(c - 'A' + 'a');
        }
        if (empty)
            s += char('0' + empty);
        if (rank > 0)
            s += '/';
    }
    s += side_ == White ? " w " : " b ";
    if (!castling_)
        s += '-';
    for (int i = 0; i < 4; ++i)
        if (castling_ & (1 << i))
            s += "KQkq"[i];
    s += ' ';
    s += ep_ >= 0 ? squareName(ep_) : "-";
    s += ' ' + std::to_string(halfmove_) + ' ' + std::to_string(fullmove_);
    return s;
}

uint64_t Board::computeKey() const
{
    uint64_t k = tables.castling[castling_];
    for (int sq = 0; sq < 64; ++sq)
        if (squares_[sq])
            k ^= tables.piece[squares_[sq]][sq];
    if (side_ == Black)
        k ^= tables.side;
    if (ep_ >= 0)
        k ^= tables.ep[fileOf(ep_)];
    return k;
}

void Board::generate(MoveList &list, bool tacticalOnly) const
{
    for (int from = 0; from < 64; ++from) {
        const int p = squares_[from];
        if (!p || colorOf(p) != side_)
            continue;
        switch (typeOf(p)) {
        case Pawn:
            pawnMoves(list, from, tacticalOnly);
            break;
        case Knight:
            stepMoves(list, from, tables.knight[from], tacticalOnly);
            break;
        case Bishop:
            slideMoves(list, from, 4, 8, tacticalOnly);
            break;
        case Rook:
            slideMoves(list, from, 0, 4, tacticalOnly);
            break;
        case Queen:
            slideMoves(list, from, 0, 8, tacticalOnly);
            break;
        case King:
            stepMoves(list, from, tables.king[from], tacticalOnly);
            if (!tacticalOnly)
                castlingMoves(list);
            break;
        default:
            break;
        }
    }
}

void Board::pawnMoves(MoveList &list, int from, bool tacticalOnly) const
{
    const int dir = side_ == White ? 8 : -8;
    const int startRank = side_ == White ? 1 : 6;
    const int lastRank = side_ == White ? 7 : 0;
    auto add = [&](int to, int flags) {
        if (rankOf(to) != lastRank) {
            list.push(Move(from, to, NoPiece, flags));
            return;
        }
        list.push(Move(from, to, Queen, flags));
        if (!tacticalOnly)
            for (PieceType t : {Rook, Bishop, Knight})
                list.push(Move(from, to, t, flags));
    };

    const int to = from + dir;
    if (!squares_[to]) {
        if (!tacticalOnly || rankOf(to) == lastRank)
            add(to, 0);
        if (!tacticalOnly && rankOf(from) == startRank && !squares_[to + dir])
            list.push(Move(from, to + dir, NoPiece, DoublePush));
    }
    for (int side : {-1, 1}) {
        const int f = fileOf(from) + side;
        if (f < 0 || f > 7)
            continue;
        const int target = to + side;
        if (squares_[target] && colorOf(squares_[target]) != side_)
            add(target, Capture);
        else if (target == ep_)
            list.push(Move(from, target, NoPiece, EnPassant));
    }
}

void Board::stepMoves(MoveList &list, int from, const int8_t *targets, bool tacticalOnly) const
{
    for (; *targets >= 0; ++targets) {
        const int q = squares_[*targets];
        if (!q) {
            if (!tacticalOnly)
                list.push(Move(from, *targets));
        } else if (colorOf(q) != side_) {
            list.push(Move(from, *targets, NoPiece, Capture));
        }
    }
}

void Board::slideMoves(MoveList &list, int from, int firstDir, int endDir, bool tacticalOnly) const
{
    for (int d = firstDir; d < endDir; ++d) {
        for (const int8_t *t = tables.ray[from][d]; *t >= 0; ++t) {
            const int q = squares_[*t];
            if (!q) {
                if (!tacticalOnly)
                    list.push(Move(from, *t));
                continue;
            }
            if (colorOf(q) != side_)
                list.push(Move(from, *t, NoPiece, Capture));
            break;
        }
    }
}

void Board::castlingMoves(MoveList &list) const
{
    const Color them = opposite(side_);
    const int king = side_ == White ? 4 : 60;
    const int shortRight = side_ == White ? WhiteShort : BlackShort;
    const int longRight = side_ == White ? WhiteLong : BlackLong;
    // the king may not castle out of or through check; the destination is checked like any move
    if ((castling_ & shortRight) && !squares_[king + 1] && !squares_[king + 2] && !attacked(king, them)
        && !attacked(king + 1, them))
        list.push(Move(king, king + 2, NoPiece, Castling));
    if ((castling_ & longRight) && !squares_[king - 1] && !squares_[king - 2] && !squares_[king - 3]
        && !attacked(king, them) && !attacked(king - 1, them))
        list.push(Move(king, king - 2, NoPiece, Castling));
}

std::vector<Move> Board::premoves(Color side, const std::vector<Move> &queued) const
{
    size_t made;
    uint64_t passed;
    const Board after = afterPremoves(side, queued, made, passed);
    if (made < queued.size())
        return {};
    return after.premoveTargets(side, passed, int(queued.size()) + (side != side_));
}

std::array<int, 64> Board::premovedSquares(Color side, const std::vector<Move> &queued) const
{
    size_t made;
    uint64_t passed;
    const Board after = afterPremoves(side, queued, made, passed);
    std::array<int, 64> squares;
    std::copy(after.squares_.begin(), after.squares_.end(), squares.begin());
    return squares;
}

int Board::possiblePremoves(Color side, const std::vector<Move> &queued) const
{
    std::vector<Move> before;
    for (Move m : queued) {
        if (before.empty() && side == side_) {
            Board now = *this;
            if (!now.makePremove(m))
                break;
        } else {
            const std::vector<Move> targets = premoves(side, before);
            if (std::find(targets.begin(), targets.end(), m) == targets.end())
                break;
        }
        before.push_back(m);
    }
    return int(before.size());
}

Board Board::afterPremoves(Color side, const std::vector<Move> &queued, size_t &made, uint64_t &passed) const
{
    Board after = *this;
    passed = after.passedPawns(side);
    for (made = 0; made < queued.size(); ++made) {
        // a first one while `side` is to move as its move, the others placed
        if (after.side_ == side) {
            if (!after.makePremove(queued[made]))
                break;
            passed = after.passedPawns(side);
        } else if (!after.placePremove(side, queued[made], passed)) {
            break;
        }
    }
    return after;
}

uint64_t Board::passedPawns(Color side) const
{
    return side != side_ && ep_ >= 0 ? uint64_t(1) << (side == White ? ep_ + 8 : ep_ - 8) : 0;
}

bool Board::makePremove(Move premove)
{
    for (Move m : legalMoves())
        if (m.from == premove.from && m.to == premove.to && (m.promotion == NoPiece || m.promotion == Queen))
            return makeMove(m);
    return false;
}

bool Board::placePremove(Color side, Move m, uint64_t &passed)
{
    const int piece = squares_[m.from];
    if (!piece || colorOf(piece) != side)
        return false;
    squares_[m.from] = 0;
    squares_[m.to] = int8_t(m.promotion ? makePiece(side, PieceType(m.promotion)) : piece);
    passed &= ~(uint64_t(1) << m.from | uint64_t(1) << m.to);
    if (typeOf(piece) == Pawn && std::abs(m.to - m.from) == 16)
        passed |= uint64_t(1) << m.to;
    // a castling king takes its rook along
    if (typeOf(piece) == King) {
        kings_[side] = m.to;
        const int home = side == White ? 4 : 60, rookFrom = m.to > m.from ? home + 3 : home - 4;
        if (m.from == home && std::abs(m.to - m.from) == 2 && squares_[rookFrom] == makePiece(side, Rook)) {
            squares_[rookFrom] = 0;
            squares_[(m.from + m.to) / 2] = int8_t(makePiece(side, Rook));
        }
    }
    castling_ &= tables.castlingMask[m.from] & tables.castlingMask[m.to];
    return true;
}

std::vector<Move> Board::premoveTargets(Color side, uint64_t passed, int replies) const
{
    std::vector<Move> out;
    // false if a square blocks the way for good, counting in `gone` the pieces that must leave it
    auto open = [&](int sq, int &gone) {
        const int q = squares_[sq];
        if (!q)
            return true;
        if (colorOf(q) == side && !(passed >> sq & 1))
            return false;
        return ++gone <= replies;
    };
    const int lastRank = side == White ? 7 : 0;
    auto add = [&](int from, int to) {
        if (squares_[to] == makePiece(side, King))
            return;
        const bool promotes = typeOf(squares_[from]) == Pawn && rankOf(to) == lastRank;
        out.push_back(Move(from, to, promotes ? Queen : NoPiece));
    };
    for (int from = 0; from < 64; ++from) {
        const int p = squares_[from];
        if (!p || colorOf(p) != side)
            continue;
        int gone = 0;
        switch (typeOf(p)) {
        case Pawn: {
            const int dir = side == White ? 8 : -8;
            const int one = from + dir;
            for (int df : {-1, 1})
                if (fileOf(from) + df >= 0 && fileOf(from) + df < 8)
                    add(from, one + df);
            if (open(one, gone)) {
                add(from, one);
                if (rankOf(from) == (side == White ? 1 : 6) && open(one + dir, gone))
                    add(from, one + dir);
            }
            break;
        }
        case Knight:
            for (const int8_t *t = tables.knight[from]; *t >= 0; ++t)
                add(from, *t);
            break;
        case Bishop:
        case Rook:
        case Queen: {
            const int first = typeOf(p) == Bishop ? 4 : 0, end = typeOf(p) == Rook ? 4 : 8;
            for (int d = first; d < end; ++d) {
                gone = 0;
                for (const int8_t *t = tables.ray[from][d]; *t >= 0; ++t) {
                    add(from, *t);
                    if (!open(*t, gone))
                        break;
                }
            }
            break;
        }
        case King: {
            for (const int8_t *t = tables.king[from]; *t >= 0; ++t)
                add(from, *t);
            const int home = side == White ? 4 : 60;
            if (from != home)
                break;
            if ((castling_ & (side == White ? WhiteShort : BlackShort)) && open(home + 1, gone) && open(home + 2, gone))
                add(from, home + 2);
            gone = 0;
            if ((castling_ & (side == White ? WhiteLong : BlackLong)) && open(home - 1, gone) && open(home - 2, gone)
                && open(home - 3, gone))
                add(from, home - 2);
            break;
        }
        default:
            break;
        }
    }
    return out;
}

bool Board::attacked(int sq, Color by) const
{
    const int f = fileOf(sq);
    if (by == White) {
        const int pawn = makePiece(White, Pawn);
        if (sq >= 8 && ((f > 0 && squares_[sq - 9] == pawn) || (f < 7 && squares_[sq - 7] == pawn)))
            return true;
    } else {
        const int pawn = makePiece(Black, Pawn);
        if (sq < 56 && ((f > 0 && squares_[sq + 7] == pawn) || (f < 7 && squares_[sq + 9] == pawn)))
            return true;
    }
    const int knight = makePiece(by, Knight), king = makePiece(by, King);
    for (const int8_t *t = tables.knight[sq]; *t >= 0; ++t)
        if (squares_[*t] == knight)
            return true;
    for (const int8_t *t = tables.king[sq]; *t >= 0; ++t)
        if (squares_[*t] == king)
            return true;
    const int queen = makePiece(by, Queen), rook = makePiece(by, Rook), bishop = makePiece(by, Bishop);
    for (int d = 0; d < 8; ++d) {
        const int slider = d < 4 ? rook : bishop;
        for (const int8_t *t = tables.ray[sq][d]; *t >= 0; ++t) {
            const int q = squares_[*t];
            if (!q)
                continue;
            if (q == slider || q == queen)
                return true;
            break;
        }
    }
    return false;
}

bool Board::canTakeEnPassant(int ep, Color by)
{
    // each pawn beside the pushed one, taking it for a moment
    const int pushed = by == White ? ep - 8 : ep + 8;
    const int8_t pawn = int8_t(makePiece(by, Pawn)), taken = squares_[pushed];
    for (int from : {pushed - 1, pushed + 1}) {
        if (fileOf(from) != fileOf(pushed) + (from - pushed) || squares_[from] != pawn)
            continue;
        squares_[from] = squares_[pushed] = 0;
        squares_[ep] = pawn;
        const bool safe = !attacked(kings_[by], opposite(by));
        squares_[ep] = 0;
        squares_[from] = pawn;
        squares_[pushed] = taken;
        if (safe)
            return true;
    }
    return false;
}

std::vector<Move> Board::legalMoves()
{
    MoveList list;
    generate(list);
    std::vector<Move> legal;
    for (Move m : list) {
        if (makeMove(m)) {
            unmakeMove();
            legal.push_back(m);
        }
    }
    return legal;
}

bool Board::makeMove(Move m)
{
    const Color us = side_, them = opposite(us);
    const int from = m.from, to = m.to;
    const int piece = squares_[from];
    const int capturedSquare = (m.flags & EnPassant) ? (us == White ? to - 8 : to + 8) : to;
    const int captured = squares_[capturedSquare];
    history_.push_back({m, int8_t(captured), int8_t(castling_), int8_t(ep_), halfmove_, key_});

    if (ep_ >= 0) {
        key_ ^= tables.ep[fileOf(ep_)];
        ep_ = -1;
    }
    if (captured) {
        key_ ^= tables.piece[captured][capturedSquare];
        squares_[capturedSquare] = 0;
    }
    const int placed = m.promotion ? makePiece(us, PieceType(m.promotion)) : piece;
    key_ ^= tables.piece[piece][from] ^ tables.piece[placed][to];
    squares_[from] = 0;
    squares_[to] = int8_t(placed);

    if (typeOf(piece) == King) {
        kings_[us] = to;
        if (m.flags & Castling) {
            const int rookFrom = to > from ? from + 3 : from - 4;
            const int rookTo = to > from ? from + 1 : from - 1;
            const int rook = squares_[rookFrom];
            key_ ^= tables.piece[rook][rookFrom] ^ tables.piece[rook][rookTo];
            squares_[rookFrom] = 0;
            squares_[rookTo] = int8_t(rook);
        }
    }

    key_ ^= tables.castling[castling_];
    castling_ &= tables.castlingMask[from] & tables.castlingMask[to];
    key_ ^= tables.castling[castling_];

    if ((m.flags & DoublePush) && canTakeEnPassant((from + to) / 2, them)) {
        ep_ = (from + to) / 2;
        key_ ^= tables.ep[fileOf(ep_)];
    }

    halfmove_ = (typeOf(piece) == Pawn || captured) ? 0 : halfmove_ + 1;
    if (us == Black)
        ++fullmove_;
    side_ = them;
    key_ ^= tables.side;

    if (attacked(kings_[us], them)) {
        unmakeMove();
        return false;
    }
    return true;
}

void Board::unmakeMove()
{
    const Undo u = history_.back();
    history_.pop_back();
    const Move m = u.move;
    side_ = opposite(side_);
    const Color us = side_;
    if (us == Black)
        --fullmove_;

    const int placed = squares_[m.to];
    const int piece = m.promotion ? makePiece(us, Pawn) : placed;
    squares_[m.to] = 0;
    squares_[m.from] = int8_t(piece);
    if (u.captured) {
        const int capturedSquare = (m.flags & EnPassant) ? (us == White ? m.to - 8 : m.to + 8) : m.to;
        squares_[capturedSquare] = u.captured;
    }
    if (typeOf(piece) == King) {
        kings_[us] = m.from;
        if (m.flags & Castling) {
            const int rookFrom = m.to > m.from ? m.from + 3 : m.from - 4;
            const int rookTo = m.to > m.from ? m.from + 1 : m.from - 1;
            squares_[rookFrom] = squares_[rookTo];
            squares_[rookTo] = 0;
        }
    }
    castling_ = u.castling;
    ep_ = u.ep;
    halfmove_ = u.halfmove;
    key_ = u.key;
}

void Board::makeNullMove()
{
    history_.push_back({Move{}, 0, int8_t(castling_), int8_t(ep_), halfmove_, key_});
    if (ep_ >= 0) {
        key_ ^= tables.ep[fileOf(ep_)];
        ep_ = -1;
    }
    // positions before a null move do not count as repetitions
    halfmove_ = 0;
    if (side_ == Black)
        ++fullmove_;
    side_ = opposite(side_);
    key_ ^= tables.side;
}

void Board::unmakeNullMove()
{
    const Undo u = history_.back();
    history_.pop_back();
    side_ = opposite(side_);
    if (side_ == Black)
        --fullmove_;
    ep_ = u.ep;
    halfmove_ = u.halfmove;
    key_ = u.key;
}

int Board::repetitions() const
{
    int count = 0;
    const int n = plies();
    for (int i = n - 2; i >= 0 && i >= n - halfmove_; i -= 2)
        if (history_[i].key == key_)
            ++count;
    return count;
}

bool Board::insufficientMaterial() const
{
    int minors = 0, bishopColors = 0;
    bool knights = false;
    for (int sq = 0; sq < 64; ++sq) {
        switch (typeOf(squares_[sq])) {
        case Pawn:
        case Rook:
        case Queen:
            return false;
        case Knight:
            ++minors;
            knights = true;
            break;
        case Bishop:
            ++minors;
            bishopColors |= (fileOf(sq) + rankOf(sq)) % 2 ? 1 : 2;
            break;
        default:
            break;
        }
    }
    // a lone minor piece, or bishops all on squares of one color, can never mate
    return minors <= 1 || (!knights && bishopColors != 3);
}

bool Board::canMate(Color side) const
{
    // the side's knights, bishops and other pieces besides the king; whether the opponent has pieces other than
    // queens, and knights or pawns; the square colors of all bishops
    int knights = 0, bishops = 0, others = 0, bishopColors = 0;
    bool opponentNonQueens = false, opponentKnightsOrPawns = false;
    for (int sq = 0; sq < 64; ++sq) {
        const PieceType type = typeOf(squares_[sq]);
        if (type == NoPiece || type == King)
            continue;
        if (type == Bishop)
            bishopColors |= (fileOf(sq) + rankOf(sq)) % 2 ? 1 : 2;
        if (colorOf(squares_[sq]) == side) {
            knights += type == Knight;
            bishops += type == Bishop;
            others += type != Knight && type != Bishop;
        } else {
            opponentNonQueens |= type != Queen;
            opponentKnightsOrPawns |= type == Knight || type == Pawn;
        }
    }
    if (others > 0)
        return true;
    if (knights == 0 && bishops == 0)
        return false;
    if (knights == 1 && bishops == 0)
        return opponentNonQueens;
    if (knights == 0)
        return bishopColors == 3 || opponentKnightsOrPawns;
    return true;
}

std::vector<int> Board::captures() const
{
    std::vector<int> pieces;
    for (const Undo &u : history_)
        if (u.captured)
            pieces.push_back(u.captured);
    return pieces;
}

Result Board::result()
{
    if (legalMoves().empty())
        return inCheck() ? Result::Checkmate : Result::Stalemate;
    if (insufficientMaterial())
        return Result::InsufficientMaterial;
    if (halfmove_ >= 100)
        return Result::FiftyMoves;
    if (repetitions() >= 2)
        return Result::Repetition;
    return Result::Ongoing;
}

std::string Board::san(Move m)
{
    std::string s;
    const int piece = squares_[m.from];
    const PieceType type = typeOf(piece);
    if (m.flags & Castling) {
        s = m.to > m.from ? "O-O" : "O-O-O";
    } else {
        if (type == Pawn) {
            if (m.isCapture())
                s += char('a' + fileOf(m.from));
        } else {
            s += pieceLetters[type];
            // name the file, else the rank, else both, when another piece of the same kind can go there too
            bool ambiguous = false, sameFile = false, sameRank = false;
            for (Move other : legalMoves()) {
                if (other.to != m.to || other.from == m.from || squares_[other.from] != piece)
                    continue;
                ambiguous = true;
                sameFile |= fileOf(other.from) == fileOf(m.from);
                sameRank |= rankOf(other.from) == rankOf(m.from);
            }
            if (ambiguous) {
                if (!sameFile)
                    s += char('a' + fileOf(m.from));
                else if (!sameRank)
                    s += char('1' + rankOf(m.from));
                else
                    s += squareName(m.from);
            }
        }
        if (m.isCapture())
            s += 'x';
        s += squareName(m.to);
        if (m.promotion) {
            s += '=';
            s += pieceLetters[m.promotion];
        }
    }
    if (makeMove(m)) {
        if (inCheck())
            s += legalMoves().empty() ? '#' : '+';
        unmakeMove();
    }
    return s;
}

} // namespace chess
