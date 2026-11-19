#pragma once

#include "board.h"
#include "review.h"

namespace chess {

// Draw offers and resigning for the opponent (the bot or Maia-3), from Stockfish's score of the position at each of
// its turns, for it, as lichess-bot (the program that runs engines as lichess accounts) decides them by default. It
// resigns once the score has been resignScore or worse, or a mate against it, at resignTurns of its turns in a row.
// It offers a draw once the score has been 0 at drawTurns of its turns in a row, if there are at most drawPieces
// pieces on the board then, kings and pawns counted; unlike lichess-bot, which offers again at every turn after
// that, it counts its turns again from 0 after an offer.
inline constexpr int resignScore = -1000;
inline constexpr int resignTurns = 3;
inline constexpr int drawTurns = 10;
inline constexpr int drawPieces = 10;

struct DrawOrResign {
    enum class Verdict { Play, OfferDraw, Resign };
    int losing = 0; // its turns in a row so far at resignScore or worse
    int level = 0;  // its turns in a row so far at 0
    // what it does at a turn with this score and number of pieces on the board
    Verdict turn(Score score, int pieces);
};

// Whether the opponent accepts a draw offered where it has this score, with this many pieces on the board: where
// the score is 0 or worse for it, with at most drawPieces pieces. Lichess-bot only accepts where it would offer one.
bool acceptsDraw(Score score, int pieces);

// the pieces on the board, kings and pawns counted
int pieceCount(const Board &board);

} // namespace chess
