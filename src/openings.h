#pragma once

#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "board.h"

namespace chess {

struct Opening {
    std::string eco;  // code in the Encyclopaedia of Chess Openings, e.g. "C60"
    std::string name; // e.g. "Ruy Lopez"
};

// an opening and its moves from the usual starting position
struct OpeningLine {
    Opening opening;
    std::vector<Move> moves;
};

// the position, side to move, castling rights and en passant square in FEN, without the move counters
std::string positionKey(const Board &board);

// Names of openings by position, so a named position is found whatever the move order.
class OpeningBook {
public:
    // Adds the openings of a TSV text with the columns eco, name and the moves in PGN, as in lichess's
    // chess-openings files. Lines that cannot be read are skipped. Returns how many openings were added.
    int load(const std::string &tsv);
    size_t size() const { return byPosition_.size(); }
    // The opening of the board's position, or else of the latest earlier position in its history that has
    // a name; nullptr if none has.
    const Opening *find(Board board) const;
    // the opening of exactly this position, nullptr if it has no name
    const Opening *exact(const Board &board) const;
    // how many of the moves from `board` lead up to the last named position they reach: the moves from the book
    int bookMoves(Board board, const std::vector<Move> &moves) const;
    // each name once, with the shortest of its lines (the first loaded of equals), in the order the names came
    std::vector<OpeningLine> lines() const;
    // the lines of the name and of the names under it, as loaded: "Sicilian Defense" has those of
    // "Sicilian Defense: Najdorf Variation" too, "Queen's Gambit" not those of "Queen's Gambit Declined"
    std::vector<OpeningLine> linesUnder(const std::string &name) const;

private:
    std::unordered_map<std::string, Opening> byPosition_; // by FEN without the move counters
    std::vector<OpeningLine> lines_;                      // as loaded
};

// The moves of opening lines from the usual starting position, by position, so a line that reaches another's
// position by a different move order goes on with its moves.
class OpeningTree {
public:
    explicit OpeningTree(const std::vector<OpeningLine> &lines);
    // the lines' moves from the board's position, those of the most lines first, of equals the first loaded; none if
    // the lines end there or do not reach it
    std::vector<Move> moves(const Board &board) const;
    // whether the lines reach one of `targets` (as positionKey gives them) from the board's position, which counts too
    bool leadsTo(const Board &board, const std::set<std::string> &targets) const;

private:
    struct Next {
        Move move;
        std::string key; // of the position after it
        int lines;
    };
    std::unordered_map<std::string, std::vector<Next>> next_; // by position
};

} // namespace chess
