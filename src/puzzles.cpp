#include "puzzles.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>
#include <numbers>
#include <sstream>

namespace chess {

namespace {

// the text's parts between tabs
std::vector<std::string> columns(const std::string &line)
{
    std::vector<std::string> parts;
    size_t start = 0;
    for (size_t tab; (tab = line.find('\t', start)) != std::string::npos; start = tab + 1)
        parts.push_back(line.substr(start, tab - start));
    parts.push_back(line.substr(start));
    return parts;
}

bool number(const std::string &text, int &value)
{
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc() && end == text.data() + text.size();
}

// whether `values` is empty or `has` one of them
bool anyOf(const std::vector<int> &values, const std::function<bool(int)> &has)
{
    return values.empty() || std::any_of(values.begin(), values.end(), has);
}

bool fits(const Puzzle &puzzle, const PuzzleFilter &filter)
{
    const auto hasTheme = [&puzzle](int theme) { return puzzle.themes[size_t(theme)]; };
    return anyOf(filter.themes, hasTheme) && anyOf(filter.phases, hasTheme) &&
           anyOf(filter.lengths, [&puzzle](int length) { return std::min(puzzle.length, longestLength) == length; });
}

} // namespace

std::vector<Move> puzzleMoves(const Puzzle &puzzle)
{
    Board board;
    if (!board.setFen(puzzle.fen))
        return {};
    std::vector<Move> moves;
    std::istringstream in(puzzle.moves);
    for (std::string uci; in >> uci;) {
        Move found{};
        for (Move m : board.legalMoves())
            if (uciName(m) == uci)
                found = m;
        if (found.isNull())
            return {};
        board.makeMove(found);
        moves.push_back(found);
    }
    return moves;
}

bool solves(Board board, Move move, Move solution)
{
    if (move == solution)
        return true;
    return board.makeMove(move) && board.result() == Result::Checkmate;
}

Rating rated(Rating solver, int opponentRating, int opponentDeviation, double score)
{
    // Glickman's formulas for a rating period of one game
    constexpr double q = std::numbers::ln10 / 400;
    const double g = 1 / std::sqrt(1 + 3 * q * q * opponentDeviation * opponentDeviation / (std::numbers::pi * std::numbers::pi));
    const double expected = 1 / (1 + std::pow(10, -g * (solver.value - opponentRating) / 400));
    const double inverseD2 = q * q * g * g * expected * (1 - expected);
    const double precision = 1 / (solver.deviation * solver.deviation) + inverseD2;
    return {solver.value + q / precision * g * (score - expected), std::max(minDeviation, std::sqrt(1 / precision))};
}

int PuzzleSet::index(std::vector<std::string> &names, std::unordered_map<std::string, int> &indexes, const std::string &name)
{
    const auto [it, added] = indexes.try_emplace(name, int(names.size()));
    if (added)
        names.push_back(name);
    return it->second;
}

int PuzzleSet::load(const std::string &tsv)
{
    int added = 0;
    std::istringstream in(tsv);
    for (std::string line; std::getline(in, line);) {
        const std::vector<std::string> parts = columns(line);
        Puzzle puzzle;
        if (parts.size() < 6 || !number(parts[3], puzzle.rating) || !number(parts[4], puzzle.deviation))
            continue;
        puzzle.id = parts[0];
        puzzle.fen = parts[1];
        puzzle.moves = parts[2];
        std::istringstream moves(puzzle.moves);
        for (std::string move; moves >> move;)
            ++puzzle.length;
        puzzle.length /= 2;
        std::istringstream themes(parts[5]);
        for (std::string name; themes >> name;) {
            const int i = index(themes_, themeIndexes_, name);
            if (i < int(puzzle.themes.size()))
                puzzle.themes.set(size_t(i));
        }
        std::istringstream tags(parts.size() > 6 ? parts[6] : std::string());
        std::string tag;
        if (tags >> tag)
            puzzle.family = index(openings_, openingIndexes_, tag);
        if (tags >> tag)
            puzzle.variation = index(openings_, openingIndexes_, tag);
        ids_[puzzle.id] = int(puzzles_.size());
        puzzles_.push_back(std::move(puzzle));
        ++added;
    }
    return added;
}

int PuzzleSet::find(const std::string &id) const
{
    const auto it = ids_.find(id);
    return it == ids_.end() ? -1 : it->second;
}

int PuzzleSet::pick(double rating, const PuzzleFilter &filter, const std::unordered_set<std::string> &played, uint64_t random,
                    int choices) const
{
    // those that fit, the ones not played if there are any, by distance in rating
    std::vector<std::pair<double, int>> fresh, all;
    for (int i = 0; i < int(puzzles_.size()); ++i) {
        const Puzzle &p = puzzles_[i];
        if (!fits(p, filter))
            continue;
        all.emplace_back(std::abs(p.rating - rating), i);
        if (!played.contains(p.id))
            fresh.push_back(all.back());
    }
    std::vector<std::pair<double, int>> &candidates = fresh.empty() ? all : fresh;
    if (candidates.empty())
        return -1;
    const size_t nearest = std::min(candidates.size(), size_t(std::max(1, choices)));
    std::partial_sort(candidates.begin(), candidates.begin() + long(nearest), candidates.end());
    return candidates[random % nearest].second;
}

int PuzzleSet::pickBetween(int low, int high, const PuzzleFilter &filter, const std::unordered_set<std::string> &played,
                           uint64_t random) const
{
    std::vector<int> candidates;
    for (int i = 0; i < int(puzzles_.size()); ++i) {
        const Puzzle &p = puzzles_[i];
        if (p.rating >= low && p.rating <= high && fits(p, filter) && !played.contains(p.id))
            candidates.push_back(i);
    }
    if (candidates.empty())
        return pick((low + high) / 2.0, filter, played, random);
    return candidates[random % candidates.size()];
}

int PuzzleSet::dueReview(const std::map<std::string, Review> &reviews, long long today, int shown) const
{
    int best = -1;
    long long bestDue = 0;
    for (const auto &[id, review] : reviews) {
        const int i = find(id);
        if (review.due > today || i < 0 || i == shown)
            continue;
        if (best < 0 || review.due < bestDue) {
            best = i;
            bestDue = review.due;
        }
    }
    return best;
}

int PuzzleSet::dueCount(const std::map<std::string, Review> &reviews, long long today) const
{
    return int(std::count_if(reviews.begin(), reviews.end(), [&](const auto &entry) { return entry.second.due <= today && find(entry.first) >= 0; }));
}

std::optional<Review> reviewed(const std::optional<Review> &review, bool right, long long today)
{
    if (!right)
        return Review{today + reviewGaps[0], 0};
    if (!review || review->due > today)
        return review;
    const int next = review->gap + 1;
    if (next >= int(reviewGaps.size()))
        return std::nullopt;
    return Review{today + reviewGaps[size_t(next)], next};
}

namespace {

// the names of the labels a mistake can have, as in the game history's files
const std::pair<Label, const char *> mistakeLabels[] = {{Label::Mistake, "Mistake"}, {Label::Miss, "Miss"}, {Label::Blunder, "Blunder"}};

// a legal move of `board` from its UCI name; null if there is none
Move legalMove(const Board &board, const std::string &uci)
{
    for (Move m : Board(board).legalMoves())
        if (uciName(m) == uci)
            return m;
    return {};
}

} // namespace

std::vector<Mistake> gameMistakes(Board start, const std::vector<Move> &moves, const std::vector<std::optional<Label>> &labels,
                                  const std::vector<Move> &best, Color user, int startPly)
{
    std::vector<Mistake> found;
    for (size_t k = 0; k < moves.size(); ++k) {
        const std::optional<Label> label = k < labels.size() ? labels[k] : std::nullopt;
        if (int(k) >= startPly && start.sideToMove() == user && label && *label >= Label::Mistake && k < best.size() && !best[k].isNull())
            found.push_back({start.fen(), moves[k], best[k], *label, {}, {}, {}});
        start.makeMove(moves[k]);
    }
    return found;
}

int addMistakes(std::vector<Mistake> &kept, const std::vector<Mistake> &found, long long today)
{
    int added = 0;
    for (Mistake mistake : found) {
        if (std::any_of(kept.begin(), kept.end(), [&](const Mistake &m) { return m.fen == mistake.fen && m.move == mistake.move; }))
            continue;
        mistake.review = {today + reviewGaps[0], 0};
        kept.push_back(mistake);
        ++added;
    }
    return added;
}

std::string mistakeEntry(const Mistake &mistake)
{
    const auto field = [](std::string text) {
        std::replace(text.begin(), text.end(), '\t', ' ');
        return text;
    };
    const char *name = "";
    for (const auto &[label, labelName] : mistakeLabels)
        if (label == mistake.label)
            name = labelName;
    return mistake.fen + '\t' + uciName(mistake.move) + '\t' + uciName(mistake.best) + '\t' + name + '\t' + field(mistake.played) + '\t' +
           field(mistake.opponent);
}

std::optional<Mistake> readMistake(const std::string &entry)
{
    std::vector<std::string> fields;
    std::istringstream in(entry);
    for (std::string field; std::getline(in, field, '\t');)
        fields.push_back(field);
    if (!entry.empty() && entry.back() == '\t')
        fields.emplace_back();
    if (fields.size() < 6)
        return std::nullopt;
    Mistake mistake;
    Board board;
    if (!board.setFen(fields[0]))
        return std::nullopt;
    mistake.fen = fields[0];
    mistake.move = legalMove(board, fields[1]);
    mistake.best = legalMove(board, fields[2]);
    const auto *label = std::find_if(std::begin(mistakeLabels), std::end(mistakeLabels), [&](const auto &l) { return fields[3] == l.second; });
    if (mistake.move.isNull() || mistake.best.isNull() || label == std::end(mistakeLabels))
        return std::nullopt;
    mistake.label = label->first;
    mistake.played = fields[4];
    mistake.opponent = fields[5];
    return mistake;
}

int dueMistake(const std::vector<Mistake> &mistakes, long long today, int shown)
{
    int best = -1;
    for (int i = 0; i < int(mistakes.size()); ++i)
        if (i != shown && mistakes[size_t(i)].review.due <= today && (best < 0 || mistakes[size_t(i)].review.due < mistakes[size_t(best)].review.due))
            best = i;
    return best;
}

int dueMistakes(const std::vector<Mistake> &mistakes, long long today)
{
    return int(std::count_if(mistakes.begin(), mistakes.end(), [&](const Mistake &m) { return m.review.due <= today; }));
}

} // namespace chess
