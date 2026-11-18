#include "openings.h"

#include <sstream>
#include <unordered_map>

#include "pgn.h"

namespace chess {

namespace {

// the position, side to move, castling rights and en passant square, without the move counters
std::string positionKey(const Board &board)
{
    const std::string fen = board.fen();
    return fen.substr(0, fen.rfind(' ', fen.rfind(' ') - 1));
}

} // namespace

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

} // namespace chess
