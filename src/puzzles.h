#pragma once

#include <bitset>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "board.h"

namespace chess {

// A puzzle from lichess's puzzle database: a position, the opponent's move from it, then the moves that solve it,
// the solver's and the opponent's in turn.
struct Puzzle {
    std::string id;    // lichess's, e.g. "0000D"
    std::string fen;   // before the opponent's move
    std::string moves; // the opponent's move, then the solution, in UCI notation separated by spaces
    int rating = 0;
    int deviation = 0;       // how far off the rating may be
    std::bitset<128> themes; // by index in PuzzleSet::themes()
    int family = -1;         // the opening of the game it comes from, by index in PuzzleSet::openings(); -1 if none
    int variation = -1;
};

// The puzzle's moves as moves of its position; empty if one of them is not possible there.
std::vector<Move> puzzleMoves(const Puzzle &puzzle);
// Whether `move` on `board` is the solution's move there, or else gives checkmate.
bool solves(Board board, Move move, Move solution);

// a Glicko rating: the rating and how far off it may be
struct Rating {
    double value = 1500;
    double deviation = 350;
};
// A rating after a puzzle or a game: Glicko's update for one game, the puzzle as the opponent, with the score 1 for
// solved or won, 0.5 for a draw and 0 for not solved or lost. The deviation stays at least minDeviation, so the
// rating keeps following the results.
constexpr double minDeviation = 60;
Rating rated(Rating solver, int opponentRating, int opponentDeviation, double score);
// Lichess's limit: a rating this uncertain or more is provisional, shown with a "?".
constexpr double provisionalDeviation = 110;
inline bool provisional(Rating rating) { return rating.deviation >= provisionalDeviation; }

class PuzzleSet {
public:
    // Adds the puzzles of a TSV text with the columns id, FEN, moves, rating, rating deviation, themes and opening
    // tags, the last two lichess's names separated by spaces. Lines that cannot be read are skipped. Returns how
    // many puzzles were added.
    int load(const std::string &tsv);
    size_t size() const { return puzzles_.size(); }
    const Puzzle &operator[](size_t i) const { return puzzles_[i]; }
    // lichess's names of the themes, as in "mateIn2", and of the openings, as in "Sicilian_Defense" for a family
    // and "Sicilian_Defense_Najdorf_Variation" for a variation, in the order they came
    const std::vector<std::string> &themes() const { return themes_; }
    const std::vector<std::string> &openings() const { return openings_; }
    // by id, -1 if not there
    int find(const std::string &id) const;
    // A puzzle for a solver of `rating`, of those with the theme and from the opening, family or variation (by
    // index, -1 for any): one of the `choices` nearest in rating that are not in `played`, chosen by `random`; of
    // all of them if each has been played. -1 if none has the theme and opening.
    int pick(double rating, int theme, int opening, const std::unordered_set<std::string> &played, uint64_t random,
             int choices = 20) const;

private:
    int index(std::vector<std::string> &names, std::unordered_map<std::string, int> &indexes, const std::string &name);

    std::vector<Puzzle> puzzles_;
    std::vector<std::string> themes_, openings_;
    std::unordered_map<std::string, int> themeIndexes_, openingIndexes_, ids_;
};

} // namespace chess
