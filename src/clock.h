#pragma once

#include <cstdint>
#include <string>

namespace chess {

// The time left as a clock shows it, cut to the second, as in "3:00", and under 10 s to the tenth, as in "0:09.4";
// no time left shows "0:00.0".
std::string clockFace(int64_t ms);

// The longest reply delay for a move of Maia-3's with `left` ms on its clock and `increment` ms added after it: a 30th of its
// time and three quarters of the increment, at most half its time and at least 10 ms.
int64_t searchBudgetMs(int64_t left, int64_t increment);

// The seconds a lichess player of rating `elo` takes for a move with `clock` seconds left, after `ply` moves of the
// game, with `legalMoves` moves to choose from and in check or not. `z`, a draw from the standard normal
// distribution, spreads the times around the typical one by a factor of e per unit.
double humanMoveSeconds(double clock, int ply, int elo, int legalMoves, bool inCheck, double z);

} // namespace chess
