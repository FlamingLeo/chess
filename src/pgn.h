#pragma once

#include <string>
#include <utility>
#include <vector>

#include "board.h"

namespace chess {

// A game as a PGN file stores it.
struct Game {
    // in file order, e.g. {"White", "You"}; the SetUp and FEN tags are startFen instead
    std::vector<std::pair<std::string, std::string>> tags;
    std::string startFen = Board::startFen;
    std::vector<Move> moves;
    // the mover's time left after each move in seconds, from [%clk] comments, -1 where a move has none;
    // empty if no move has one
    std::vector<double> clocks;
    // for writing: each move's mark, as in "?!", and a comment after it, as in "[%eval 0.17]"; "" or left out
    // where a move has none. readPgn leaves them empty.
    std::vector<std::string> marks;
    std::vector<std::string> comments;

    // the value of a tag, or "" if there is none
    std::string tag(const std::string &name) const;
};

// The [%clk] command for a clock's time in seconds, cut to the tenth, as in "[%clk 0:02:59.8]".
std::string clockComment(double seconds);

// The game as PGN text. The Result tag, or "*" without one, also ends the moves.
std::string writePgn(const Game &game);

// Reads the first game of a PGN text into `game`. Comments other than clock times, variations and annotations
// are skipped. Without a Result tag, a decided result after the moves becomes one. Returns "" on success,
// otherwise what is wrong.
std::string readPgn(const std::string &text, Game &game);

// The texts of the games in a PGN text with several, each to be read with readPgn: a tag after moves starts
// the next game.
std::vector<std::string> splitGames(const std::string &text);

} // namespace chess
