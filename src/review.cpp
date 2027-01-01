#include "review.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <map>
#include <set>

namespace chess {

namespace {

constexpr int pieceValues[] = {0, 1, 3, 3, 5, 9, 0};
// lichess's slope of the win percent over centipawns
constexpr double winSlope = 0.00368208;

// a side's material less the other side's, in all and in pieces other than pawns
Sacrifice materialBalance(const Board &board, Color side)
{
    Sacrifice sum;
    for (int sq = 0; sq < 64; ++sq)
        if (const int piece = board.at(sq)) {
            const int value = colorOf(piece) == side ? pieceValues[typeOf(piece)] : -pieceValues[typeOf(piece)];
            sum.material += value;
            if (typeOf(piece) != Pawn)
                sum.pieces += value;
        }
    return sum;
}

// The balance the side to move ends up with by captures and queen promotions, chosen by material, standing pat
// unless in check; in check every move counts, and being mated counts as -100. Alpha-beta, so exact for the full
// window, with the pieces of the captures chosen.
Sacrifice captureBalance(Board &board, int alpha, int beta, int depth)
{
    const Color side = board.sideToMove();
    if (depth >= 12)
        return materialBalance(board, side);
    MoveList list;
    Sacrifice best;
    if (board.inCheck()) {
        best = {-100, -100};
        board.generate(list);
    } else {
        best = materialBalance(board, side);
        if (best.material >= beta)
            return best;
        board.generate(list, true);
        std::sort(list.begin(), list.end(), [&](Move a, Move b) { return pieceValues[typeOf(board.at(a.to))] > pieceValues[typeOf(board.at(b.to))]; });
    }
    alpha = std::max(alpha, best.material);
    for (Move m : list) {
        if (!board.makeMove(m))
            continue;
        const Sacrifice child = captureBalance(board, -beta, -alpha, depth + 1);
        board.unmakeMove();
        if (-child.material > best.material)
            best = {-child.material, -child.pieces};
        alpha = std::max(alpha, best.material);
        if (alpha >= beta)
            break;
    }
    return best;
}

double standardDeviation(const std::vector<double> &values)
{
    double mean = 0;
    for (double v : values)
        mean += v;
    mean /= values.size();
    double sum = 0;
    for (double v : values)
        sum += (v - mean) * (v - mean);
    return std::sqrt(sum / values.size());
}

} // namespace

Evaluation lineAfter(const EngineLine &line)
{
    const Score score = line.score.mate ? Score{true, line.score.value > 0 ? 1 - line.score.value : -line.score.value} : Score{false, -line.score.value};
    return {EngineLine{score, line.moves.empty() ? std::vector<Move>{} : std::vector<Move>(line.moves.begin() + 1, line.moves.end())}};
}

double winPercent(Score score)
{
    const int cp = score.mate ? (score.value > 0 ? 1000 : -1000) : std::clamp(score.value, -1000, 1000);
    return 50 + 50 * std::clamp(2 / (1 + std::exp(-winSlope * cp)) - 1, -1.0, 1.0);
}

double chancesLost(Score before, Score after)
{
    return std::max(0.0, winPercent(before) - (100 - winPercent(after))) / 100;
}

double moveAccuracy(double winBefore, double winAfter)
{
    if (winAfter >= winBefore)
        return 100;
    const double raw = 103.1668100711649 * std::exp(-0.04354415386753951 * (winBefore - winAfter)) - 3.166924740191411;
    // lichess adds 1 for the engine's own imperfection
    return std::clamp(raw + 1, 0.0, 100.0);
}

std::optional<std::array<double, 2>> gameAccuracy(const std::vector<double> &wins, Color firstMover)
{
    if (wins.size() < 2)
        return std::nullopt;
    const std::array<std::optional<double>, 2> sides = accuracyBetween(wins, firstMover, 0, int(wins.size()) - 1);
    if (!sides[White] || !sides[Black])
        return std::nullopt;
    return std::array<double, 2>{*sides[White], *sides[Black]};
}

std::array<std::optional<double>, 2> accuracyBetween(const std::vector<double> &wins, Color firstMover, int from, int to)
{
    const int n = int(wins.size());
    if (n < 2)
        return {};

    // the swing of the chances in a window around each move, the first windows repeated at the start so each
    // move has one
    const int size = std::clamp((n - 1) / 10, 2, 8);
    std::vector<double> weights;
    for (int i = 0; i < std::min(size, n) - 2; ++i)
        weights.push_back(std::clamp(standardDeviation({wins.begin(), wins.begin() + size}), 0.5, 12.0));
    for (int i = 0; i + size <= n; ++i)
        weights.push_back(std::clamp(standardDeviation({wins.begin() + i, wins.begin() + i + size}), 0.5, 12.0));

    // per side: the weighted mean and the harmonic mean of its move accuracies, values below 1 counting as 1
    std::array<double, 2> weighted{}, weightSum{}, inverseSum{};
    std::array<int, 2> count{};
    for (int i = std::max(0, from); i < std::min(to, n - 1); ++i) {
        const Color mover = i % 2 == 0 ? firstMover : opposite(firstMover);
        const double accuracy = mover == White ? moveAccuracy(wins[i], wins[i + 1]) : moveAccuracy(100 - wins[i], 100 - wins[i + 1]);
        weighted[mover] += accuracy * weights[i];
        weightSum[mover] += weights[i];
        inverseSum[mover] += 1 / std::max(1.0, accuracy);
        ++count[mover];
    }
    std::array<std::optional<double>, 2> result;
    for (Color c : {White, Black})
        if (count[c] > 0)
            result[c] = (weighted[c] / weightSum[c] + count[c] / inverseSum[c]) / 2;
    return result;
}

namespace {

// how many queens, rooks, bishops and knights there are
int majorsAndMinors(const Board &board)
{
    int count = 0;
    for (int sq = 0; sq < 64; ++sq)
        count += board.at(sq) && typeOf(board.at(sq)) != Pawn && typeOf(board.at(sq)) != King;
    return count;
}

// fewer than 4 pieces of a side on its first rank, as once its pieces are developed
bool backRankSparse(const Board &board)
{
    int white = 0, black = 0;
    for (int file = 0; file < 8; ++file) {
        white += board.at(file) && colorOf(board.at(file)) == White;
        black += board.at(56 + file) && colorOf(board.at(56 + file)) == Black;
    }
    return white < 4 || black < 4;
}

// lichess's score of a 2x2 block of squares, its lower rank `y` from 1, holding `white` and `black` pieces
int mixingScore(int y, int white, int black)
{
    switch (white) {
    case 0:
        switch (black) {
        case 1: return 1 + y;
        case 2: return y < 6 ? 2 + (6 - y) : 0;
        case 3:
        case 4: return y < 7 ? 3 + (7 - y) : 0;
        default: return 0;
        }
    case 1:
        switch (black) {
        case 0: return 1 + (8 - y);
        case 1: return 5 + std::abs(4 - y);
        case 2: return 4 + (7 - y);
        case 3: return 5 + (7 - y);
        default: return 0;
        }
    case 2:
        switch (black) {
        case 0: return y > 2 ? 2 + (y - 2) : 0;
        case 1: return 4 + (y - 1);
        case 2: return 7;
        default: return 0;
        }
    case 3:
        switch (black) {
        case 0: return y > 1 ? 3 + (y - 1) : 0;
        case 1: return 5 + (y - 1);
        default: return 0;
        }
    case 4: return black == 0 && y > 1 ? 3 + (y - 1) : 0;
    default: return 0;
    }
}

// how far the two sides' pieces are mixed together: the scores of the 49 blocks of 2x2 squares
int mixedness(const Board &board)
{
    int sum = 0;
    for (int y = 0; y < 7; ++y)
        for (int x = 0; x < 7; ++x) {
            int count[2] = {};
            for (int sq : {y * 8 + x, y * 8 + x + 1, y * 8 + x + 8, y * 8 + x + 9})
                if (board.at(sq))
                    ++count[colorOf(board.at(sq))];
            sum += mixingScore(y + 1, count[White], count[Black]);
        }
    return sum;
}

} // namespace

Phases gamePhases(Board board, const std::vector<Move> &moves)
{
    std::optional<int> middlegame, endgame;
    for (int i = 0;; ++i) {
        const int pieces = majorsAndMinors(board);
        if (!middlegame && (pieces <= 10 || backRankSparse(board) || mixedness(board) > 150))
            middlegame = i;
        if (pieces <= 6) {
            endgame = i;
            break;
        }
        if (i == int(moves.size()))
            break;
        board.makeMove(moves[size_t(i)]);
    }
    if (middlegame && endgame && *middlegame >= *endgame)
        middlegame.reset();
    return {middlegame, endgame};
}

std::array<std::pair<int, int>, 3> phaseMoves(const Phases &phases, int moves)
{
    const int end = phases.endgame.value_or(moves);
    const int middle = phases.middlegame.value_or(end);
    return {{{0, middle}, {middle, end}, {end, moves}}};
}

Label classify(double lost, bool engineChoice)
{
    if (engineChoice || lost <= 0)
        return Label::Best;
    if (lost <= 0.02)
        return Label::Excellent;
    if (lost <= 0.05)
        return Label::Good;
    if (lost <= 0.10)
        return Label::Inaccuracy;
    if (lost <= 0.20)
        return Label::Mistake;
    return Label::Blunder;
}

std::string pgnEval(Score score, Color side)
{
    const int value = side == White ? score.value : -score.value;
    if (score.mate)
        return "[%eval #" + std::to_string(value) + ']';
    // pawns with one decimal, or two where the second is not 0
    const int cents = std::abs(value) % 100;
    std::string text = (value < 0 ? "-" : "") + std::to_string(std::abs(value) / 100) + '.';
    text += cents % 10 == 0 ? std::to_string(cents / 10) : (cents < 10 ? "0" : "") + std::to_string(cents);
    return "[%eval " + text + ']';
}

std::string labelMark(Label label)
{
    switch (label) {
    case Label::Brilliant:
        return "!!";
    case Label::Great:
        return "!";
    case Label::Tricky:
        return "!?";
    case Label::Inaccuracy:
        return "?!";
    case Label::Mistake:
    case Label::Miss:
        return "?";
    case Label::Blunder:
        return "??";
    default:
        return {};
    }
}

Sacrifice sacrificedMaterial(Board board, Move move)
{
    const Sacrifice before = materialBalance(board, board.sideToMove());
    board.makeMove(move);
    // the opponent's balance after its captures is the negative of the mover's
    const Sacrifice after = captureBalance(board, -1000, 1000, 0);
    return {before.material + after.material, before.pieces + after.pieces};
}

namespace {

// a piece a line takes, where, whether the other side takes back there later in the line, and whether it moved
// there in the line
struct Piece {
    PieceType type;
    int square;
    bool takenBack = false;
    bool moved = false;
};
using Pieces = std::vector<Piece>;

int value(const Pieces &pieces)
{
    int sum = 0;
    for (const Piece &piece : pieces)
        sum += pieceValues[piece.type];
    return sum;
}

// what a line does from `board` for `side`: the balance after its first `plies` moves, and the captures right after
// them, then the captures after those played out; the pieces taken along those moves, by `side` and by the other side
struct Outcome {
    int balance = 0;
    Pieces taken[2];
    bool promotes = false;
    // what `side` takes less what the other side takes
    int net() const { return value(taken[0]) - value(taken[1]); }
};

Outcome playOut(Board board, const std::vector<Move> &line, int plies, Color side)
{
    Outcome out;
    const Board start = board;
    const auto play = [&](Move m) {
        const int square = m.flags & EnPassant ? makeSquare(fileOf(m.to), rankOf(m.from)) : m.to;
        const PieceType type = typeOf(board.at(square));
        const bool moved = start.at(square) != board.at(square);
        const bool mine = board.sideToMove() == side;
        if (!board.makeMove(m))
            return false;
        if (m.isCapture()) {
            for (Piece &piece : out.taken[mine ? 1 : 0])
                if (piece.square == square)
                    piece.takenBack = true;
            out.taken[mine ? 0 : 1].push_back({type, square, false, moved});
        }
        if (m.promotion != NoPiece)
            out.promotes = true;
        return true;
    };
    for (int i = 0; i < int(line.size()) && (i < plies || line[i].isCapture()); ++i)
        if (!play(line[i]))
            break;
    const int settled = captureBalance(board, -1000, 1000, 0).material;
    out.balance = board.sideToMove() == side ? settled : -settled;

    // the captures that get there, each one a move that keeps the balance
    for (int k = 0; k < 12; ++k) {
        const bool check = board.inCheck();
        const int value = captureBalance(board, -1000, 1000, 0).material;
        if (!check && value == materialBalance(board, board.sideToMove()).material)
            break;
        MoveList list;
        board.generate(list, !check);
        bool played = false;
        for (Move m : list) {
            Board next = board;
            if (next.makeMove(m) && -captureBalance(next, -1000, 1000, 0).material == value) {
                played = play(m);
                break;
            }
        }
        if (!played)
            break;
    }
    return out;
}

// a reason with the pieces won and given, less those that trade evenly: of the same value, on the same square first;
// without the square of a piece taken back there or that moved there in the line
Reason withPieces(Reason::Kind kind, const std::string &move, Pieces won, const Pieces &given, bool exact)
{
    Reason reason{kind, 0, move, {}, {}, exact};
    for (const Piece &piece : given) {
        const int worth = pieceValues[piece.type];
        auto same = std::find_if(won.begin(), won.end(), [&](const Piece &p) { return pieceValues[p.type] == worth && p.square == piece.square; });
        if (same == won.end())
            same = std::find_if(won.begin(), won.end(), [&](const Piece &p) { return pieceValues[p.type] == worth; });
        if (same != won.end())
            won.erase(same);
        else
            reason.given.push_back(piece.type);
    }
    for (const Piece &piece : won)
        reason.won.push_back({piece.type, piece.takenBack || piece.moved ? -1 : piece.square});
    return reason;
}

// a capture or a check
bool forcing(Board board, Move move)
{
    return move.isCapture() || (board.makeMove(move) && board.inCheck());
}

// a balance that holds a mate the captures ran into
bool holdsMate(int balance) { return std::abs(balance) >= 50; }

// What `move` from `board` threatens, by Stockfish's lines `threat` in threatPosition after it: a mate, or at least
// threatGain in material by a line that takes something and does not start with a capture the mover could make
// before the move. A capture's threats are not told.
Reason threatOf(Board board, Move move, const Evaluation *threat)
{
    using Kind = Reason::Kind;
    if (move.isCapture() || !threat || threat->empty() || (*threat)[0].moves.empty())
        return {};
    const Color side = board.sideToMove();
    Board played = board;
    played.makeMove(move);
    const int moved = materialBalance(played, side).material;
    const EngineLine &t = (*threat)[0];
    Board flipped = played;
    flipped.makeNullMove();
    if (t.score.mate)
        return t.score.value > 0 ? Reason{Kind::ThreatensMate, t.score.value, flipped.san(t.moves[0])} : Reason{};
    const Outcome out = playOut(flipped, t.moves, reasonPlies, side);
    const int gain = out.balance - moved;
    if (holdsMate(out.balance) || gain < threatGain || out.taken[0].empty())
        return {};
    // not a capture the mover could make before the move
    const Move first = t.moves[0];
    if (first.isCapture() && board.at(first.to) == played.at(first.to))
        for (Move m : board.legalMoves())
            if (m.from == first.from && m.to == first.to && m.promotion == first.promotion)
                return {};
    return withPieces(Kind::Threatens, flipped.san(first), out.taken[0], out.taken[1], !out.promotes && out.net() == gain);
}

} // namespace

std::optional<Board> threatPosition(Board board, Move move)
{
    board.makeMove(move);
    if (board.inCheck() || board.result() != Result::Ongoing)
        return std::nullopt;
    board.makeNullMove();
    return board;
}

Reason explainMove(const Board &board, Move move, Label label, const Evaluation &before, const Evaluation &after, const Evaluation *threat)
{
    using Kind = Reason::Kind;
    if (label == Label::Book || before.empty() || after.empty())
        return {};
    const Color side = board.sideToMove();
    Board start = board;
    Board played = board;
    played.makeMove(move);
    const EngineLine &best = before[0], &reply = after[0];
    const bool mated = best.score.mate && best.score.value <= 0;
    const bool mates = reply.score.mate && reply.score.value <= 0;

    // mates
    const bool good = label <= Label::Good;
    if (reply.score.mate && reply.score.value > 0) {
        if (good || mated || reply.moves.empty())
            return {};
        return {Kind::AllowsMate, reply.score.value, played.san(reply.moves[0])};
    }
    if (!good && best.score.mate && best.score.value > 0 && !mates && !best.moves.empty())
        return {Kind::MissesMate, best.score.value, start.san(best.moves[0])};
    if (mates) {
        if (good && reply.score.value < 0)
            return {Kind::ForcesMate, -reply.score.value};
        return {};
    }

    // a perpetual check missed: a level line of at least three checks by the mover and no other moves of the mover
    if (label >= Label::Inaccuracy && !best.score.mate && best.score.value == 0 && !reply.score.mate && reply.score.value >= 100 &&
        best.moves.size() >= 5) {
        Board line = board;
        bool checks = true;
        for (size_t i = 0; i < best.moves.size() && checks; ++i)
            checks = line.makeMove(best.moves[i]) && (i % 2 || line.inCheck());
        if (checks)
            return {Kind::MissesDraw, 0, start.san(best.moves[0])};
    }

    // material lost or missed
    const int moved = materialBalance(played, side).material;
    if (label >= Label::Inaccuracy) {
        const Outcome bestOut = playOut(board, best.moves, reasonPlies, side);
        const Outcome replyOut = playOut(played, reply.moves, reasonPlies - 1, side);
        if (holdsMate(bestOut.balance) || holdsMate(replyOut.balance) || bestOut.balance - replyOut.balance < 1)
            return {};
        const int lost = materialBalance(board, side).material - replyOut.balance;
        const int missed = bestOut.balance - materialBalance(board, side).material;
        if (lost >= 1 && lost >= missed && missed >= -1) {
            if (reply.moves.empty())
                return {};
            if (lost >= 2 || forcing(played, reply.moves[0])) {
                const bool exact = !replyOut.promotes && -replyOut.net() == moved - replyOut.balance;
                Reason reason = withPieces(Kind::Allows, played.san(reply.moves[0]), replyOut.taken[1], replyOut.taken[0], exact);
                if (reply.moves[0].isCapture() && exact && reason.won.size() == 1 && reason.given.empty() &&
                    reason.won[0] == std::pair(replyOut.taken[1][0].type, replyOut.taken[1][0].square))
                    reason.kind = Kind::Hangs;
                return reason;
            }
        }
        if (missed >= 1 && missed >= lost && !best.moves.empty() && forcing(board, best.moves[0])) {
            const bool exact = !bestOut.promotes && bestOut.net() == missed;
            Reason reason = withPieces(Kind::MissedWin, start.san(best.moves[0]), bestOut.taken[0], bestOut.taken[1], exact);
            // none that the played line takes as well: a piece of the same type, a pawn on the same square
            Pieces taken = replyOut.taken[0];
            if (move.isCapture())
                taken.push_back({typeOf(board.at(move.flags & EnPassant ? makeSquare(fileOf(move.to), rankOf(move.from)) : move.to)), move.to});
            for (const Piece &piece : bestOut.taken[0])
                for (const Piece &other : taken)
                    if (piece.type == other.type && (piece.type != Pawn || piece.square == other.square))
                        return {};
            const Move last = board.lastMove();
            if (!last.isNull() && last.isCapture() && best.moves[0].isCapture() && best.moves[0].to == last.to && exact && reason.won.size() == 1 &&
                reason.given.empty() && reason.won[0] == std::pair(bestOut.taken[0][0].type, bestOut.taken[0][0].square))
                reason.kind = Kind::MissedRecapture;
            return reason;
        }
        return {};
    }

    // threats
    return good ? threatOf(board, move, threat) : Reason{};
}

bool mayBeTricky(const Board &board, Move move, const MoveChances &chances, int rating, Score after, double practicalAfter)
{
    if (moveChance(chances, rating, uciName(move)) >= hardToFind || winPercent(after) - practicalAfter < trickyGap)
        return false;
    const int ahead = board.sideToMove() == White ? rankOf(move.to) - rankOf(move.from) : rankOf(move.from) - rankOf(move.to);
    if (typeOf(board.at(move.from)) != Pawn && ahead < 0 && !move.isCapture())
        return false;
    const Move last = board.lastMove();
    return !(move.isCapture() && !last.isNull() && last.isCapture() && last.to == move.to);
}

namespace {

// a move that gives up a piece: at least 1 in material and 2 in pieces
bool givesUpPiece(const Board &board, Move move)
{
    const Sacrifice given = sacrificedMaterial(board, move);
    return given.material >= 1 && given.pieces >= 2;
}

// The listed lines around `move`: the moves known to keep the chances (losing at most 0.02 against the best line),
// `move` first; the first line that does not and what it loses; and the best line other than `move`'s
struct Alternatives {
    std::vector<Move> keeping;
    const EngineLine *next = nullptr;
    double nextLoss = 0;
    const EngineLine *other = nullptr;
};

Alternatives alternatives(const Evaluation &before, Move move)
{
    Alternatives out{{move}};
    const double bestWin = winPercent(before.front().score);
    for (const EngineLine &line : before) {
        const double loss = std::max(0.0, bestWin - winPercent(line.score)) / 100;
        if (line.moves.empty())
            continue;
        if (line.moves[0] != move && !out.other)
            out.other = &line;
        if (loss <= 0.02) {
            if (line.moves[0] != move)
                out.keeping.push_back(line.moves[0]);
        } else if (!out.next) {
            out.next = &line;
            out.nextLoss = loss;
        }
    }
    return out;
}

// What makes a move tricky, as bits: 1 it gives up a piece, 2 it threatens mate, 4 it threatens material. Where its
// threats are not searched yet, a move other than a capture threatens both if `unknownThreatens`, else nothing.
int tricks(const Board &board, Move move, const Evaluation *threat, bool unknownThreatens)
{
    const int given = givesUpPiece(board, move) ? 1 : 0;
    if (!threat && !move.isCapture())
        return given | (unknownThreatens ? 6 : 0);
    const Reason::Kind kind = threatOf(board, move, threat).kind;
    return given | (kind == Reason::Kind::ThreatensMate ? 2 : kind == Reason::Kind::Threatens ? 4 : 0);
}

// The label of the move from position i, `board`: by the chances it lost, then by what the opponent's move before
// it lost (unless that was a book move) and by Maia-3's chances in the position, the opponent's practical chances
// after the move and the threats after the move and after the best move, if given
std::optional<Label> moveLabel(const std::vector<std::optional<Evaluation>> &evals, size_t i, const Board &board, Move move, bool book,
                               bool afterBook, const MoveChances *chances, int rating, std::optional<double> practicalAfter,
                               const Evaluation *threat, const Evaluation *bestThreat)
{
    const std::optional<Evaluation> &before = evals[i], &after = evals[i + 1];
    if (!before || !after || before->empty() || after->empty())
        return std::nullopt;
    if (book)
        return Label::Book;
    const EngineLine &best = before->front();
    const double lost = chancesLost(best.score, after->front().score);
    const Label label = classify(lost, !best.moves.empty() && best.moves[0] == move);

    // giving back what the opponent's last move gave away
    if (label >= Label::Inaccuracy && i > 0 && !afterBook && evals[i - 1] && !evals[i - 1]->empty()) {
        const double gift = chancesLost(evals[i - 1]->front().score, best.score);
        if (gift >= missGift && lost >= gift / 2 && lost <= gift + 0.05)
            return Label::Miss;
    }
    // what the move does that the best move does not
    if (chances && practicalAfter && (label == Label::Good || label == Label::Inaccuracy) && !best.moves.empty() &&
        mayBeTricky(board, move, *chances, rating, after->front().score, *practicalAfter) &&
        (tricks(board, move, threat, false) & ~tricks(board, best.moves[0], bestThreat, true)))
        return Label::Tricky;
    if (label > Label::Excellent || !chances)
        return label;

    // the moves known to keep the chances, what the best of the other listed moves loses, and the chances the best
    // listed move other than this one leaves
    const Alternatives others = alternatives(*before, move);
    const double winAfter = 100 - winPercent(after->front().score);
    if (moveChance(*chances, rating, uciName(move)) < hardToFind && others.other && winPercent(others.other->score) < brilliantWithout &&
        winAfter >= brilliantAfter && givesUpPiece(board, move))
        return Label::Brilliant;
    double found = 0;
    for (Move m : others.keeping)
        found += moveChance(*chances, rating, uciName(m));
    if (others.next && others.nextLoss >= greatGap && found < hardToFind)
        return Label::Great;
    return label;
}

} // namespace

Standing standing(double win)
{
    return win >= winningChances         ? Standing::Winning
           : win >= betterChances        ? Standing::Better
           : win > 100 - betterChances   ? Standing::Level
           : win > 100 - winningChances  ? Standing::Worse
                                         : Standing::Losing;
}

namespace {

// a piece's worth against another: the king's more than any
int worth(PieceType type) { return type == King ? 100 : pieceValues[type]; }

constexpr int steps[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};

// the squares of the pieces of `by` that attack `square`
std::vector<int> attackers(const Board &board, int square, Color by)
{
    static constexpr int jumps[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
    std::vector<int> out;
    const int file = fileOf(square), rank = rankOf(square);
    const auto is = [&](int f, int r, PieceType type) {
        if (f < 0 || f > 7 || r < 0 || r > 7)
            return false;
        const int piece = board.at(makeSquare(f, r));
        if (piece && colorOf(piece) == by && typeOf(piece) == type)
            out.push_back(makeSquare(f, r));
        return true;
    };
    // pawns, knights, the king
    for (int df : {-1, 1})
        is(file + df, by == White ? rank - 1 : rank + 1, Pawn);
    for (auto [df, dr] : jumps)
        is(file + df, rank + dr, Knight);
    for (auto [df, dr] : steps)
        is(file + df, rank + dr, King);
    // along the lines, the first piece on each
    for (auto [df, dr] : steps) {
        const bool straight = df == 0 || dr == 0;
        for (int f = file + df, r = rank + dr; f >= 0 && f < 8 && r >= 0 && r < 8; f += df, r += dr) {
            const int piece = board.at(makeSquare(f, r));
            if (!piece)
                continue;
            if (colorOf(piece) == by && (typeOf(piece) == Queen || typeOf(piece) == (straight ? Rook : Bishop)))
                out.push_back(makeSquare(f, r));
            break;
        }
    }
    return out;
}

// whether the piece on `square` can be taken for gain: attacked and undefended, or attacked by a piece worth less
bool enPrise(const Board &board, int square)
{
    const int piece = board.at(square);
    if (!piece)
        return false;
    const std::vector<int> by = attackers(board, square, opposite(colorOf(piece)));
    if (by.empty())
        return false;
    if (attackers(board, square, colorOf(piece)).empty())
        return true;
    int least = worth(King);
    for (int sq : by)
        least = std::min(least, worth(typeOf(board.at(sq))));
    return least < worth(typeOf(piece));
}

// a pawn with none of the opponent's ahead of it on its file or the files beside it
bool passedPawn(const Board &board, int square)
{
    const int piece = board.at(square);
    if (!piece || typeOf(piece) != Pawn)
        return false;
    const Color side = colorOf(piece);
    const int theirs = makePiece(opposite(side), Pawn), ahead = side == White ? 1 : -1;
    for (int f = std::max(0, fileOf(square) - 1); f <= std::min(7, fileOf(square) + 1); ++f)
        for (int r = rankOf(square) + ahead; r >= 0 && r < 8; r += ahead)
            if (board.at(makeSquare(f, r)) == theirs)
                return false;
    return true;
}

int distance(int a, int b) { return std::max(std::abs(fileOf(a) - fileOf(b)), std::abs(rankOf(a) - rankOf(b))); }

// the fewest king moves from `square` to any of `squares`, 99 for none
int nearest(const std::vector<int> &squares, int square)
{
    int least = 99;
    for (int sq : squares)
        least = std::min(least, distance(square, sq));
    return least;
}

// the squares a bishop on `square` reaches
int bishopReach(const Board &board, int square)
{
    const Color side = colorOf(board.at(square));
    int count = 0;
    for (auto [df, dr] : steps) {
        if (df == 0 || dr == 0)
            continue;
        for (int f = fileOf(square) + df, r = rankOf(square) + dr; f >= 0 && f < 8 && r >= 0 && r < 8; f += df, r += dr) {
            const int piece = board.at(makeSquare(f, r));
            if (!piece || colorOf(piece) != side)
                ++count;
            if (piece)
                break;
        }
    }
    return count;
}

// the legal move in `board` with the squares and promotion of `move`, null if there is none
Move legalLike(Board board, Move move)
{
    for (Move m : board.legalMoves())
        if (m.from == move.from && m.to == move.to && m.promotion == move.promotion)
            return m;
    return {};
}

// the moves of `line` that can be played from `board`, up to the first that cannot
std::vector<Move> playable(Board board, const std::vector<Move> &line)
{
    std::vector<Move> out;
    for (Move m : line) {
        const Move legal = legalLike(board, m);
        if (legal.isNull())
            break;
        board.makeMove(legal);
        out.push_back(legal);
    }
    return out;
}

bool canCastle(Board board)
{
    for (Move m : board.legalMoves())
        if (m.flags & Castling)
            return true;
    return false;
}

// whether the side to move's two rooks are on its first rank with nothing between them
bool rooksConnected(const Board &board, Color side)
{
    const int rank = side == White ? 0 : 7;
    std::vector<int> files;
    for (int f = 0; f < 8; ++f)
        if (board.at(makeSquare(f, rank)) == makePiece(side, Rook))
            files.push_back(f);
    if (files.size() != 2)
        return false;
    for (int f = files[0] + 1; f < files[1]; ++f)
        if (board.at(makeSquare(f, rank)))
            return false;
    return true;
}

// The moves of `line` from `board` from `first` on, up to the mover's second after it where there are two, else the
// first: the mover's moves at `first` + 1 and + 3. In SAN, the first with its number and White's with theirs; empty
// without one of the mover's.
std::vector<std::string> numberedLine(Board board, const std::vector<Move> &line, size_t first)
{
    if (line.size() < first + 2)
        return {};
    const size_t last = line.size() >= first + 4 ? first + 3 : first + 1;
    std::vector<std::string> out;
    for (size_t i = 0; i <= last; ++i) {
        if (i >= first) {
            const std::string number = std::to_string(board.fullmoveNumber());
            const std::string san = board.san(line[i]);
            out.push_back(board.sideToMove() == White ? number + ". " + san : i == first ? number + "... " + san : san);
        }
        board.makeMove(line[i]);
    }
    return out;
}

} // namespace

Motif moveMotif(const Board &board, Move move)
{
    const Color mover = board.sideToMove(), other = opposite(mover);
    // a piece taken that has no defender
    if (const int taken = board.at(move.to); taken && typeOf(taken) != Pawn && attackers(board, move.to, other).empty())
        return Motif::HangingPiece;
    Board after = board;
    if (!after.makeMove(move) || enPrise(after, move.to))
        return Motif::None;
    const PieceType type = typeOf(after.at(move.to));
    // the opponent's pieces the moved piece attacks that are the king or can be taken for gain
    int targets = 0;
    for (int sq = 0; sq < 64; ++sq) {
        const int piece = after.at(sq);
        if (!piece || colorOf(piece) != other || typeOf(piece) == Pawn)
            continue;
        const std::vector<int> by = attackers(after, sq, mover);
        if (std::find(by.begin(), by.end(), move.to) != by.end() &&
            (typeOf(piece) == King || attackers(after, sq, other).empty() || worth(typeOf(piece)) > worth(type)))
            ++targets;
    }
    if (targets >= 2)
        return Motif::Fork;
    // along each of the moved piece's lines, the first two pieces, where both are the opponent's
    for (auto [df, dr] : steps) {
        const bool straight = df == 0 || dr == 0;
        if (type != Queen && type != (straight ? Rook : Bishop))
            continue;
        std::vector<int> found;
        for (int f = fileOf(move.to) + df, r = rankOf(move.to) + dr; f >= 0 && f < 8 && r >= 0 && r < 8 && found.size() < 2; f += df, r += dr)
            if (const int piece = after.at(makeSquare(f, r))) {
                if (colorOf(piece) != other)
                    break;
                found.push_back(makeSquare(f, r));
            }
        if (found.size() < 2)
            continue;
        const PieceType front = typeOf(after.at(found[0])), back = typeOf(after.at(found[1]));
        if (front != King && worth(back) > worth(front))
            return Motif::Pin;
        if (worth(front) > worth(back) && (attackers(after, found[1], other).empty() || worth(back) > worth(type)))
            return Motif::Skewer;
    }
    return Motif::None;
}

std::vector<Deed> moveDeeds(const Board &board, Move move, const EngineLine &after, const EngineLine *threat, const EngineLine *opponentThreat)
{
    using Kind = Deed::Kind;
    const Color side = board.sideToMove(), other = opposite(side);
    Board played = board;
    if (!played.makeMove(move))
        return {};
    const PieceType type = typeOf(board.at(move.from)), now = typeOf(played.at(move.to));
    const bool castles = move.flags & Castling;
    std::vector<std::pair<int, Deed>> found; // by priority
    const auto add = [&](int priority, Deed deed) { found.push_back({priority, std::move(deed)}); };

    // a promotion; a capture taking back, winning or trading
    if (move.promotion != NoPiece)
        add(0, {Kind::Promotes, PieceType(move.promotion)});
    if (move.isCapture()) {
        const int square = move.flags & EnPassant ? makeSquare(fileOf(move.to), rankOf(move.from)) : move.to;
        const PieceType taken = typeOf(board.at(square));
        const Move last = board.lastMove();
        std::vector<Move> line{move};
        const std::vector<Move> rest = playable(played, after.moves);
        line.insert(line.end(), rest.begin(), rest.end());
        const Outcome out = playOut(board, line, reasonPlies, side);
        const int gain = out.balance - materialBalance(board, side).material;
        // a recapture of a piece worth no more than the one it took
        int lost = -1;
        if (!last.isNull() && last.isCapture() && last.to == move.to) {
            Board prior = board;
            prior.unmakeMove();
            lost = pieceValues[typeOf(prior.at(last.flags & EnPassant ? makeSquare(fileOf(last.to), rankOf(last.from)) : last.to))];
        }
        if (lost >= pieceValues[taken]) {
            add(1, {Kind::TakesBack, taken});
        } else if (!holdsMate(out.balance) && gain >= 1) {
            // the piece the move takes last, so that pieces traded later are the ones left out
            Pieces won = out.taken[0];
            for (Piece &piece : won)
                if (piece.square == square)
                    piece.takenBack = true;
            std::stable_partition(won.begin(), won.end(), [&](const Piece &piece) { return piece.square != square; });
            const Reason material = withPieces(Reason::Kind::None, {}, won, out.taken[1], !out.promotes && out.net() == gain);
            Deed deed{Kind::Wins};
            deed.won = material.won;
            deed.given = material.given;
            deed.exact = material.exact;
            add(2, deed);
        } else if (!holdsMate(out.balance) && gain == 0 && move.promotion == NoPiece && pieceValues[type] == pieceValues[taken] && !out.taken[1].empty() &&
                   out.taken[1][0].square == move.to) {
            add(3, {Kind::Trades, type, taken});
        }
    } else if (played.inCheck()) {
        // a check winning by the captures of the line after it
        std::vector<Move> line{move};
        const std::vector<Move> rest = playable(played, after.moves);
        line.insert(line.end(), rest.begin(), rest.end());
        const Outcome out = playOut(board, line, reasonPlies, side);
        const int gain = out.balance - materialBalance(board, side).material;
        // more than the mover's first capture after the reply would win, made before the check
        int before = INT_MIN;
        if (rest.size() >= 2 && rest[1].isCapture()) {
            Board answered = played;
            answered.makeMove(rest[0]);
            const Move earlier = legalLike(board, rest[1]);
            if (!earlier.isNull() && board.at(rest[1].to) == answered.at(rest[1].to))
                before = playOut(board, {earlier}, 1, side).balance - materialBalance(board, side).material;
        }
        if (!holdsMate(out.balance) && gain >= 1 && gain > before) {
            const Reason material = withPieces(Reason::Kind::None, {}, out.taken[0], out.taken[1], !out.promotes && out.net() == gain);
            Deed deed{Kind::Wins};
            deed.won = material.won;
            deed.given = material.given;
            deed.exact = material.exact;
            add(2, deed);
        }
    }

    // a mate the capture threatens, unless `after` takes the moved piece next
    const bool takenNext = !after.moves.empty() && after.moves[0].to == move.to && after.moves[0].isCapture();
    if (move.isCapture() && !takenNext && threat && threat->score.mate && threat->score.value > 0 && !threat->moves.empty()) {
        Board flipped = played;
        flipped.makeNullMove();
        add(3, {Kind::ThreatensMate, NoPiece, NoPiece, -1, flipped.san(threat->moves[0]), threat->score.value});
    }

    // against what the opponent threatened
    if (opponentThreat && !opponentThreat->moves.empty() && !board.inCheck()) {
        Board flipped = board;
        flipped.makeNullMove();
        const EngineLine &t = *opponentThreat;
        const Move first = t.moves[0];
        const std::string name = Board(flipped).san(first);
        const Move again = legalLike(played, first);
        // whether Stockfish's line after the move starts with the threat's move, or takes on `square` in the
        // opponent's next two moves
        const bool still = !after.moves.empty() && after.moves[0].from == first.from && after.moves[0].to == first.to;
        const auto takenOn = [&](int square) {
            for (size_t i = 0; i < after.moves.size() && i < 3; i += 2)
                if (after.moves[i].to == square && after.moves[i].isCapture())
                    return true;
            return false;
        };
        const Outcome out = playOut(flipped, t.moves, reasonPlies, other);
        const int gain = out.balance - materialBalance(flipped, other).material;
        const bool takes = first.isCapture() && (t.score.mate ? t.score.value > 0 : !holdsMate(out.balance) && gain >= 1) && !out.taken[0].empty();
        const auto has = [&](Kind kind) { return std::any_of(found.begin(), found.end(), [&](const auto &f) { return f.second.kind == kind; }); };
        const bool stopsMate = t.score.mate && t.score.value > 0 && !(after.score.mate && after.score.value > 0);
        if (still && !t.score.mate) {
            // not stopped
        } else if (t.score.mate && t.score.value <= 2) {
            if (stopsMate)
                add(4, {Kind::Stops, NoPiece, NoPiece, -1, name, t.score.value});
        } else if (takes && move.from == out.taken[0][0].square && move.to != first.from) {
            if (!enPrise(played, move.to) && !takenOn(move.to))
                add(5, {Kind::Saves, out.taken[0][0].type});
        } else if (t.score.mate) {
            if (stopsMate)
                add(4, {Kind::Stops, NoPiece, NoPiece, -1, name, t.score.value});
        } else if (move.to == first.from) {
            // the threatening piece taken: a stop told for an even trade or a capture that wins nothing and is not taken next
            if (takes && !has(Kind::TakesBack) && !has(Kind::Wins) && (has(Kind::Trades) || !takenNext))
                add(7, {Kind::Stops, NoPiece, NoPiece, -1, name});
        } else if (played.inCheck()) {
            // a check stops every threat for a move
        } else if (takes) {
            const Piece target = out.taken[0][0];
            if (takenOn(target.square)) {
                // not stopped
            } else if (played.at(target.square) == board.at(target.square) &&
                       attackers(played, target.square, side).size() > attackers(board, target.square, side).size()) {
                add(6, {Kind::Defends, target.type, NoPiece, target.square});
            } else {
                // the capture no longer possible, or no longer winning by the captures after it
                bool stopped = again.isNull();
                if (!stopped) {
                    const Outcome now = playOut(played, {again}, 1, other);
                    stopped = !holdsMate(now.balance) && now.balance - materialBalance(played, other).material < 1;
                }
                if (stopped)
                    add(7, {Kind::Stops, NoPiece, NoPiece, -1, name});
            }
        } else if (!move.isCapture() && winPercent(t.score) - winPercent(after.score) >= 10) {
            // a strong move no longer possible, or whose piece can now be taken where it goes
            bool stopped = again.isNull();
            if (!stopped) {
                Board there = played, before = flipped;
                there.makeMove(again);
                before.makeMove(first);
                stopped = enPrise(there, first.to) && !enPrise(before, first.to);
            }
            if (stopped)
                add(7, {Kind::Stops, NoPiece, NoPiece, -1, name});
        }
    }

    // a pin by the moved piece: the opponent's piece in front of a more valuable one, the king or one worth more than
    // the moved piece, where the piece in front has a move off the line
    if (!castles && !takenNext && (now == Bishop || now == Rook || now == Queen)) {
        int pinned = -1, behind = -1;
        MoveList replies;
        played.generate(replies);
        // whether the piece on `sq` has a move off the line of (df, dr) through it
        const auto offLine = [&](int sq, int df, int dr) {
            return std::any_of(replies.begin(), replies.end(), [&](Move m) {
                return m.from == sq && (fileOf(m.to) - fileOf(sq)) * dr != (rankOf(m.to) - rankOf(sq)) * df;
            });
        };
        for (auto [df, dr] : steps) {
            const bool straight = df == 0 || dr == 0;
            if ((now == Bishop && straight) || (now == Rook && !straight))
                continue;
            int front = -1;
            for (int f = fileOf(move.to) + df, r = rankOf(move.to) + dr; f >= 0 && f < 8 && r >= 0 && r < 8; f += df, r += dr) {
                const int sq = makeSquare(f, r), piece = played.at(sq);
                if (!piece)
                    continue;
                if (colorOf(piece) != other || (front < 0 && typeOf(piece) == King))
                    break;
                if (front < 0) {
                    const std::vector<int> takers = attackers(played, move.to, other);
                    if (std::find(takers.begin(), takers.end(), sq) != takers.end())
                        break;
                    front = sq;
                    continue;
                }
                if (worth(typeOf(piece)) > worth(typeOf(played.at(front))) && worth(typeOf(piece)) > worth(now) &&
                    (behind < 0 || worth(typeOf(piece)) > worth(typeOf(played.at(behind)))) && offLine(front, df, dr)) {
                    pinned = front;
                    behind = sq;
                }
                break;
            }
        }
        if (pinned >= 0)
            add(8, {Kind::Pins, typeOf(played.at(pinned)), typeOf(played.at(behind)), pinned});
    }

    // an attack by the moved piece, where it cannot be taken for gain itself, on one that can now be taken for gain
    if (!castles && !takenNext && !enPrise(played, move.to)) {
        int target = -1;
        for (int sq = 0; sq < 64; ++sq) {
            const int piece = played.at(sq);
            if (!piece || colorOf(piece) != other || typeOf(piece) == King)
                continue;
            const std::vector<int> by = attackers(played, sq, side);
            if (std::find(by.begin(), by.end(), int(move.to)) == by.end())
                continue;
            if (!attackers(played, sq, other).empty() && worth(now) >= worth(typeOf(piece)))
                continue;
            if ((board.at(sq) == piece && enPrise(board, sq)) || std::any_of(found.begin(), found.end(), [&](const auto &f) {
                    return f.second.kind == Kind::Wins && std::any_of(f.second.won.begin(), f.second.won.end(), [&](const auto &w) { return w.second == sq; });
                }))
                continue;
            if (target < 0 || worth(typeOf(piece)) > worth(typeOf(played.at(target))))
                target = sq;
        }
        if (target >= 0)
            add(9, {Kind::Attacks, typeOf(played.at(target)), NoPiece, target});
    }

    // castling, developing, the rooks
    const int home = side == White ? 0 : 56;
    if (castles)
        add(10, {Kind::Castles});
    if ((type == Knight && (move.from == home + 1 || move.from == home + 6)) || (type == Bishop && (move.from == home + 2 || move.from == home + 5)))
        add(11, {Kind::Develops, type});
    if (rooksConnected(played, side) && !rooksConnected(board, side))
        add(12, {Kind::ConnectsRooks});
    if (type == Rook && !castles && fileOf(move.to) != fileOf(move.from)) {
        int mine = 0, theirs = 0;
        for (int r = 0; r < 8; ++r) {
            const int piece = played.at(makeSquare(fileOf(move.to), r));
            mine += piece == makePiece(side, Pawn);
            theirs += piece == makePiece(other, Pawn);
        }
        if (mine == 0)
            add(13, {theirs == 0 ? Kind::OpenFile : Kind::HalfOpenFile, NoPiece, NoPiece, move.to});
    }

    // passed pawns
    if (type == Pawn && move.promotion == NoPiece && passedPawn(board, move.from)) {
        add(14, {Kind::PushesPassed});
    } else {
        int made = -1;
        for (int sq = 0; sq < 64; ++sq) {
            if (played.at(sq) != makePiece(side, Pawn) || !passedPawn(played, sq))
                continue;
            const bool was = sq == move.to ? false : board.at(sq) == played.at(sq) && passedPawn(board, sq);
            const auto advance = [&](int s) { return side == White ? rankOf(s) : 7 - rankOf(s); };
            if (!was && (made < 0 || advance(sq) > advance(made)))
                made = sq;
        }
        if (made >= 0 && !(made == move.to && takenNext))
            add(15, {Kind::CreatesPassed, NoPiece, NoPiece, made == move.to ? -1 : made});
    }
    const int blocked = other == White ? move.to - 8 : move.to + 8;
    if (blocked >= 0 && blocked < 64 && board.at(blocked) == makePiece(other, Pawn) && passedPawn(board, blocked))
        add(16, {Kind::Blocks, NoPiece, NoPiece, blocked});

    // the king in the endgame
    if (type == King && !castles && majorsAndMinors(played) <= 6) {
        std::vector<int> pawns, passed;
        for (int sq = 0; sq < 64; ++sq)
            if (typeOf(played.at(sq)) == Pawn) {
                pawns.push_back(sq);
                if (passedPawn(played, sq))
                    passed.push_back(sq);
            }
        const std::vector<int> centre{27, 28, 35, 36};
        if (nearest(passed, move.to) < nearest(passed, move.from)) {
            int closest = passed[0];
            for (int sq : passed)
                if (distance(move.to, sq) < distance(move.to, closest))
                    closest = sq;
            add(17, {Kind::KingToPassed, NoPiece, NoPiece, closest});
        } else if (nearest(centre, move.to) < nearest(centre, move.from)) {
            add(18, {Kind::KingToCentre});
        } else if (nearest(pawns, move.to) < nearest(pawns, move.from)) {
            add(19, {Kind::KingToPawns});
        }
    }

    // castling made possible
    if (!castles && !board.inCheck() && !played.inCheck() && !canCastle(board)) {
        Board again = played;
        again.makeNullMove();
        if (canCastle(again))
            add(20, {Kind::PreparesCastling});
    }

    // the opening's pawn moves
    if (type == Pawn && board.fullmoveNumber() <= 12 && majorsAndMinors(board) > 6) {
        if (!move.isCapture() && (side == White ? move.to == 27 || move.to == 28 : move.to == 35 || move.to == 36))
            add(21, {Kind::ClaimsCentre});
        int freed = -1, gained = 1;
        for (int sq : {home + 2, home + 5})
            if (played.at(sq) == makePiece(side, Bishop) && bishopReach(played, sq) - bishopReach(board, sq) > gained) {
                freed = sq;
                gained = bishopReach(played, sq) - bishopReach(board, sq);
            }
        if (freed >= 0)
            add(22, {Kind::Frees, Bishop, NoPiece, freed});
    }

    // the move Stockfish would play next, which was not possible before
    int preparedOn = -1;
    if (threat && !threat->moves.empty() && !board.inCheck() && !played.inCheck()) {
        Board again = played;
        again.makeNullMove();
        const Move next = threat->moves[0];
        Move direct = next;
        direct.from = move.from;
        if (legalLike(board, next).isNull() && !(next.flags & Castling) &&
            (next.from != move.to || (next.isCapture() && legalLike(board, direct).isNull() && !enPrise(played, move.to) && !takenNext))) {
            add(23, {Kind::Prepares, NoPiece, NoPiece, -1, again.san(next)});
            preparedOn = next.isCapture() ? int(next.to) : -1;
        }
    }

    // a piece going back to its square: none of what it does from there, and the reply a check provokes
    const auto goesBack = [&](size_t i) { return after.moves.size() > i && after.moves[i].from == move.to && after.moves[i].to == move.from; };
    const bool straightBack = !after.moves.empty() && !after.moves[0].isCapture() && goesBack(1);
    if (straightBack || goesBack(3)) {
        static constexpr Kind there[] = {Kind::Develops, Kind::ConnectsRooks, Kind::OpenFile,    Kind::HalfOpenFile,     Kind::Blocks,
                                         Kind::KingToPassed, Kind::KingToCentre, Kind::KingToPawns, Kind::PreparesCastling, Kind::Prepares};
        std::erase_if(found, [&](const auto &f) {
            const Kind k = f.second.kind;
            return std::find(std::begin(there), std::end(there), k) != std::end(there) || (straightBack && (k == Kind::Pins || k == Kind::Attacks));
        });
        if (straightBack && !move.isCapture() && played.inCheck()) {
            Board answered = played;
            Deed deed{Kind::Provokes};
            deed.move = answered.san(after.moves[0]);
            answered.makeMove(after.moves[0]);
            deed.back = answered.san(after.moves[1]);
            add(8, deed);
        }
    }

    // for a move that takes nothing and leaves the moved piece to be taken next for gain, only a promotion
    if (!move.isCapture() && !after.moves.empty() && after.moves[0].to == move.to && after.moves[0].isCapture()) {
        const Outcome lost = playOut(played, after.moves, 1, other);
        if (holdsMate(lost.balance) || lost.balance - materialBalance(played, other).material >= 1)
            std::erase_if(found, [](const auto &f) { return f.second.kind != Kind::Promotes; });
    }
    // the first two of different kinds and squares, castling and developing first
    std::stable_sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    const auto on = [&](const Deed &d) { return d.kind == Kind::Prepares ? preparedOn : d.square; };
    std::vector<Deed> out;
    for (const auto &[priority, deed] : found)
        if (out.size() < 2 && std::none_of(out.begin(), out.end(), [&](const Deed &d) { return d.kind == deed.kind || (on(d) >= 0 && on(d) == on(deed)); }))
            out.push_back(deed);
    if (out.size() == 2 && (out[1].kind == Kind::Castles || out[1].kind == Kind::Develops))
        std::swap(out[0], out[1]);
    return out;
}

Reason labelReason(const Board &board, Move move, Label label, const Evaluation &before, const Evaluation &after, const Evaluation *threat,
                   const Evaluation *opponentThreat, bool answerHidden)
{
    using Kind = Reason::Kind;
    if (label == Label::Book || before.empty() || after.empty())
        return {};
    const Color side = board.sideToMove();
    Board start = board;
    const std::string played = start.san(move);
    const EngineLine &best = before.front(), &reply = after.front();
    const Alternatives others = alternatives(before, move);
    const EngineLine *threatLine = threat && !threat->empty() ? &threat->front() : nullptr;
    const EngineLine *opponentLine = opponentThreat && !opponentThreat->empty() ? &opponentThreat->front() : nullptr;
    // the end of the game
    Board end = board;
    end.makeMove(move);
    if (const Result ending = end.result(); ending != Result::Ongoing) {
        Reason reason{Kind::Ends};
        reason.played = played;
        reason.ending = ending;
        return reason;
    }
    const auto other = [&](Reason reason, const EngineLine *line) {
        reason.played = played;
        if (line) {
            reason.move = start.san(line->moves[0]);
            reason.score = line->score;
        }
        return reason;
    };
    const auto onlyGood = [&] {
        Reason reason{Kind::OnlyGood};
        for (Move m : others.keeping)
            reason.good.push_back(start.san(m));
        return other(reason, others.next);
    };
    const bool alone = others.next && others.nextLoss >= greatGap;

    // what it gives up, by the captures straight after it, and the mate it forces or what the next best leaves
    if (label == Label::Brilliant) {
        const Outcome out = playOut(board, {move}, 1, side);
        const bool exact = !out.promotes && !holdsMate(out.balance) && -out.net() == sacrificedMaterial(board, move).material;
        Reason reason = withPieces(Kind::GivesUp, {}, out.taken[1], out.taken[0], exact);
        if (reply.score.mate && reply.score.value < 0) {
            reason.mate = -reply.score.value;
            reason.played = played;
            return reason;
        }
        reason = other(reason, others.other);
        // the only move that keeps its standing
        if (others.other && standing(winPercent(others.other->score)) < standing(100 - winPercent(reply.score))) {
            reason.from = standing(winPercent(others.other->score));
            reason.to = standing(100 - winPercent(reply.score));
        }
        return reason;
    }
    if (label == Label::Great && alone)
        return onlyGood();
    if (label == Label::Miss)
        return other({Kind::MissedChance}, nullptr);

    if (label >= Label::Inaccuracy) {
        // what the opponent's best reply does
        if (!reply.moves.empty()) {
            static constexpr Deed::Kind strong[] = {Deed::Kind::Promotes,     Deed::Kind::Wins,          Deed::Kind::Saves,
                                                    Deed::Kind::Pins,         Deed::Kind::Attacks,       Deed::Kind::PushesPassed,
                                                    Deed::Kind::CreatesPassed, Deed::Kind::KingToPassed};
            // not material that only makes up for what the move took
            const auto evens = [&] {
                std::vector<Move> line{move};
                const std::vector<Move> rest = playable(end, reply.moves);
                line.insert(line.end(), rest.begin(), rest.end());
                const Outcome out = playOut(board, line, reasonPlies + 1, side);
                return !holdsMate(out.balance) && out.balance - materialBalance(board, side).material >= 0;
            };
            for (const Deed &deed : moveDeeds(end, reply.moves[0], lineAfter(reply).front()))
                if (std::find(std::begin(strong), std::end(strong), deed.kind) != std::end(strong) && !(deed.kind == Deed::Kind::Wins && evens())) {
                    Reason reason{Kind::LetsReply};
                    reason.played = played;
                    reason.move = Board(end).san(reply.moves[0]);
                    reason.deeds = {deed};
                    return reason;
                }
        }
        // what the best move would have done, or the mover's moves after it
        if (!answerHidden && !best.moves.empty() && best.moves[0] != move) {
            Reason reason{Kind::BetterWas};
            reason.move = start.san(best.moves[0]);
            // less what the move does too, and a mate stopped where the move allows none
            reason.deeds = moveDeeds(board, best.moves[0], lineAfter(best).front(), nullptr, opponentLine);
            const std::vector<Deed> own = moveDeeds(board, move, reply, threatLine, opponentLine);
            std::erase_if(reason.deeds, [&](const Deed &d) {
                return std::find(own.begin(), own.end(), d) != own.end() || (d.kind == Deed::Kind::Stops && d.mate && !(reply.score.mate && reply.score.value > 0));
            });
            if (reason.deeds.empty())
                reason.line = numberedLine(board, best.moves, 1);
            if (!reason.deeds.empty() || !reason.line.empty())
                return reason;
        }
        // how the position stands
        const Standing was = standing(winPercent(best.score)), now = standing(100 - winPercent(reply.score));
        Reason reason{was != now ? Kind::Turns : Kind::LosesGround};
        reason.played = played;
        reason.from = was;
        reason.to = now;
        return reason;
    }

    // what the move does, while the opponent mates only what it takes, saves or stops; else the only good moves; else
    // what Stockfish expects the mover to play next
    std::vector<Deed> deeds = moveDeeds(board, move, reply, threatLine, opponentLine);
    const bool mated = reply.score.mate && reply.score.value > 0;
    if (mated)
        std::erase_if(deeds, [](const Deed &d) {
            using D = Deed::Kind;
            return d.kind != D::Promotes && d.kind != D::TakesBack && d.kind != D::Wins && d.kind != D::Trades && d.kind != D::Saves && d.kind != D::Stops;
        });
    if (!deeds.empty()) {
        Reason reason{Kind::Does};
        reason.played = played;
        reason.deeds = std::move(deeds);
        return reason;
    }
    if (mated)
        return {};
    if ((label == Label::Best || label == Label::Excellent) && alone)
        return onlyGood();
    Reason reason{Kind::Continues};
    reason.played = played;
    reason.line = numberedLine(end, reply.moves, 0);
    return reason.line.empty() ? Reason{} : reason;
}

std::vector<ReasonArrow> reasonArrows(const Board &board, Move move, const Reason &reason, const Evaluation &after)
{
    using A = ReasonArrow::Kind;
    std::vector<ReasonArrow> arrows;
    Board played = board;
    if (!played.makeMove(move))
        return arrows;
    // the legal move written `san` in `position` as an arrow of `kind`, and that move; a null move where there is none
    const auto add = [&](Board position, const std::string &san, A kind) {
        for (Move m : position.legalMoves())
            if (position.san(m) == san) {
                arrows.push_back({kind, m.from, m.to});
                return m;
            }
        return Move{};
    };
    // the position before the move with the opponent to move, and the one after it with the mover to move again
    Board before = board, again = played;
    before.makeNullMove();
    again.makeNullMove();
    using K = Reason::Kind;
    switch (reason.kind) {
    case K::AllowsMate:
    case K::Hangs:
    case K::Allows:
    case K::LetsReply:
        add(played, reason.move, A::Threat);
        break;
    case K::ThreatensMate:
    case K::Threatens:
        if (!played.inCheck())
            add(again, reason.move, A::Threat);
        break;
    case K::Continues: {
        const std::vector<Move> line = after.empty() ? std::vector<Move>{} : playable(played, after.front().moves);
        for (size_t i = 0; i < line.size() && i <= 3; ++i) {
            const auto takes = [&](size_t j) { return j % 2 == 1 && j < line.size() && line[j].to == line[i].to; };
            if (i % 2 == 1)
                arrows.push_back({A::Plan, line[i].from, line[i].to});
            else if (takes(i + 1) || takes(i + 3))
                arrows.push_back({A::Threat, line[i].from, line[i].to});
        }
        break;
    }
    case K::Does:
        for (const Deed &deed : reason.deeds) {
            using D = Deed::Kind;
            switch (deed.kind) {
            case D::Attacks:
            case D::Pins:
                arrows.push_back({A::Threat, move.to, deed.square});
                break;
            case D::Defends: {
                const std::vector<int> by = attackers(played, deed.square, board.sideToMove());
                const bool moved = std::find(by.begin(), by.end(), move.to) != by.end();
                arrows.push_back({A::Defence, moved ? move.to : deed.square, deed.square});
                break;
            }
            case D::Stops:
                if (!board.inCheck())
                    add(before, deed.move, A::Threat);
                break;
            case D::ThreatensMate:
                if (!played.inCheck())
                    add(again, deed.move, A::Threat);
                break;
            case D::Prepares:
                if (!played.inCheck())
                    add(again, deed.move, A::Plan);
                break;
            case D::Provokes:
                if (const Move reply = add(played, deed.move, A::Plan); !reply.isNull()) {
                    Board answered = played;
                    answered.makeMove(reply);
                    add(answered, deed.back, A::Plan);
                }
                break;
            default:
                break;
            }
        }
        break;
    default:
        break;
    }
    return arrows;
}

bool citesReply(const Reason &reason)
{
    using K = Reason::Kind;
    switch (reason.kind) {
    case K::AllowsMate:
    case K::ForcesMate:
    case K::Hangs:
    case K::Allows:
    case K::GivesUp:
    case K::LetsReply:
    case K::Continues:
        return true;
    case K::Does:
        return std::any_of(reason.deeds.begin(), reason.deeds.end(), [](const Deed &d) {
            return d.kind == Deed::Kind::Wins || d.kind == Deed::Kind::Trades || d.kind == Deed::Kind::Provokes;
        });
    default:
        return false;
    }
}

Reason moveReason(const Board &board, Move move, Label label, const Evaluation &before, const Evaluation &after, const Evaluation *threat,
                  const Evaluation *opponentThreat, bool answerHidden)
{
    using Kind = Reason::Kind;
    Reason found = explainMove(board, move, label, before, after, threat);
    if (answerHidden && (found.kind == Kind::MissesMate || found.kind == Kind::MissesDraw || found.kind == Kind::MissedWin || found.kind == Kind::MissedRecapture))
        found = {};
    const bool mate = found.kind == Kind::AllowsMate || found.kind == Kind::MissesMate || found.kind == Kind::ForcesMate;
    if (found.kind != Kind::None && label != Label::Brilliant && !(label == Label::Great && !mate))
        return found;
    return labelReason(board, move, label, before, after, threat, opponentThreat, answerHidden);
}

std::vector<std::optional<Label>> labelMoves(const std::vector<std::optional<Evaluation>> &evals, const Board &start, const std::vector<Move> &moves,
                                             int bookMoves, const std::vector<MoveChances> &chances, std::array<int, 2> ratings,
                                             const std::vector<std::optional<double>> &practical,
                                             const std::vector<std::optional<Evaluation>> &threats,
                                             const std::vector<std::optional<Evaluation>> &bestThreats)
{
    const auto known = [](const std::vector<std::optional<Evaluation>> &found, size_t i) { return i < found.size() && found[i] ? &*found[i] : nullptr; };
    std::vector<std::optional<Label>> labels(moves.size());
    Board board = start;
    for (size_t i = 0; i < moves.size() && i + 1 < evals.size(); ++i) {
        labels[i] = moveLabel(evals, i, board, moves[i], int(i) < bookMoves, int(i) <= bookMoves, i < chances.size() ? &chances[i] : nullptr,
                              ratings[board.sideToMove()], i + 1 < practical.size() ? practical[i + 1] : std::nullopt, known(threats, i),
                              known(bestThreats, i));
        board.makeMove(moves[i]);
    }
    return labels;
}

int estimatedRating(const RatingCurve &scores)
{
    const size_t best = size_t(std::max_element(scores.begin(), scores.end()) - scores.begin());
    double peak = ratingGrid[best];
    if (best > 0 && best + 1 < scores.size()) {
        const double before = scores[best - 1], at = scores[best], after = scores[best + 1];
        const double curvature = before - 2 * at + after;
        if (curvature < 0)
            peak += 0.5 * (before - after) / curvature * (ratingGrid[1] - ratingGrid[0]);
    }
    return int(std::lround((peak - 110) / 10)) * 10;
}

int ratingError(int moves)
{
    return moves >= 30 ? 190 : moves >= 20 ? 220 : 260;
}

double moveChance(const MoveChances &chances, int rating, const std::string &move)
{
    const auto at = [&](size_t i) {
        for (const auto &[name, chance] : chances[i])
            if (name == move)
                return chance;
        return 0.0;
    };
    const double step = std::clamp(double(rating - ratingGrid.front()) / (ratingGrid[1] - ratingGrid[0]), 0.0, double(ratingGrid.size() - 1));
    const size_t low = size_t(step);
    if (low + 1 == ratingGrid.size())
        return at(low);
    return at(low) * (1 - (step - double(low))) + at(low + 1) * (step - double(low));
}

std::vector<std::string> practicalMoves(const MoveChances &chances, int rating, const Evaluation &lines, Move played)
{
    // the scored moves, and the moves Maia-3 lists at any rating, the likeliest at this one first
    std::vector<std::string> scored{uciName(played)};
    for (const EngineLine &line : lines)
        if (!line.moves.empty())
            scored.push_back(uciName(line.moves.front()));
    std::vector<std::string> names;
    for (const auto &atRating : chances)
        for (const auto &entry : atRating)
            names.push_back(entry.first);
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    std::vector<std::pair<double, std::string>> likely;
    for (const std::string &name : names)
        likely.emplace_back(moveChance(chances, rating, name), name);
    std::sort(likely.begin(), likely.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });

    // add the likeliest others while the scored ones hold too little
    const auto isScored = [&](const std::string &name) { return std::find(scored.begin(), scored.end(), name) != scored.end(); };
    double held = 0;
    for (const auto &[chance, name] : likely)
        if (isScored(name))
            held += chance;
    std::vector<std::string> out;
    for (const auto &[chance, name] : likely) {
        if (held >= practicalCover || int(out.size()) >= practicalMost || chance <= 0)
            break;
        if (!isScored(name)) {
            out.push_back(name);
            held += chance;
        }
    }
    return out;
}

std::optional<double> practicalChances(const MoveChances &chances, int rating, const Evaluation &lines, const Evaluation &extra, Move played,
                                       Score after)
{
    // each scored move once, the move played by the position after it
    std::vector<std::pair<std::string, double>> wins{{uciName(played), 100 - winPercent(after)}};
    for (const Evaluation *scored : {&lines, &extra})
        for (const EngineLine &line : *scored) {
            if (line.moves.empty())
                continue;
            const std::string name = uciName(line.moves.front());
            if (std::none_of(wins.begin(), wins.end(), [&](const auto &w) { return w.first == name; }))
                wins.emplace_back(name, winPercent(line.score));
        }
    double sum = 0, weight = 0;
    for (const auto &[name, win] : wins) {
        const double chance = moveChance(chances, rating, name);
        sum += chance * win;
        weight += chance;
    }
    return weight > 0 ? std::optional(sum / weight) : std::nullopt;
}

namespace {

// each move's highest chance at any rating
std::map<std::string, double> peakChances(const MoveChances &chances)
{
    std::map<std::string, double> peak;
    for (const auto &atRating : chances)
        for (const auto &[name, chance] : atRating)
            peak[name] = std::max(peak[name], chance);
    return peak;
}

// the moves by their highest chance at any rating, then by name
std::vector<std::string> byPeak(const std::map<std::string, double> &peak)
{
    std::vector<std::string> out;
    for (const auto &entry : peak)
        out.push_back(entry.first);
    std::stable_sort(out.begin(), out.end(), [&](const std::string &a, const std::string &b) { return peak.at(a) > peak.at(b); });
    return out;
}

const ScoredMove *findScored(const std::vector<ScoredMove> &scored, const std::string &move)
{
    const auto it = std::find_if(scored.begin(), scored.end(), [&](const ScoredMove &m) { return m.move == move; });
    return it == scored.end() ? nullptr : &*it;
}

bool isMistake(const std::vector<ScoredMove> &scored, const std::string &move)
{
    const ScoredMove *m = findScored(scored, move);
    return m && m->lost > mistakeLoss;
}

} // namespace

std::vector<std::string> ratingMoves(const MoveChances &chances)
{
    const std::map<std::string, double> peak = peakChances(chances);
    std::set<std::string> wanted;
    for (const auto &atRating : chances) {
        std::vector<std::pair<std::string, double>> sorted = atRating;
        std::stable_sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        for (size_t k = 0; k < sorted.size() && k < size_t(noteTop); ++k)
            wanted.insert(sorted[k].first);
    }
    std::vector<std::string> out;
    for (const std::string &name : byPeak(peak))
        if (wanted.count(name) || peak.at(name) >= chartMistakeShare)
            out.push_back(name);
    return out;
}

std::vector<ScoredMove> scoredMoves(const Evaluation &lines, const std::vector<const Evaluation *> &extra, Move played, Score after)
{
    // the move played for the mover: a mate against the opponent as one for the mover
    std::vector<ScoredMove> out{{uciName(played), after.mate ? Score{true, after.value <= 0 ? 1 - after.value : -after.value} : Score{false, -after.value}}};
    std::vector<const Evaluation *> all{&lines};
    all.insert(all.end(), extra.begin(), extra.end());
    for (const Evaluation *scored : all)
        for (const EngineLine &line : *scored)
            if (!line.moves.empty() && !findScored(out, uciName(line.moves.front())))
                out.push_back({uciName(line.moves.front()), line.score});
    std::stable_sort(out.begin(), out.end(), [](const ScoredMove &a, const ScoredMove &b) { return winPercent(a.score) > winPercent(b.score); });
    for (ScoredMove &m : out)
        m.lost = std::max(0.0, winPercent(out.front().score) - winPercent(m.score)) / 100;
    return out;
}

std::vector<std::string> chartMoves(const MoveChances &chances, const std::vector<ScoredMove> &scored, const std::string &played)
{
    const std::map<std::string, double> peak = peakChances(chances);
    const std::vector<std::string> likely = byPeak(peak);
    std::vector<std::string> out;
    if (!scored.empty())
        out.push_back(scored.front().move);
    for (size_t k = 0; k < likely.size() && int(out.size()) < chartMost; ++k)
        if ((k == 0 || peak.at(likely[k]) >= chartShare) && std::find(out.begin(), out.end(), likely[k]) == out.end())
            out.push_back(likely[k]);
    if (std::find(out.begin(), out.end(), played) == out.end()) {
        if (int(out.size()) == chartMost)
            out.back() = played;
        else
            out.push_back(played);
    }
    // a likely mistake where none is drawn
    if (int(out.size()) < chartMost && std::none_of(out.begin(), out.end(), [&](const std::string &m) { return isMistake(scored, m); }))
        for (const std::string &name : likely)
            if (peak.at(name) >= chartMistakeShare && isMistake(scored, name)) {
                out.push_back(name);
                break;
            }
    return out;
}

std::optional<PositionNote> positionNote(const MoveChances &chances, const std::vector<ScoredMove> &scored)
{
    if (scored.empty())
        return std::nullopt;
    using Finding = PositionNote::Finding;
    PositionNote note;
    const std::string &best = scored.front().move;
    const auto isGood = [&](const std::string &move) {
        const ScoredMove *m = findScored(scored, move);
        return m && m->lost <= goodLoss;
    };

    // the good moves and their mean score in pawns, a mate as 100
    double sum = 0;
    for (const ScoredMove &m : scored)
        if (m.lost <= goodLoss && note.good.size() < 3) {
            note.good.push_back(m.move);
            sum += m.score.mate ? (m.score.value > 0 ? 100 : -100) : m.score.value / 100.0;
        }
    const double mean = sum / double(note.good.size());
    using Outcome = PositionNote::Outcome;
    note.outcome = mean > 3      ? Outcome::Decisive
                   : mean > 1.5  ? Outcome::Winning
                   : mean > 0.35 ? Outcome::Advantage
                   : mean >= -0.35 ? Outcome::Equal
                   : mean >= -1.5  ? Outcome::Defending
                                   : Outcome::Resisting;

    // at each rating the scored moves by their chances there: whether the likeliest is good or the best, the
    // chances of the noteTop likeliest added up, and the moves that are not good but played nearly as often
    const size_t ratings = chances.size();
    std::vector<bool> goodFirst(ratings), bestFirst(ratings);
    int nearTop = 0;
    double otherTop = 0;
    std::map<std::string, double> weight;
    std::map<std::string, int> near;
    for (size_t r = 0; r < ratings; ++r) {
        std::vector<std::pair<std::string, double>> sorted;
        for (const auto &entry : chances[r])
            if (findScored(scored, entry.first))
                sorted.push_back(entry);
        std::stable_sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        if (sorted.empty())
            continue;
        const auto &[top, topChance] = sorted.front();
        goodFirst[r] = isGood(top);
        bestFirst[r] = top == best;
        if (top != best)
            otherTop = std::max(otherTop, topChance);
        for (size_t k = 0; k < sorted.size() && k < size_t(noteTop); ++k)
            weight[sorted[k].first] += sorted[k].second;
        for (size_t k = 1; k < sorted.size() && k < 3; ++k)
            if (!isGood(sorted[k].first) && topChance - sorted[k].second <= 0.08) {
                ++near[sorted[k].first];
                ++nearTop;
                break;
            }
    }
    const auto finders = [&](const std::vector<bool> &first) {
        size_t from = ratings;
        while (from > 0 && first[from - 1])
            --from;
        if (from == 0)
            return PositionNote::Finders{Finding::All};
        if (from < ratings)
            return PositionNote::Finders{Finding::From, ratingGrid[from]};
        return PositionNote::Finders{std::count(first.begin(), first.end(), true) ? Finding::Some : Finding::None};
    };
    note.found = finders(goodFirst);
    const bool closeSecond = note.good.size() >= 2 && findScored(scored, note.good[1])->lost <= 0.02;
    if (std::count(bestFirst.begin(), bestFirst.end(), true) < std::count(goodFirst.begin(), goodFirst.end(), true) && !closeSecond)
        note.best = finders(bestFirst);

    // a likely mistake, the moves by their added chances
    std::vector<std::pair<std::string, double>> weighed(weight.begin(), weight.end());
    std::stable_sort(weighed.begin(), weighed.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
    const double likely = 0.5 / 9 * double(ratings);
    const auto firstNotGood = std::find_if(weighed.begin(), weighed.end(), [&](const auto &w) { return !isGood(w.first); });
    if (firstNotGood != weighed.end() && isMistake(scored, firstNotGood->first) && firstNotGood->second > likely) {
        note.mistake = firstNotGood->first;
    } else {
        for (size_t k = 0; k < weighed.size() && k < size_t(noteTop); ++k)
            if (weighed[k].second > likely && isMistake(scored, weighed[k].first)) {
                note.mistake = weighed[k].first;
                break;
            }
    }
    double total = 0, mistakes = 0;
    int count = 0;
    for (const auto &[name, w] : weighed) {
        total += w;
        if (isMistake(scored, name)) {
            mistakes += w;
            ++count;
        }
    }
    note.manyMistakes = count >= 2 && mistakes / total > 0.4;
    note.mistakeFirst = !weighed.empty() && isMistake(scored, weighed.front().first);

    // else a likely alternative that is not good
    if (note.mistake.empty() &&
        ((note.found.who != Finding::All && otherTop > 0.1) || (note.found.who == Finding::All && double(nearTop) / double(ratings) > 4.0 / 9))) {
        int most = 0;
        for (const auto &[name, count] : near)
            if (count > most) {
                most = count;
                note.alternative = name;
            }
        if (note.alternative.empty() && firstNotGood != weighed.end())
            note.alternative = firstNotGood->first;
    }
    return note;
}

Score scoreOfWinPercent(double win)
{
    // winPercent is 50 + 50 * tanh(winSlope * cp / 2)
    const double y = std::clamp(win / 50 - 1, -1.0, 1.0);
    const double cp = std::abs(y) >= 1 ? std::copysign(1000.0, y) : std::log((1 + y) / (1 - y)) / winSlope;
    return {false, int(std::lround(std::clamp(cp, -1000.0, 1000.0)))};
}

} // namespace chess
