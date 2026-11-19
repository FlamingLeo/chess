#include "openings.h"

#include <algorithm>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#include "pgn.h"

namespace chess {

std::string positionKey(const Board &board)
{
    const std::string fen = board.fen();
    return fen.substr(0, fen.rfind(' ', fen.rfind(' ') - 1));
}

int OpeningBook::load(const std::string &tsv)
{
    int added = 0;
    std::istringstream in(tsv);
    for (std::string line; std::getline(in, line);) {
        const size_t a = line.find('\t'), b = line.find('\t', a + 1);
        if (b == std::string::npos || line.starts_with("eco\t"))
            continue;
        Game game;
        if (!readPgn(line.substr(b + 1), game).empty())
            continue;
        Board board;
        for (Move m : game.moves)
            board.makeMove(m);
        const Opening opening{line.substr(0, a), line.substr(a + 1, b - a - 1)};
        byPosition_[positionKey(board)] = opening;
        lines_.push_back({opening, game.moves});
        ++added;
    }
    return added;
}

const Opening *OpeningBook::find(Board board) const
{
    for (;;) {
        if (const Opening *opening = exact(board))
            return opening;
        if (board.plies() == 0)
            return nullptr;
        board.unmakeMove();
    }
}

const Opening *OpeningBook::exact(const Board &board) const
{
    const auto it = byPosition_.find(positionKey(board));
    return it == byPosition_.end() ? nullptr : &it->second;
}

int OpeningBook::bookMoves(Board board, const std::vector<Move> &moves) const
{
    int count = 0;
    for (size_t i = 0; i < moves.size(); ++i) {
        board.makeMove(moves[i]);
        if (exact(board))
            count = int(i) + 1;
    }
    return count;
}

std::vector<OpeningLine> OpeningBook::lines() const
{
    std::vector<OpeningLine> out;
    std::unordered_map<std::string, size_t> byName; // index in out
    for (const OpeningLine &line : lines_) {
        const auto [it, added] = byName.try_emplace(line.opening.name, out.size());
        if (added)
            out.push_back(line);
        else if (line.moves.size() < out[it->second].moves.size())
            out[it->second] = line;
    }
    return out;
}

std::vector<OpeningLine> OpeningBook::linesUnder(const std::string &name) const
{
    std::vector<OpeningLine> out;
    for (const OpeningLine &line : lines_) {
        const std::string &n = line.opening.name;
        if (!name.empty() && n.starts_with(name) && (n.size() == name.size() || n[name.size()] == ':' || n[name.size()] == ','))
            out.push_back(line);
    }
    return out;
}

OpeningTree::OpeningTree(const std::vector<OpeningLine> &lines)
{
    for (const OpeningLine &line : lines) {
        Board board;
        for (Move m : line.moves) {
            std::vector<Next> &next = next_[positionKey(board)];
            board.makeMove(m);
            const auto it = std::find_if(next.begin(), next.end(), [m](const Next &n) { return n.move == m; });
            if (it == next.end())
                next.push_back({m, positionKey(board), 1});
            else
                ++it->lines;
        }
    }
    for (auto &[key, next] : next_)
        std::stable_sort(next.begin(), next.end(), [](const Next &a, const Next &b) { return a.lines > b.lines; });
}

std::vector<Move> OpeningTree::moves(const Board &board) const
{
    std::vector<Move> out;
    if (const auto it = next_.find(positionKey(board)); it != next_.end())
        for (const Next &n : it->second)
            out.push_back(n.move);
    return out;
}

bool OpeningTree::leadsTo(const Board &board, const std::set<std::string> &targets) const
{
    if (targets.empty())
        return false;
    // depth first through the positions after it, each once
    std::vector<std::string> todo{positionKey(board)};
    std::unordered_set<std::string> seen{todo.front()};
    while (!todo.empty()) {
        const std::string key = std::move(todo.back());
        todo.pop_back();
        if (targets.contains(key))
            return true;
        if (const auto it = next_.find(key); it != next_.end())
            for (const Next &n : it->second)
                if (seen.insert(n.key).second)
                    todo.push_back(n.key);
    }
    return false;
}

} // namespace chess
