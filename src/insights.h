#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "board.h"
#include "openings.h"
#include "review.h"

namespace chess {

// Something the user's moves in a reviewed game showed, for the review's summary. Costly moves are those labelled
// Mistake, Miss or Blunder; a move's lost chances are the user's chances before it less those after it.
struct Finding {
    enum class Kind {
        // to work on
        HangsPiece,  // costly moves with the reason Hangs
        MissesMate,  // moves labelled Inaccuracy or worse with the reason MissesMate; `mate` the shortest missed
        MissesWin,   // costly moves with the reason MissedWin or MissedRecapture; `motif` the costliest one's missed move's
        AllowsMate,  // moves with the reason AllowsMate; `mate` the shortest
        AllowsWin,   // costly moves with the reason Allows
        LeavesCourse, // the move that left a learned opening course, where labelled Inaccuracy or worse
        LetsSlip,    // after a move the user stood Winning and after a later one Level or worse, and did not win: the
                     // moves in between labelled Inaccuracy or worse that lost chances, but those of the findings above
        TimeTrouble, // costly moves made in time trouble, in a game with a time control
        WeakPhase,   // the phase `phase` with the lowest `accuracy` below weakAccuracy
        // went well
        Converts,    // the user stood Winning after a move, the first of them, and won
        Saves,       // the user stood Losing before a move, the first of them, and drew or won
        StrongMoves, // moves labelled Great or Brilliant
        FindsMate,   // the first moves of runs of the user's moves labelled Best or better that force mate or mate;
                     // `mate` the longest
        StrongPhase, // a phase, `phase`, with `accuracy` of at least strongAccuracy
        NoneHung,    // at least noneHungMoves moves, none with the reason Hangs or AllowsMate
    };
    Kind kind;
    std::vector<int> plies = {}; // the moves it is about, by index: the costliest first, else in the order played
    double lost = 0;             // the chances all its moves lost, from 0 to 1
    int mate = 0;
    Motif motif = Motif::None;
    int phase = -1;              // 0 to 2 for the opening, middlegame and endgame, that of the first of `plies`
    double accuracy = 0;
    bool operator==(const Finding &) const = default;
};
// A phase's accuracy counts where it has phaseMinMoves of the user's moves, from the game's startPly on.
inline constexpr size_t summaryLimit = 3;
inline constexpr int phaseMinMoves = 5;
inline constexpr double strongAccuracy = 90;
inline constexpr double weakAccuracy = 75;
inline constexpr int noneHungMoves = 10;
// What went well and what to work on, each at most summaryLimit findings: to work on, those with moves by the chances
// lost (in the order of Kind where equal), then TimeTrouble and WeakPhase; went well in the order of Kind, the strong
// phases by accuracy.
struct GameSummary {
    std::vector<Finding> good;
    std::vector<Finding> work;
    bool operator==(const GameSummary &) const = default;
};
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
    // estimated rating; whiteWins empty where the game was not reviewed; the summary of the user's moves where the
    // review made one, its findings without their moves and lost chances
    std::vector<double> whiteWins;
    std::vector<std::optional<Label>> labels;
    std::array<std::optional<int>, 2> ratings{};
    std::optional<GameSummary> summary;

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

// The summary of the user's moves from the game's startPly on, with `reasons` each move's reason as moveReason gives
// it, none where unknown; `finished` whether the game's score is its result; `leftCourse` the move that left a
// learned opening course, if one did.
GameSummary summarizeGame(const KeptGame &game, const std::vector<std::optional<Reason>> &reasons, bool finished = true,
                          std::optional<int> leftCourse = std::nullopt);

// How often each finding came up in the summaries of the reviewed games: a finding counts once per game, told apart
// by its kind, and by its motif for MissesWin and its phase for WeakPhase and StrongPhase; the most frequent first,
// then in the order of Kind and of the motif or phase. Each count's finding is its first game's, with the shortest mate.
struct FindingCount {
    Finding finding;
    int games = 0;
    bool operator==(const FindingCount &) const = default;
};
struct FindingCounts {
    int games = 0; // the reviewed games with a summary
    std::vector<FindingCount> good;
    std::vector<FindingCount> work;
};
FindingCounts findingCounts(const std::vector<KeptGame> &games);

} // namespace chess
