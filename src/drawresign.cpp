#include "drawresign.h"

namespace chess {

DrawOrResign::Verdict DrawOrResign::turn(Score score, int pieces)
{
    const bool lost = score.mate ? score.value < 0 : score.value <= resignScore;
    losing = lost ? losing + 1 : 0;
    level = score.value == 0 ? level + 1 : 0;
    if (losing >= resignTurns)
        return Verdict::Resign;
    if (level >= drawTurns && pieces <= drawPieces) {
        level = 0;
        return Verdict::OfferDraw;
    }
    return Verdict::Play;
}

bool acceptsDraw(Score score, int pieces)
{
    return pieces <= drawPieces && score.value <= 0;
}

int pieceCount(const Board &board)
{
    int count = 0;
    for (int square = 0; square < 64; ++square)
        count += board.at(square) != NoPiece;
    return count;
}

} // namespace chess
