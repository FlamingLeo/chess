#pragma once

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "board.h"

namespace chess {

// An engine's evaluation of a position for the side to move: centipawns, or with mate the moves until mate,
// positive if that side mates and negative if it gets mated; 0 if it is checkmated already.
struct Score {
    bool mate = false;
    int value = 0;
};

// A move an engine considers in a position: its score for the side to move and the moves it expects, this one
// first.
struct EngineLine {
    Score score;
    std::vector<Move> moves;
};

// What an engine found in a position, the best line first; empty if it found nothing. Where the game has ended
// there is one line without moves: checkmate (mate 0) or stalemate (0).
using Evaluation = std::vector<EngineLine>;

// The chances in percent (0 to 100) of the side a score is for, as lichess computes them: a logistic curve over
// centipawns capped at ±1000, which a mate counts as.
double winPercent(Score score);

// The chances a move lost, 0 to 1: the mover's win percent before it minus after it, divided by 100, and 0 if
// they rose. `before` is the score of the position before the move, for the mover; `after` the score of the
// position after it, for the opponent.
double chancesLost(Score before, Score after);

// A move's accuracy in percent, from the mover's chances before and after it, by lichess's formula.
double moveAccuracy(double winBefore, double winAfter);

// Each side's accuracy over a game, from White's chances in each position, the first one before the first move.
// This is lichess's game accuracy: the average of a mean weighted by how much the chances swing around each
// move and the harmonic mean of the move accuracies. Empty if a side has no moves.
std::optional<std::array<double, 2>> gameAccuracy(const std::vector<double> &whiteWinPercents, Color firstMover);

// What kind of move it was, from best to worst after Book
enum class Label { Book, Brilliant, Great, Best, Excellent, Good, Inaccuracy, Mistake, Miss, Blunder };
inline constexpr int labelCount = 10;

// A move's label from the chances it lost, with chess.com's limits: Best for the engine's choice or no loss,
// then up to 0.02 Excellent, up to 0.05 Good, up to 0.10 Inaccuracy, up to 0.20 Mistake, and Blunder above.
// Book moves are labelled by the caller.
Label classify(double lost, bool engineChoice);

// A score of a position for `side`, the side to move there, as lichess writes it in a PGN comment: for White, in
// pawns as in "[%eval 0.17]", or with mate the moves until it, as in "[%eval #-2]" where Black mates in 2.
std::string pgnEval(Score score, Color side);

// A label's mark after a move in PGN: "!!" Brilliant, "!" Great, "?!" Inaccuracy, "?" Mistake and Miss, "??"
// Blunder, "" for the others.
std::string labelMark(Label label);

// What a move gives up, in pawns (knight and bishop 3, rook 5, queen 9): the mover's material before it less what
// the mover is left with after the opponent's best captures straight after it (captures and queen promotions; every
// move while in check, a mate counting as a loss of 100), in all and in pieces other than pawns along the same
// captures. Negative where it wins.
struct Sacrifice {
    int material = 0;
    int pieces = 0;
    bool operator==(const Sacrifice &) const = default;
};
Sacrifice sacrificedMaterial(Board board, Move move);

// The ratings at which Maia-3 scores a game's moves, and a side's scores there for the estimated rating: the sum of
// the log probabilities of its moves, with both players at that rating
inline constexpr std::array<int, 13> ratingGrid{400, 600, 800, 1000, 1200, 1400, 1600, 1800, 2000, 2200, 2400, 2600, 2800};
using RatingCurve = std::array<double, ratingGrid.size()>;

// How likely Maia-3 finds the moves in a position, at each rating of ratingGrid with both players at that rating:
// the likely moves (UCI notation) with their chances, 0 to 1
using MoveChances = std::array<std::vector<std::pair<std::string, double>>, ratingGrid.size()>;

// the chance of a move at a rating, straight between the grid ratings around it, at the nearest end outside the
// grid; 0 where the move is not listed
double moveChance(const MoveChances &chances, int rating, const std::string &move);

// The labels that look beyond the chances a move lost. A move "keeps the chances" if it loses at most 0.02 (Best or
// Excellent); it is "hard to find" if players of the mover's rating play it less than hardToFind of the time, by
// Maia-3. The limits were chosen on 58 rated lichess games of September 2025 (116 players, 800 to 2600), reviewed as
// the game reviews: per player and game there were 1.10 misses, 0.18 great moves and 0.03 brilliant ones.
inline constexpr double hardToFind = 0.20;
// Miss, in place of Inaccuracy, Mistake or Blunder: the opponent's last move, not a book move, lost at least
// missGift, and this one gives back at least half of that, but no more than that plus 0.05.
inline constexpr double missGift = 0.10;
// Great: a move that keeps the chances where Stockfish's best move that does not loses at least greatGap, and the
// moves that keep them are, together, hard to find.
inline constexpr double greatGap = 0.10;
// Brilliant: a hard-to-find move that keeps the chances and gives up a piece (at least 1 in material and 2 in
// pieces, so a knight for two pawns or a rook for a knight, not a pawn), where the best other listed move would
// leave the mover's chances under brilliantWithout percent, and that leaves them at least brilliantAfter percent.
inline constexpr double brilliantWithout = 90;
inline constexpr double brilliantAfter = 45;

// The label of each move whose positions before and after it are evaluated, empty for the others. `evals` holds
// one entry per position, the first, `start`, before the first move. The first `bookMoves` moves are Book. Great
// and Brilliant need Maia-3's chances in each position before a move, read at each side's rating.
std::vector<std::optional<Label>> labelMoves(const std::vector<std::optional<Evaluation>> &evals, const Board &start, const std::vector<Move> &moves,
                                             int bookMoves, const std::vector<MoveChances> &chances = {}, std::array<int, 2> ratings = {});

// Practical chances: what players of the mover's rating get from a position on average, Stockfish's evaluation
// after each move they might play, weighted by how often they play it, by Maia-3. Stockfish's lines and the move
// played leave out some likely moves; practicalMoves are the ones to score as well: the likeliest others at the
// rating, until the scored moves hold practicalCover of Maia-3's chances there, at most practicalMost.
inline constexpr double practicalCover = 0.95;
inline constexpr int practicalMost = 10;
std::vector<std::string> practicalMoves(const MoveChances &chances, int rating, const Evaluation &lines, Move played);

// The mover's practical chances in percent: the mean of the mover's win percent after each scored move, weighted
// by its chance at the rating, among the scored moves. Those are the first moves of `lines` and `extra`, scored for
// the mover, and the move played, scored by `after`, the score of the position after it for the opponent. Empty if
// none of them is among Maia-3's moves.
std::optional<double> practicalChances(const MoveChances &chances, int rating, const Evaluation &lines, const Evaluation &extra, Move played,
                                       Score after);

// the score in centipawns, within ±1000, that has these chances in percent: the inverse of winPercent
Score scoreOfWinPercent(double win);

// A side's rating estimated from its scores: where they peak (between grid ratings, at the top of the parabola
// through the best one and its neighbours), less 110, by which these estimates ran high for 230 lichess players
// from September 2025. Rounded to 10.
int estimatedRating(const RatingCurve &scores);

// fewest moves a side needs for an estimate, and how far off an estimate from one game typically is (the mean
// error on those players) for a side with that many moves or more
inline constexpr int ratingMinMoves = 15;
int ratingError(int moves);

} // namespace chess
