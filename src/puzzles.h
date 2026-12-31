#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "board.h"
#include "review.h"

namespace chess {

// A puzzle from lichess's puzzle database: a position, the opponent's move from it, then the moves that solve it,
// the solver's and the opponent's in turn.
struct Puzzle {
    std::string id;    // lichess's, e.g. "0000D"
    std::string fen;   // before the opponent's move
    std::string moves; // the opponent's move, then the solution, in UCI notation separated by spaces
    int length = 0;    // the solver's moves in the solution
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

// Lichess's limit: a rating this uncertain or more is provisional, shown with a "?".
constexpr double provisionalDeviation = 110;

// A rating after a puzzle or a game: Glicko's update for one game, the puzzle as the opponent, with the score 1 for
// solved or won, 0.5 for a draw and 0 for not solved or lost. The deviation stays at least minDeviation, so the
// rating keeps following the results.
constexpr double minDeviation = 60;
Rating rated(Rating solver, int opponentRating, int opponentDeviation, double score);

// When a missed puzzle or drill position comes back: the day after a miss, then after each right answer on or after
// the day it is due, the next of reviewGaps in days, and no more after the last. Days are Julian day numbers.
inline constexpr std::array<int, 5> reviewGaps{1, 3, 7, 14, 30};
struct Review {
    long long due = 0; // the day it comes back
    int gap = 0;       // the index in reviewGaps of the wait before it
    bool operator==(const Review &) const = default;
};
// The review after an answer on `today`: after a miss, the first gap from today; after a right answer when it is
// due, the next gap from today, none after the last; after a right answer before it is due, the same. None for a
// right answer without one.
std::optional<Review> reviewed(const std::optional<Review> &review, bool right, long long today);

// Which puzzles to pick from: those with one of the themes and one of the phases (by index in PuzzleSet::themes()),
// and with one of the lengths in the solver's moves (5 for 5 or more). An empty list lets any puzzle through.
struct PuzzleFilter {
    std::vector<int> themes{};
    std::vector<int> phases{};
    std::vector<int> lengths{};
};
constexpr int longestLength = 5; // puzzles this long or longer count as one length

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
    // A puzzle for a solver of `rating`, of those the filter lets through: one of the `choices` nearest in rating that
    // are not in `played`, chosen by `random`; of all of them if each has been played. -1 if none fits.
    int pick(double rating, const PuzzleFilter &filter, const std::unordered_set<std::string> &played, uint64_t random,
             int choices = 20) const;
    // Any puzzle rated from `low` to `high` that the filter lets through and is not in `played`, chosen by `random`;
    // if there is none, as pick does for the middle of the range.
    int pickBetween(int low, int high, const PuzzleFilter &filter, const std::unordered_set<std::string> &played, uint64_t random) const;
    // Of the puzzles of `reviews` (by id) due by `today`, the one due longest, other than the puzzle at `shown`; -1 if
    // none.
    int dueReview(const std::map<std::string, Review> &reviews, long long today, int shown) const;
    // how many puzzles of `reviews` are due by `today`
    int dueCount(const std::map<std::string, Review> &reviews, long long today) const;

private:
    int index(std::vector<std::string> &names, std::unordered_map<std::string, int> &indexes, const std::string &name);

    std::vector<Puzzle> puzzles_;
    std::vector<std::string> themes_, openings_;
    std::unordered_map<std::string, int> themeIndexes_, openingIndexes_, ids_;
};

// A move of the user's in a reviewed game that the review labelled Mistake, Miss or Blunder, to find a better move
// for in the puzzles: the position before it, the move, the first move of the position's best line in the review,
// the label, the game's date ("2026-12-30", or empty) and opponent, and when it comes back.
struct Mistake {
    std::string fen;
    Move move{};
    Move best{};
    Label label = Label::Mistake;
    std::string played;
    std::string opponent;
    Review review;
    bool operator==(const Mistake &) const = default;
};
// The mistakes of `user` in a game from `start`, from the move at `startPly` on: the moves labelled Mistake, Miss or
// Blunder that have a best move (by ply in `best`), without the date, opponent and review.
std::vector<Mistake> gameMistakes(Board start, const std::vector<Move> &moves, const std::vector<std::optional<Label>> &labels,
                                  const std::vector<Move> &best, Color user, int startPly);
// Adds the mistakes of `found` whose position and move are not in `kept` yet, due the day after `today` from the
// first gap, as after a missed puzzle. Returns how many.
int addMistakes(std::vector<Mistake> &kept, const std::vector<Mistake> &found, long long today);
// A mistake as tab-separated fields, without the review: the position, the move and the best move in UCI, the
// label, the date and the opponent, a tab in them a space. And back from such fields and maybe more after them; none
// if they do not hold a mistake.
std::string mistakeEntry(const Mistake &mistake);
std::optional<Mistake> readMistake(const std::string &entry);
// Of the mistakes due by `today`, the one due longest, the first of those due as long, other than the one at
// `shown`; -1 if none. And how many are due.
int dueMistake(const std::vector<Mistake> &mistakes, long long today, int shown);
int dueMistakes(const std::vector<Mistake> &mistakes, long long today);

} // namespace chess
