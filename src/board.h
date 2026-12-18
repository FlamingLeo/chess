#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace chess {

enum Color { White, Black };
constexpr Color opposite(Color c) { return Color(c ^ 1); }

enum PieceType { NoPiece, Pawn, Knight, Bishop, Rook, Queen, King };

// A piece is 0 on an empty square, otherwise its type plus 8 for black.
constexpr int makePiece(Color c, PieceType t) { return t | c << 3; }
constexpr PieceType typeOf(int piece) { return PieceType(piece & 7); }
constexpr Color colorOf(int piece) { return Color(piece >> 3); }

// Squares run a1 = 0, b1 = 1, ..., h1 = 7, a2 = 8, ..., h8 = 63.
constexpr int fileOf(int sq) { return sq & 7; }
constexpr int rankOf(int sq) { return sq >> 3; }
constexpr int makeSquare(int file, int rank) { return rank * 8 + file; }
std::string squareName(int sq);

enum MoveFlag { Capture = 1, EnPassant = 2, Castling = 4, DoublePush = 8 };

struct Move {
    uint8_t from, to, promotion, flags;

    Move() = default;
    constexpr Move(int from, int to, int promotion = NoPiece, int flags = 0)
        : from(uint8_t(from)), to(uint8_t(to)), promotion(uint8_t(promotion)), flags(uint8_t(flags)) {}

    bool isNull() const { return from == to; }
    bool isCapture() const { return flags & (Capture | EnPassant); }
    bool operator==(const Move &) const = default;
};

// Whether the pieces on the squares (0 for none) are no more than promotions can give: at most 8 pawns a side, and a
// pawn gone for each piece beyond the first set.
bool possibleMaterial(const std::array<int, 64> &squares);

// Coordinate notation as used by UCI, e.g. "e2e4" or "e7e8q".
std::string uciName(Move m);

struct MoveList {
    Move moves[256];
    int size = 0;

    void push(Move m) { moves[size++] = m; }
    Move *begin() { return moves; }
    Move *end() { return moves + size; }
};

enum CastlingRight { WhiteShort = 1, WhiteLong = 2, BlackShort = 4, BlackLong = 8 };

enum class Result { Ongoing, Checkmate, Stalemate, FiftyMoves, Repetition, InsufficientMaterial };

class Board {
public:
    static constexpr const char *startFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

    Board();

    // Returns false and leaves the board unchanged if the FEN is malformed or the position impossible.
    bool setFen(const std::string &fen);
    std::string fen() const;

    int at(int sq) const { return squares_[sq]; }
    Color sideToMove() const { return side_; }
    int castling() const { return castling_; }
    // Square a pawn can capture onto en passant, or -1. Only set when such a capture is legal.
    int enPassant() const { return ep_; }
    int halfmoveClock() const { return halfmove_; }
    int fullmoveNumber() const { return fullmove_; }
    uint64_t key() const { return key_; }
    int kingSquare(Color c) const { return kings_[c]; }
    int plies() const { return int(history_.size()); }
    Move lastMove() const { return history_.empty() ? Move{} : history_.back().move; }
    // The pieces taken since the position was set, in the order they were taken.
    std::vector<int> captures() const;

    // Pseudo-legal moves (they may leave the own king in check). Tactical: captures and queen promotions only.
    void generate(MoveList &list, bool tacticalOnly = false) const;
    std::vector<Move> legalMoves();
    // Moves `side` may be able to make as its next premove, after its premoves `queued`, made as premovedSquares()
    // makes them. The opponent moves before each premove, but for a first one `side` makes now while it is to move.
    // A piece's way may hold no own piece, which stays or is replaced by the taker, and no more of the opponent's than the opponent makes moves
    // before the premove, as each may move away; an own pawn that may be taken en passant, now or after a premove
    // that pushed it two squares, counts as the opponent's. Pieces go onto any square but the own king's, as an own
    // piece there may be taken; pawns take onto either diagonal square and push only onto squares no own piece holds.
    // Castling needs only the right, which a premove of the king or the rook ends. Promotions are to a queen. Without
    // `queued`, the legal moves after any reply are among them; with it, the legal moves after replies that take
    // nothing, once `queued` was made. None if one of `queued` cannot be made.
    std::vector<Move> premoves(Color side, const std::vector<Move> &queued = {}) const;
    // The pieces after `side`'s premoves `queued`: while `side` is to move, the first made as the legal move it names;
    // the others with each piece moved onto its target, a pawn there promoting to the premove's piece and a castling
    // king taking its rook along. They end before a first one that is not legal now, or one that moves from a square
    // without a piece of `side`.
    std::array<int, 64> premovedSquares(Color side, const std::vector<Move> &queued) const;
    // How many of `side`'s premoves `queued`, from the first, may still be made: while `side` is to move, the first
    // must be legal now, and each other premove among premoves() after the ones before it.
    int possiblePremoves(Color side, const std::vector<Move> &queued) const;

    // Makes a pseudo-legal move. Returns false and leaves the board unchanged if it would leave the own king in check.
    bool makeMove(Move m);
    void unmakeMove();
    // A pass: the other side is to move, without an en passant square, the move number counted on as after a move.
    void makeNullMove();
    void unmakeNullMove();

    bool attacked(int sq, Color by) const;
    bool inCheck() const { return attacked(kings_[side_], opposite(side_)); }
    // How often the current position occurred before, counting back to the last capture or pawn move.
    int repetitions() const;
    bool insufficientMaterial() const;
    // Whether `side` has the pieces to checkmate by some series of moves, by lichess's rule for when the other side's
    // time runs out: not with a lone king, a lone knight against queens or nothing, or bishops of one square color
    // against no knight or pawn.
    bool canMate(Color side) const;
    Result result();
    // Standard algebraic notation of a legal move, e.g. "Nbd2", "exd6", "e8=Q+", "O-O".
    std::string san(Move m);

private:
    struct Undo {
        Move move;
        int8_t captured, castling, ep;
        int halfmove;
        uint64_t key;
    };

    void pawnMoves(MoveList &list, int from, bool tacticalOnly) const;
    void stepMoves(MoveList &list, int from, const int8_t *targets, bool tacticalOnly) const;
    void slideMoves(MoveList &list, int from, int firstDir, int endDir, bool tacticalOnly) const;
    void castlingMoves(MoveList &list) const;
    // whether a pawn of `by` beside the pawn just pushed over `ep` can take it there without leaving its king in check
    bool canTakeEnPassant(int ep, Color by);
    // the board after as many of `side`'s premoves `queued` as premovedSquares() makes, `made` of them; `passed` gets
    // the own pawns that may be taken en passant then, a bit by square
    Board afterPremoves(Color side, const std::vector<Move> &queued, size_t &made, uint64_t &passed) const;
    // the own pawn of `side` that may be taken en passant now, a bit by square
    uint64_t passedPawns(Color side) const;
    // Makes the legal move that `premove` names, a promotion to a queen; false, the board unchanged, if there is none.
    bool makePremove(Move premove);
    // Moves the piece of `side` as a premove does in premovedSquares() and ends castling rights as a move does,
    // leaving the side to move, the en passant square and the key as they were, so the board is only for the
    // premoves after it. A pawn pushed two squares joins `passed`. False, the board unchanged, if the square holds no
    // piece of `side`.
    bool placePremove(Color side, Move m, uint64_t &passed);
    // premoves() on the board after the queued premoves, `replies` moves of the opponent before the next one
    std::vector<Move> premoveTargets(Color side, uint64_t passed, int replies) const;
    uint64_t computeKey() const;

    std::array<int8_t, 64> squares_{};
    Color side_ = White;
    int castling_ = 0;
    int ep_ = -1;
    int halfmove_ = 0;
    int fullmove_ = 1;
    std::array<int, 2> kings_{};
    uint64_t key_ = 0;
    std::vector<Undo> history_;
};

} // namespace chess
