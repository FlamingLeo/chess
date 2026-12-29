#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

#include "board.h"

// The basic checkmates: White's king and pieces against Black's lone king, solved for every position.
namespace mates {

enum class Material { Queen, Rook, TwoRooks, TwoBishops, BishopKnight };

// the endgame of a position: White with a king and the pieces of one, Black with a lone king; none otherwise
std::optional<Material> materialOf(const chess::Board &board);

// Where Black's king is: in a corner (on a corner square or a king's step from one), for the bishop and knight told
// apart by whether the bishop can mate there (a corner of the bishop's colour); else on the edge, or in the middle.
enum class Place { Corner, RightCorner, WrongCorner, Edge, Middle };
Place placeOf(const chess::Board &board);

// How many moves White needs to mate from every position of an endgame, Black defending as long as possible.
// Positions where Black can take a piece or is stalemated count as not won, so these are mates without losing
// material. Worked out backwards from the mates, which takes up to a few seconds for four pieces.
class Table {
public:
    // Works the table out; while `stop` is set it stops early, the table then unfinished and of no use.
    explicit Table(Material material, const std::atomic<bool> *stop = nullptr);
    Material material() const { return material_; }
    // White's moves to mate from the position, with either side to move, 0 where Black is mated; -1 where White
    // cannot force mate without losing a piece, or the position is not of this endgame.
    int movesToMate(const chess::Board &board) const;
    // the longest mate, White to move
    int longest() const;
    // A position with White to move, mate in `minMoves` to `maxMoves`, and Black's king in a place of the kind
    // `place`, picked at random among all such; none if there is none.
    std::optional<chess::Board> randomPosition(int minMoves, int maxMoves, Place place, std::mt19937 &random) const;

    // A position to practise a lesson starting from `start`: Black's king in the same kind of place, mate up to two
    // moves nearer but not further; none if there is none.
    std::optional<chess::Board> practicePosition(const chess::Board &start, std::mt19937 &random) const;

private:
    uint32_t index(const chess::Board &board) const;
    chess::Board position(uint32_t index) const;

    Material material_;
    std::vector<int> pieces_; // White's pieces besides the king, as chess::PieceType
    std::vector<int8_t> white_; // White to move: moves to mate, -1 for none
    std::vector<uint8_t> black_; // Black to move: moves to mate below 128, 255 for none
};

// The squares Black's king can reach, one step at a time, without stepping onto a square that White's pieces attack
// or stand on: the box the king is kept in. One bit per square, a1 the lowest; the king's own square is always in it.
uint64_t box(const chess::Board &board);

// Black's reply that puts mate furthest off, or that escapes it; among equal ones the one nearest the middle.
chess::Move bestDefence(const Table &table, chess::Board &board);

// Whether the method of the endgame keeps the king in its box: all but the bishop and knight, which drive the king
// to a corner of the bishop's colour.
bool usesBox(Material material);

// White's move that the hint shows, White to move in a won position: of the moves that mate fastest, one that keeps
// the king in its box where the method uses it and one does, the smallest box first; a null move where no move wins.
chess::Move bestMove(const Table &table, chess::Board &board);

// White's move as practice judges it, White to move in a won position.
struct Verdict {
    int movesLeft = -1; // to mate after the move, -1 where it throws the win away
    int fastest = -1;   // after the fastest move
    chess::Move best{}; // bestMove()
    bool escapes = false; // lets the king out of its box, where the method uses it and one of the fastest keeps it in
    bool slow = false;    // two or more moves slower than the fastest
};
Verdict judge(const Table &table, chess::Board &board, chess::Move move);

} // namespace mates
