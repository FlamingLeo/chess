#include "insights.h"

#include <algorithm>
#include <map>
#include <tuple>

namespace chess {

namespace {

// the side that makes the game's first move
Color firstMover(const KeptGame &game)
{
    Board board;
    board.setFen(game.startFen);
    return board.sideToMove();
}

// whether the user made move `index`
bool usersMove(const KeptGame &game, Color first, size_t index)
{
    return index >= size_t(game.startPly) && (index % 2 == 0 ? first : opposite(first)) == game.user;
}

void count(Results &results, double score)
{
    ++results.games;
    if (score == 1)
        ++results.wins;
    else if (score == 0)
        ++results.losses;
    else
        ++results.draws;
}

} // namespace

std::string openingFamily(const std::string &name)
{
    return name.substr(0, name.find(':'));
}

std::string gameOpening(const KeptGame &game, const OpeningBook &book)
{
    Board board;
    board.setFen(game.startFen);
    for (Move m : game.moves)
        board.makeMove(m);
    const Opening *opening = book.find(board);
    return opening ? opening->name : std::string();
}

std::array<Results, 2> resultsByColour(const std::vector<KeptGame> &games)
{
    std::array<Results, 2> results{};
    for (const KeptGame &game : games)
        count(results[game.user], game.score);
    return results;
}

std::vector<OpeningResults> resultsByOpening(const std::vector<KeptGame> &games, const OpeningBook &book)
{
    std::map<std::pair<std::string, Color>, Results> byOpening;
    for (const KeptGame &game : games)
        count(byOpening[{openingFamily(gameOpening(game, book)), game.user}], game.score);
    std::vector<OpeningResults> out;
    for (const auto &[key, results] : byOpening)
        out.push_back({key.first, key.second, results});
    std::stable_sort(out.begin(), out.end(), [](const OpeningResults &a, const OpeningResults &b) {
        return std::tuple(-a.results.games, a.opening.empty(), a.opening, int(a.colour)) <
               std::tuple(-b.results.games, b.opening.empty(), b.opening, int(b.colour));
    });
    return out;
}

std::vector<GamePoint> trend(const std::vector<KeptGame> &games)
{
    std::vector<GamePoint> points;
    for (const KeptGame &game : games) {
        GamePoint point;
        if (game.reviewed()) {
            point.accuracy = accuracyBetween(game.whiteWins, firstMover(game), game.startPly, int(game.moves.size()))[game.user];
        }
        points.push_back(point);
    }
    return points;
}

std::array<PhaseMistakes, 3> mistakesByPhase(const std::vector<KeptGame> &games)
{
    std::array<PhaseMistakes, 3> phases{};
    std::array<std::pair<double, int>, 3> accuracySum{}; // the sum and the number of games
    for (const KeptGame &game : games) {
        if (!game.reviewed())
            continue;
        const Color first = firstMover(game);
        Board board;
        board.setFen(game.startFen);
        const auto ranges = phaseMoves(gamePhases(board, game.moves), int(game.moves.size()));
        for (size_t k = 0; k < ranges.size(); ++k) {
            const int from = std::max(ranges[k].first, game.startPly), to = ranges[k].second;
            for (int i = from; i < to; ++i) {
                if (!usersMove(game, first, size_t(i)))
                    continue;
                ++phases[k].moves;
                const std::optional<Label> label = game.labels[size_t(i)];
                phases[k].inaccuracies += label == Label::Inaccuracy;
                phases[k].mistakes += label == Label::Mistake;
                phases[k].misses += label == Label::Miss;
                phases[k].blunders += label == Label::Blunder;
            }
            if (const std::optional<double> accuracy = accuracyBetween(game.whiteWins, first, from, to)[game.user]) {
                accuracySum[k].first += *accuracy;
                ++accuracySum[k].second;
            }
        }
    }
    for (size_t k = 0; k < phases.size(); ++k)
        if (accuracySum[k].second > 0)
            phases[k].accuracy = accuracySum[k].first / accuracySum[k].second;
    return phases;
}

int weakestPhase(const std::array<PhaseMistakes, 3> &phases)
{
    int weakest = -1;
    double worst = 0;
    for (size_t k = 0; k < phases.size(); ++k)
        if (const PhaseMistakes &phase = phases[k]; phase.moves > 0) {
            const double rate = double(phase.mistakes + phase.misses + phase.blunders) / phase.moves;
            if (rate > worst) {
                worst = rate;
                weakest = int(k);
            }
        }
    return weakest;
}

bool inTimeTrouble(double left, double base, double increment)
{
    return left < (base + 40 * increment) * timeTroublePercent / 100;
}

std::array<TimeTrouble, 2> timeTrouble(const std::vector<KeptGame> &games)
{
    std::array<TimeTrouble, 2> counts{};
    for (const KeptGame &game : games) {
        if (!game.reviewed() || game.base <= 0)
            continue;
        const Color first = firstMover(game);
        for (size_t i = 0; i < game.moves.size() && i < game.clocks.size(); ++i) {
            if (!usersMove(game, first, i) || game.clocks[i] < 0)
                continue;
            TimeTrouble &bucket = counts[inTimeTrouble(game.clocks[i], game.base, game.increment) ? 0 : 1];
            ++bucket.moves;
            bucket.blunders += game.labels[i] == Label::Blunder;
        }
    }
    return counts;
}

} // namespace chess
