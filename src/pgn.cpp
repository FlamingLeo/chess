#include "pgn.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace chess {

namespace {

// SAN without check marks, annotations and "=", castling with letters, so other programs' spellings match ours
std::string plainSan(std::string san)
{
    std::erase_if(san, [](char c) { return std::string_view("+#!?=").find(c) != std::string_view::npos; });
    if (san == "0-0" || san == "0-0-0")
        std::replace(san.begin(), san.end(), '0', 'O');
    return san;
}

// The legal move that SAN without marks (see plainSan) names with more than it needs, as in "Re8e2" for R8e2,
// "Ng1f3" for Nf3 or "e2-e4" for e4, or without the "x" of a capture: the piece's letter (none for a pawn), the
// file, the rank or both it moves from, "x" or "-", the square it moves to and the piece a pawn becomes. A pawn
// without the file it moves from does not take. Null unless exactly one legal move fits.
Move overspecifiedMove(Board &board, std::string san)
{
    static constexpr std::string_view letters = "NBRQK";
    const auto isFile = [](char c) { return c >= 'a' && c <= 'h'; };
    const auto isRank = [](char c) { return c >= '1' && c <= '8'; };
    // from the end: the piece a pawn becomes, the square moved to, "x" or "-"
    int promotion = NoPiece;
    if (!san.empty() && letters.find(san.back()) < 4) {
        promotion = Knight + int(letters.find(san.back()));
        san.pop_back();
    }
    if (san.size() < 2 || !isFile(san[san.size() - 2]) || !isRank(san.back()))
        return {};
    const int to = makeSquare(san[san.size() - 2] - 'a', san.back() - '1');
    san.resize(san.size() - 2);
    if (!san.empty() && (san.back() == 'x' || san.back() == '-'))
        san.pop_back();
    // from the start: the piece, the file and the rank it moves from
    size_t k = 0;
    const int type = k < san.size() && letters.find(san[k]) != std::string_view::npos ? Knight + int(letters.find(san[k++])) : Pawn;
    int fromFile = k < san.size() && isFile(san[k]) ? san[k++] - 'a' : -1;
    const int fromRank = k < san.size() && isRank(san[k]) ? san[k++] - '1' : -1;
    if (k != san.size())
        return {};
    if (type == Pawn && fromFile < 0)
        fromFile = fileOf(to);
    Move found{};
    for (Move m : board.legalMoves()) {
        if ((m.flags & Castling) || m.to != to || typeOf(board.at(m.from)) != type || m.promotion != promotion ||
            (fromFile >= 0 && fileOf(m.from) != fromFile) || (fromRank >= 0 && rankOf(m.from) != fromRank))
            continue;
        if (!found.isNull())
            return {};
        found = m;
    }
    return found;
}

bool isResult(const std::string &token)
{
    return token == "1-0" || token == "0-1" || token == "1/2-1/2" || token == "*";
}

std::string quoted(const std::string &value)
{
    std::string out = "\"";
    for (char c : value) {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + '"';
}

// the time of a "[%clk 0:02:59.8]" command in a comment, in seconds; -1 without one
double clockIn(const std::string &comment)
{
    const size_t at = comment.find("[%clk");
    if (at == std::string::npos)
        return -1;
    const size_t end = comment.find(']', at);
    const std::string time = comment.substr(at + 5, end == std::string::npos ? std::string::npos : end - at - 5);
    // hours, minutes and seconds, each part a number with a decimal point whatever the locale
    double seconds = 0;
    const char *p = time.c_str(), *last = p + time.size();
    for (int parts = 0;; ++parts) {
        while (std::isspace(static_cast<unsigned char>(*p)))
            ++p;
        double part;
        const auto [after, error] = std::from_chars(p, last, part);
        if (error != std::errc() || parts == 3)
            return -1;
        seconds = seconds * 60 + part;
        p = after;
        if (*p != ':')
            break;
        ++p;
    }
    while (std::isspace(static_cast<unsigned char>(*p)))
        ++p;
    return *p ? -1 : seconds;
}

} // namespace

std::string Game::tag(const std::string &name) const
{
    for (const auto &[key, value] : tags)
        if (key == name)
            return value;
    return {};
}

std::string clockComment(double seconds)
{
    const long long tenths = std::llround(seconds * 1000) / 100;
    char text[40];
    std::snprintf(text, sizeof text, "[%%clk %lld:%02lld:%02lld.%lld]", tenths / 36000, tenths / 600 % 60, tenths / 10 % 60, tenths % 10);
    return text;
}

std::string writePgn(const Game &game)
{
    std::string out;
    for (const auto &[name, value] : game.tags)
        if (name != "SetUp" && name != "FEN")
            out += '[' + name + ' ' + quoted(value) + "]\n";
    Board board;
    board.setFen(game.startFen);
    if (board.fen() != Board().fen())
        out += "[SetUp \"1\"]\n[FEN " + quoted(board.fen()) + "]\n";
    out += '\n';

    // numbered moves with their marks and comments, and the result, in lines of at most 80 characters; a Black move
    // is numbered at the start and after a comment
    std::vector<std::string> tokens;
    bool commented = false;
    for (size_t i = 0; i < game.moves.size(); ++i) {
        if (board.sideToMove() == White)
            tokens.push_back(std::to_string(board.fullmoveNumber()) + '.');
        else if (i == 0 || commented)
            tokens.push_back(std::to_string(board.fullmoveNumber()) + "...");
        tokens.push_back(board.san(game.moves[i]) + (i < game.marks.size() ? game.marks[i] : std::string()));
        commented = i < game.comments.size() && !game.comments[i].empty();
        if (commented)
            tokens.push_back("{ " + game.comments[i] + " }");
        board.makeMove(game.moves[i]);
    }
    const std::string result = game.tag("Result");
    tokens.push_back(result.empty() ? "*" : result);
    size_t length = 0;
    for (const std::string &token : tokens) {
        if (length > 0 && length + 1 + token.size() > 80) {
            out += '\n';
            length = 0;
        } else if (length > 0) {
            out += ' ';
            ++length;
        }
        out += token;
        length += token.size();
    }
    return out + '\n';
}

std::string readPgn(const std::string &text, Game &game)
{
    game = Game();
    Board board;
    bool found = false, inMoves = false;
    int depth = 0; // of variations, which are skipped
    const size_t n = text.size();
    size_t i = 0;
    while (i < n) {
        const char c = text[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
            continue;
        }

        // a tag, [Name "value"]; after the moves, the next game
        if (c == '[') {
            if (inMoves)
                break;
            size_t j = i + 1;
            while (j < n && !std::isspace(static_cast<unsigned char>(text[j])) && text[j] != '"' && text[j] != ']')
                ++j;
            const std::string name = text.substr(i + 1, j - i - 1);
            while (j < n && text[j] != '"' && text[j] != ']')
                ++j;
            std::string value;
            if (j < n && text[j] == '"') {
                for (++j; j < n && text[j] != '"'; ++j) {
                    if (text[j] == '\\' && j + 1 < n)
                        ++j;
                    value += text[j];
                }
            }
            while (j < n && text[j] != ']' && text[j] != '\n')
                ++j;
            i = j + 1;
            if (name == "FEN")
                game.startFen = value;
            else if (name != "SetUp")
                game.tags.emplace_back(name, value);
            found = true;
            continue;
        }

        // comments and variations; a clock time in a comment after a move is the mover's time left
        if (c == '{' || c == ';') {
            const size_t end = text.find(c == '{' ? '}' : '\n', i);
            if (c == '{' && depth == 0 && !game.moves.empty()) {
                if (const double clock = clockIn(text.substr(i + 1, end == std::string::npos ? std::string::npos : end - i - 1));
                    clock >= 0) {
                    game.clocks.resize(game.moves.size(), -1);
                    game.clocks.back() = clock;
                }
            }
            i = end == std::string::npos ? n : end + 1;
            continue;
        }
        if (c == '(' || c == ')') {
            depth = std::max(0, depth + (c == '(' ? 1 : -1));
            ++i;
            continue;
        }

        // a move, move number, result or annotation
        size_t j = i;
        while (j < n && !std::isspace(static_cast<unsigned char>(text[j])) && std::string_view("{};()[").find(text[j]) == std::string_view::npos)
            ++j;
        std::string token = text.substr(i, std::max<size_t>(j - i, 1));
        i = std::max(j, i + 1);
        if (depth > 0)
            continue;
        if (!inMoves) {
            inMoves = true;
            if (!board.setFen(game.startFen))
                return "The FEN tag holds no valid position.";
        }
        found = true;
        if (isResult(token)) {
            if (token != "*" && game.tag("Result").empty())
                game.tags.emplace_back("Result", token);
            break;
        }
        if (token[0] == '$' || token == "e.p.")
            continue;
        // a move number, also when the move follows without a space as in "1.e4"
        size_t k = 0;
        while (k < token.size() && std::isdigit(static_cast<unsigned char>(token[k])))
            ++k;
        if (k > 0 && (k == token.size() || token[k] == '.')) {
            while (k < token.size() && token[k] == '.')
                ++k;
            token.erase(0, k);
            if (token.empty())
                continue;
        }
        const std::string wanted = plainSan(token);
        Move move{};
        for (Move m : board.legalMoves())
            if (((m.flags & Castling) || wanted.find(squareName(m.to)) != std::string::npos) && plainSan(board.san(m)) == wanted) {
                move = m;
                break;
            }
        if (move.isNull())
            move = overspecifiedMove(board, wanted);
        if (move.isNull())
            return "Move " + std::to_string(board.fullmoveNumber()) + (board.sideToMove() == White ? ". " : "... ") + token +
                   " is not legal.";
        board.makeMove(move);
        game.moves.push_back(move);
    }
    if (!found)
        return "No game found.";
    if (!inMoves && !board.setFen(game.startFen))
        return "The FEN tag holds no valid position.";
    if (!game.clocks.empty())
        game.clocks.resize(game.moves.size(), -1);
    return {};
}

std::vector<std::string> splitGames(const std::string &text)
{
    std::vector<std::string> games;
    size_t start = 0;
    bool moves = false; // since the last tag
    const auto add = [&](size_t end) {
        const std::string game = text.substr(start, end - start);
        if (std::any_of(game.begin(), game.end(), [](char c) { return !std::isspace(static_cast<unsigned char>(c)); }))
            games.push_back(game);
        start = end;
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '{' || c == ';') {
            i = text.find(c == '{' ? '}' : '\n', i);
            if (i == std::string::npos)
                break;
        } else if (c == '[') {
            if (moves)
                add(i);
            moves = false;
            // to the end of the tag, past a quoted value
            bool quoted = false;
            for (++i; i < text.size() && text[i] != '\n' && (quoted || text[i] != ']'); ++i) {
                if (text[i] == '\\' && quoted)
                    ++i;
                else if (text[i] == '"')
                    quoted = !quoted;
            }
        } else if (!std::isspace(static_cast<unsigned char>(c))) {
            moves = true;
        }
    }
    add(text.size());
    return games;
}

} // namespace chess
