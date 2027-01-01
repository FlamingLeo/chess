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

GameSummary summarizeGame(const KeptGame &game, const std::vector<std::optional<Reason>> &reasons, bool finished, std::optional<int> leftCourse)
{
    using Kind = Finding::Kind;
    using RK = Reason::Kind;
    Board board;
    board.setFen(game.startFen);
    const Color first = board.sideToMove();
    const int moves = int(game.moves.size());
    const bool reviewed = int(game.whiteWins.size()) == moves + 1;
    const auto win = [&](int k) { return game.user == White ? game.whiteWins[size_t(k)] : 100 - game.whiteWins[size_t(k)]; };
    const auto lost = [&](int i) { return reviewed ? std::max(0.0, win(i) - win(i + 1)) / 100 : 0.0; };
    const auto label = [&](int i) { return i < int(game.labels.size()) ? game.labels[size_t(i)] : std::nullopt; };
    const auto worse = [&](int i, Label from) { return label(i) && *label(i) >= from; };
    const auto ranges = phaseMoves(gamePhases(board, game.moves), moves);
    const auto phaseOf = [&](int i) {
        for (int k = 0; k < 3; ++k)
            if (i >= ranges[size_t(k)].first && i < ranges[size_t(k)].second)
                return k;
        return -1;
    };
    // a finding of these moves, the costliest first
    const auto finding = [&](Kind kind, std::vector<int> plies) {
        Finding f{kind};
        std::stable_sort(plies.begin(), plies.end(), [&](int a, int b) { return lost(a) > lost(b); });
        for (int i : plies)
            f.lost += lost(i);
        if (plies.size() > summaryLimit)
            plies.resize(summaryLimit);
        f.phase = plies.empty() ? -1 : phaseOf(plies.front());
        f.plies = plies;
        return f;
    };

    // the user's moves by what they did
    std::vector<int> mine, hangs, missedMates, missedWins, allowedMates, allowedWins, trouble, strong, mates;
    int shortestMissed = 0, shortestAllowed = 0, longestFound = 0, lastFound = -1;
    bool hung = false;
    std::map<int, Motif> motifs;
    for (int i = 0; i < moves; board.makeMove(game.moves[size_t(i)]), ++i) {
        if (!usersMove(game, first, size_t(i)))
            continue;
        mine.push_back(i);
        const Reason *reason = i < int(reasons.size()) && reasons[size_t(i)] ? &*reasons[size_t(i)] : nullptr;
        const RK kind = reason ? reason->kind : RK::None;
        const auto shortest = [&](int &mate) { mate = mate && mate < reason->mate ? mate : reason->mate; };
        hung = hung || kind == RK::Hangs || kind == RK::AllowsMate;
        if (kind == RK::Hangs && worse(i, Label::Mistake)) {
            hangs.push_back(i);
        } else if (kind == RK::MissesMate && worse(i, Label::Inaccuracy)) {
            missedMates.push_back(i);
            shortest(shortestMissed);
        } else if ((kind == RK::MissedWin || kind == RK::MissedRecapture) && worse(i, Label::Mistake)) {
            missedWins.push_back(i);
            // the missed move's tactic
            Board before = board;
            for (Move m : before.legalMoves())
                if (kind == RK::MissedWin && before.san(m) == reason->move)
                    motifs[i] = moveMotif(board, m);
        } else if (kind == RK::AllowsMate) {
            allowedMates.push_back(i);
            shortest(shortestAllowed);
        } else if (kind == RK::Allows && worse(i, Label::Mistake)) {
            allowedWins.push_back(i);
        }
        if (worse(i, Label::Mistake) && game.base > 0 && i < int(game.clocks.size()) && game.clocks[size_t(i)] >= 0 &&
            inTimeTrouble(game.clocks[size_t(i)], game.base, game.increment))
            trouble.push_back(i);
        if (label(i) == Label::Great || label(i) == Label::Brilliant)
            strong.push_back(i);
        // a mate found: a new run unless the user's last move found one
        if ((kind == RK::ForcesMate || (kind == RK::Ends && reason->ending == Result::Checkmate)) && label(i) && *label(i) != Label::Book &&
            *label(i) <= Label::Best) {
            if (lastFound != i - 2) {
                mates.push_back(i);
                longestFound = std::max(longestFound, std::max(reason->mate, 1));
            }
            lastFound = i;
        }
    }

    GameSummary summary;
    std::vector<Finding> &work = summary.work;
    if (!hangs.empty())
        work.push_back(finding(Kind::HangsPiece, hangs));
    if (!missedMates.empty()) {
        work.push_back(finding(Kind::MissesMate, missedMates));
        work.back().mate = shortestMissed;
    }
    if (!missedWins.empty()) {
        work.push_back(finding(Kind::MissesWin, missedWins));
        work.back().motif = motifs.count(work.back().plies.front()) ? motifs[work.back().plies.front()] : Motif::None;
    }
    if (!allowedMates.empty()) {
        work.push_back(finding(Kind::AllowsMate, allowedMates));
        work.back().mate = shortestAllowed;
    }
    if (!allowedWins.empty())
        work.push_back(finding(Kind::AllowsWin, allowedWins));
    if (leftCourse && usersMove(game, first, size_t(*leftCourse)) && worse(*leftCourse, Label::Inaccuracy))
        work.push_back(finding(Kind::LeavesCourse, {*leftCourse}));
    // standing winning after a move, then level or worse after a later one
    const bool won = finished && game.score == 1;
    int winning = -1, slipped = -1, converted = -1, saved = -1;
    for (int i : reviewed ? mine : std::vector<int>{}) {
        if (saved < 0 && standing(win(i)) == Standing::Losing)
            saved = i;
        if (winning < 0 && standing(win(i + 1)) == Standing::Winning) {
            winning = i + 1;
            converted = i;
        } else if (winning >= 0 && slipped < 0 && standing(win(i + 1)) <= Standing::Level)
            slipped = i + 1;
    }
    if (slipped >= 0 && !won) {
        const auto found = [&](int i) {
            for (const std::vector<int> *other : {&hangs, &missedMates, &missedWins, &allowedMates, &allowedWins})
                if (std::find(other->begin(), other->end(), i) != other->end())
                    return true;
            return false;
        };
        std::vector<int> plies;
        for (int i : mine)
            if (i >= winning && i < slipped && worse(i, Label::Inaccuracy) && lost(i) > 0 && !found(i))
                plies.push_back(i);
        if (!plies.empty())
            work.push_back(finding(Kind::LetsSlip, plies));
    }
    std::stable_sort(work.begin(), work.end(), [](const Finding &a, const Finding &b) { return a.lost > b.lost; });
    if (!trouble.empty())
        work.push_back(finding(Kind::TimeTrouble, trouble));

    // each phase's accuracy with enough of the user's moves
    std::vector<Finding> phases;
    for (int k = 0; k < 3 && reviewed; ++k) {
        const int from = std::max(ranges[size_t(k)].first, game.startPly), to = ranges[size_t(k)].second;
        const auto count = std::count_if(mine.begin(), mine.end(), [&](int i) { return i >= from && i < to; });
        if (count < phaseMinMoves)
            continue;
        if (const std::optional<double> accuracy = accuracyBetween(game.whiteWins, first, from, to)[game.user]) {
            Finding f{*accuracy >= strongAccuracy ? Kind::StrongPhase : Kind::WeakPhase};
            f.phase = k;
            f.accuracy = *accuracy;
            phases.push_back(f);
        }
    }
    std::stable_sort(phases.begin(), phases.end(), [](const Finding &a, const Finding &b) { return a.accuracy < b.accuracy; });
    if (!phases.empty() && phases.front().kind == Kind::WeakPhase && phases.front().accuracy < weakAccuracy)
        work.push_back(phases.front());
    if (work.size() > summaryLimit)
        work.resize(summaryLimit);

    std::vector<Finding> &good = summary.good;
    if (converted >= 0 && won)
        good.push_back(finding(Kind::Converts, {converted}));
    if (saved >= 0 && finished && game.score >= 0.5)
        good.push_back(finding(Kind::Saves, {saved}));
    if (!strong.empty()) {
        good.push_back(finding(Kind::StrongMoves, {}));
        good.back().plies = {strong.begin(), strong.begin() + std::min(strong.size(), summaryLimit)};
        good.back().phase = phaseOf(strong.front());
    }
    if (!mates.empty()) {
        good.push_back(finding(Kind::FindsMate, {}));
        good.back().plies = {mates.begin(), mates.begin() + std::min(mates.size(), summaryLimit)};
        good.back().phase = phaseOf(mates.front());
        good.back().mate = longestFound;
    }
    for (auto p = phases.rbegin(); p != phases.rend(); ++p)
        if (p->kind == Kind::StrongPhase)
            good.push_back(*p);
    if (!hung && int(mine.size()) >= noneHungMoves)
        good.push_back(finding(Kind::NoneHung, {}));
    if (good.size() > summaryLimit)
        good.resize(summaryLimit);
    return summary;
}

FindingCounts findingCounts(const std::vector<KeptGame> &games)
{
    using Kind = Finding::Kind;
    // what tells findings apart, in the order equal counts are listed in
    const auto key = [](const Finding &f) {
        return std::tuple(int(f.kind), f.kind == Kind::MissesWin ? int(f.motif) : 0, f.kind == Kind::WeakPhase || f.kind == Kind::StrongPhase ? f.phase : 0);
    };
    const auto count = [&](std::vector<FindingCount> &counts, const std::vector<Finding> &found) {
        std::vector<decltype(key(Finding{}))> seen;
        for (const Finding &f : found) {
            if (std::find(seen.begin(), seen.end(), key(f)) != seen.end())
                continue;
            seen.push_back(key(f));
            auto it = std::find_if(counts.begin(), counts.end(), [&](const FindingCount &c) { return key(c.finding) == key(f); });
            if (it == counts.end()) {
                counts.push_back({f, 1});
                continue;
            }
            ++it->games;
            if (f.mate > 0 && (it->finding.mate == 0 || f.mate < it->finding.mate))
                it->finding.mate = f.mate;
        }
    };
    FindingCounts counts;
    for (const KeptGame &game : games) {
        if (!game.reviewed() || !game.summary)
            continue;
        ++counts.games;
        count(counts.good, game.summary->good);
        count(counts.work, game.summary->work);
    }
    for (std::vector<FindingCount> *list : {&counts.good, &counts.work})
        std::sort(list->begin(), list->end(), [&](const FindingCount &a, const FindingCount &b) {
            return a.games != b.games ? a.games > b.games : key(a.finding) < key(b.finding);
        });
    return counts;
}

} // namespace chess
