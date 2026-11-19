#include "clock.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace chess {

std::string clockFace(int64_t ms)
{
    ms = std::max<int64_t>(ms, 0);
    char text[32];
    if (ms < 10000)
        std::snprintf(text, sizeof text, "0:%02d.%d", int(ms / 1000), int(ms / 100 % 10));
    else
        std::snprintf(text, sizeof text, "%d:%02d", int(ms / 60000), int(ms / 1000 % 60));
    return text;
}

int64_t searchBudgetMs(int64_t left, int64_t increment)
{
    return std::max<int64_t>(10, std::min(left / 30 + increment * 3 / 4, left / 2));
}

double humanMoveSeconds(double clock, int ply, int elo, int legalMoves, bool inCheck, double z)
{
    // A least-squares fit of the log of the time on 4,000 lichess games of September 2025 with 1 to 30 minutes for
    // each side, fitted on half and tested on the other half: R² 0.33. A spread of 1 matches the real times' 10th,
    // 50th and 90th percentiles at 3 to 15 minutes better than the fit's error of 1.35, which the clocks' whole
    // seconds widen.
    const double left = std::log(std::max(clock, 0.1));
    const double log = -5.1186 + 0.4353 * left + 0.0093 * left * left + 2.8860 * std::min(ply, 20) / 20 + 0.4127 * (ply < 10) -
                       0.5870 * elo / 1000 + 0.5790 * std::log(legalMoves + 1) + 0.8999 * inCheck;
    return std::exp(log + z);
}

} // namespace chess
