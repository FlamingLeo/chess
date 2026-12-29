#include "review.h"

#include <algorithm>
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

// a piece a line takes, where, and whether the other side takes back there later in the line
struct Piece {
    PieceType type;
    int square;
    bool takenBack = false;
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
    const auto play = [&](Move m) {
        const int square = m.flags & EnPassant ? makeSquare(fileOf(m.to), rankOf(m.from)) : m.to;
        const PieceType type = typeOf(board.at(square));
        const bool mine = board.sideToMove() == side;
        if (!board.makeMove(m))
            return false;
        if (m.isCapture()) {
            for (Piece &piece : out.taken[mine ? 1 : 0])
                if (piece.square == square)
                    piece.takenBack = true;
            out.taken[mine ? 0 : 1].push_back({type, square});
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
// without the square of a piece taken back there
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
        reason.won.push_back({piece.type, piece.takenBack ? -1 : piece.square});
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

Reason labelReason(const Board &board, Move move, Label label, const Evaluation &before, const Evaluation &after)
{
    using Kind = Reason::Kind;
    if (label == Label::Book || before.empty() || after.empty())
        return {};
    const Color side = board.sideToMove();
    Board start = board;
    const std::string played = start.san(move);
    const EngineLine &best = before.front(), &reply = after.front();
    const Alternatives others = alternatives(before, move);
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
        return other(reason, others.other);
    }
    // the only moves that keep the chances
    const bool kept = label == Label::Great || label == Label::Best || label == Label::Excellent;
    if (kept && others.next && others.nextLoss >= greatGap) {
        Reason reason{Kind::OnlyGood};
        for (Move m : others.keeping)
            reason.good.push_back(start.san(m));
        return other(reason, others.next);
    }
    if (label == Label::Miss)
        return other({Kind::MissedChance}, nullptr);
    // how the position stands
    const Standing was = standing(winPercent(best.score)), now = standing(100 - winPercent(reply.score));
    Reason reason{label >= Label::Inaccuracy ? (was != now ? Kind::Turns : Kind::LosesGround) : Kind::Keeps};
    reason.played = played;
    reason.from = was;
    reason.to = now;
    return reason;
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
