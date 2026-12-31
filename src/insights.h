#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "board.h"
#include "openings.h"
#include "review.h"

namespace chess {

// A finished game the user played against Maia-3 (or the bot of earlier versions), as the game history keeps it,
// with its review if one was run.
struct KeptGame {
    std::string played; // when it ended, as "2026-11-20 15:30"
    std::string pgn;    // the game as PGN, with its clock times
    // what the PGN holds: the user's side, the opponent's name as in "Maia-3 (1500)", the user's score (1 won,
    // 0.5 drawn, 0 lost), the moves from the first position, the mover's time left after each move in seconds (-1
    // where unknown, empty without a clock) and the time control in seconds (base 0 for none)
    Color user = White;
    std::string opponent;
    double score = 0;
    std::string startFen = Board::startFen;
    std::vector<Move> moves;
    std::vector<double> clocks;
    double base = 0;
    double increment = 0;
    // how many of the moves were there when the user's play began: an opening's moves, or those of a game played on
    // from; the user's moves are the user's side's after them
    int startPly = 0;
    // the review: White's chances in percent at each position from the first, each move's label and each side's
    // estimated rating; whiteWins empty where the game was not reviewed
    std::vector<double> whiteWins;
    std::vector<std::optional<Label>> labels;
    std::array<std::optional<int>, 2> ratings{};

    bool reviewed() const { return !whiteWins.empty(); }
};

// An opening's main name, before its variation: "Sicilian Defense" for "Sicilian Defense: Najdorf Variation".
std::string openingFamily(const std::string &name);
// the name of the last named position of a game, "" if none has a name
std::string gameOpening(const KeptGame &game, const OpeningBook &book);

// Games won, drawn and lost, and the score in percent, a draw counting half.
struct Results {
    int games = 0;
    int wins = 0;
    int draws = 0;
    int losses = 0;
    double score() const { return games ? 100 * (wins + 0.5 * draws) / games : 0; }
    bool operator==(const Results &) const = default;
};
std::array<Results, 2> resultsByColour(const std::vector<KeptGame> &games);

// The results with each opening family and colour: the family of the last named position of a game, "" where none
// has a name; the most played first, then by name with "" last, White before Black.
struct OpeningResults {
    std::string opening;
    Color colour = White;
    Results results;
    bool operator==(const OpeningResults &) const = default;
};
std::vector<OpeningResults> resultsByOpening(const std::vector<KeptGame> &games, const OpeningBook &book);

// The user's accuracy in each game, over the user's moves by accuracyBetween; empty where the game was not reviewed.
struct GamePoint {
    std::optional<double> accuracy;
};
std::vector<GamePoint> trend(const std::vector<KeptGame> &games);

// The user's moves in the opening, the middlegame and the endgame of the reviewed games, by gamePhases: how many, the
// mean of the user's accuracy there in each game that has moves there (by accuracyBetween), and how many were
// labelled Inaccuracy, Mistake, Miss and Blunder.
struct PhaseMistakes {
    int moves = 0;
    std::optional<double> accuracy;
    int inaccuracies = 0;
    int mistakes = 0;
    int misses = 0;
    int blunders = 0;
};
std::array<PhaseMistakes, 3> mistakesByPhase(const std::vector<KeptGame> &games);
// the phase with the most mistakes, misses and blunders per move, by index; -1 if none has any
int weakestPhase(const std::array<PhaseMistakes, 3> &phases);

// Time trouble as lichess's insights count time pressure: a move after which the mover has less than
// timeTroublePercent of the starting time plus 40 increments left.
inline constexpr double timeTroublePercent = 10;
bool inTimeTrouble(double left, double base, double increment);
// The user's moves with a clock time in the reviewed games with a clock, in time trouble ([0]) and not ([1]), and
// how many of them were labelled Blunder.
struct TimeTrouble {
    int moves = 0;
    int blunders = 0;
    bool operator==(const TimeTrouble &) const = default;
};
std::array<TimeTrouble, 2> timeTrouble(const std::vector<KeptGame> &games);

} // namespace chess
