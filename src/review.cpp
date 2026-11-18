#include "review.h"

#include <algorithm>
#include <cmath>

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

    // the swing of the chances in a window around each move, the first windows repeated at the start so each
    // move has one
    const int n = int(wins.size());
    const int size = std::clamp((n - 1) / 10, 2, 8);
    std::vector<double> weights;
    for (int i = 0; i < std::min(size, n) - 2; ++i)
        weights.push_back(std::clamp(standardDeviation({wins.begin(), wins.begin() + size}), 0.5, 12.0));
    for (int i = 0; i + size <= n; ++i)
        weights.push_back(std::clamp(standardDeviation({wins.begin() + i, wins.begin() + i + size}), 0.5, 12.0));

    // per side: the weighted mean and the harmonic mean of its move accuracies, values below 1 counting as 1
    std::array<double, 2> weighted{}, weightSum{}, inverseSum{};
    std::array<int, 2> count{};
    for (int i = 0; i + 1 < n; ++i) {
        const Color mover = i % 2 == 0 ? firstMover : opposite(firstMover);
        const double accuracy = mover == White ? moveAccuracy(wins[i], wins[i + 1]) : moveAccuracy(100 - wins[i], 100 - wins[i + 1]);
        weighted[mover] += accuracy * weights[i];
        weightSum[mover] += weights[i];
        inverseSum[mover] += 1 / std::max(1.0, accuracy);
        ++count[mover];
    }
    if (count[White] == 0 || count[Black] == 0)
        return std::nullopt;
    std::array<double, 2> result;
    for (Color c : {White, Black})
        result[c] = (weighted[c] / weightSum[c] + count[c] / inverseSum[c]) / 2;
    return result;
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

// The label of the move from position i, `board`: by the chances it lost, then by what the opponent's move before
// it lost (unless that was a book move) and by Maia-3's chances in the position, if given
std::optional<Label> moveLabel(const std::vector<std::optional<Evaluation>> &evals, size_t i, const Board &board, Move move, bool book,
                               bool afterBook, const MoveChances *chances, int rating)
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
    if (label > Label::Excellent || !chances)
        return label;

    // the moves known to keep the chances, what the best of the other listed moves loses, and the chances the best
    // listed move other than this one leaves
    const double bestWin = winPercent(best.score);
    std::vector<Move> keeping{move};
    std::optional<double> nextLoss, winWithout;
    for (const EngineLine &line : *before) {
        const double loss = std::max(0.0, bestWin - winPercent(line.score)) / 100;
        if (line.moves.empty())
            continue;
        if (line.moves[0] != move && !winWithout)
            winWithout = winPercent(line.score);
        if (loss <= 0.02) {
            if (line.moves[0] != move)
                keeping.push_back(line.moves[0]);
        } else if (!nextLoss) {
            nextLoss = loss;
        }
    }
    const double winAfter = 100 - winPercent(after->front().score);
    if (moveChance(*chances, rating, uciName(move)) < hardToFind && winWithout && *winWithout < brilliantWithout && winAfter >= brilliantAfter) {
        const Sacrifice given = sacrificedMaterial(board, move);
        if (given.material >= 1 && given.pieces >= 2)
            return Label::Brilliant;
    }
    double found = 0;
    for (Move m : keeping)
        found += moveChance(*chances, rating, uciName(m));
    if (nextLoss && *nextLoss >= greatGap && found < hardToFind)
        return Label::Great;
    return label;
}

} // namespace

std::vector<std::optional<Label>> labelMoves(const std::vector<std::optional<Evaluation>> &evals, const Board &start, const std::vector<Move> &moves,
                                             int bookMoves, const std::vector<MoveChances> &chances, std::array<int, 2> ratings)
{
    std::vector<std::optional<Label>> labels(moves.size());
    Board board = start;
    for (size_t i = 0; i < moves.size() && i + 1 < evals.size(); ++i) {
        labels[i] = moveLabel(evals, i, board, moves[i], int(i) < bookMoves, int(i) <= bookMoves, i < chances.size() ? &chances[i] : nullptr,
                              ratings[board.sideToMove()]);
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

Score scoreOfWinPercent(double win)
{
    // winPercent is 50 + 50 * tanh(winSlope * cp / 2)
    const double y = std::clamp(win / 50 - 1, -1.0, 1.0);
    const double cp = std::abs(y) >= 1 ? std::copysign(1000.0, y) : std::log((1 + y) / (1 - y)) / winSlope;
    return {false, int(std::lround(std::clamp(cp, -1000.0, 1000.0)))};
}

} // namespace chess
