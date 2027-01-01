#include "courses.h"

#include <cctype>
#include <sstream>

#include "openings.h"

namespace chess {

namespace {

std::string noteKey(const Board &board, Move move)
{
    return positionKey(board) + ' ' + uciName(move);
}

std::string trimmed(const std::string &s)
{
    const size_t first = s.find_first_not_of(" \t\r"), last = s.find_last_not_of(" \t\r");
    return first == std::string::npos ? std::string() : s.substr(first, last - first + 1);
}

// the legal move written as `san`, with or without its check sign and marks such as "!?"; null if none
Move fromSan(Board &board, std::string san)
{
    while (!san.empty() && std::string("+#!?").find(san.back()) != std::string::npos)
        san.pop_back();
    for (Move m : board.legalMoves()) {
        std::string name = board.san(m);
        while (!name.empty() && (name.back() == '+' || name.back() == '#'))
            name.pop_back();
        if (name == san)
            return m;
    }
    return {};
}

// the square named at `at` in `s`, as "e4"; -1 if there is none
int squareAt(const std::string &s, size_t at)
{
    if (at + 1 >= s.size() || s[at] < 'a' || s[at] > 'h' || s[at + 1] < '1' || s[at + 1] > '8')
        return -1;
    return makeSquare(s[at] - 'a', s[at + 1] - '1');
}

// Takes the arrows and circled squares out of a note's text, written as lichess writes them in comments: arrows as
// [%cal Gc6e5,Rc4f7], circles as [%csl Ge5]. Returns "" or what is wrong.
std::string takeArrows(std::string &note, std::vector<NoteArrow> &arrows)
{
    for (size_t at; (at = note.find('[')) != std::string::npos;) {
        const size_t end = note.find(']', at);
        if (end == std::string::npos)
            return "an arrow list without its closing ]";
        const std::string kind = note.substr(at + 1, 4);
        if (kind != "%cal" && kind != "%csl")
            return note.substr(at, end - at + 1) + " is neither arrows [%cal ...] nor circles [%csl ...]";
        const bool circles = kind == "%csl";
        std::istringstream items(note.substr(at + 5, end - at - 5));
        size_t count = 0;
        for (std::string item; std::getline(items, item, ',');) {
            item = trimmed(item);
            const int from = squareAt(item, 1), to = circles ? from : squareAt(item, 3);
            if (item.size() != (circles ? 3u : 5u) || std::string("GRYB").find(item[0]) == std::string::npos || from < 0 || to < 0)
                return item + (circles ? " is not a circle such as Ge5" : " is not an arrow such as Gc6e5");
            arrows.push_back({from, to, item[0]});
            ++count;
        }
        if (count == 0)
            return "an empty arrow list";
        note.erase(at, end - at + 1);
    }
    return {};
}

// Plays the moves of a line's text with its notes in braces, keeping the notes and their arrows in the course.
// Returns "" or what is wrong.
std::string readMoves(const std::string &text, CourseLine &line, Course &course)
{
    Board board;
    if (!line.fen.empty())
        board.setFen(line.fen);
    std::string pendingKey; // of the last move, for a note after it
    for (size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
        } else if (c == '{') {
            const size_t end = text.find('}', i);
            if (end == std::string::npos)
                return "a note without its closing }";
            if (pendingKey.empty())
                return "a note before the first move";
            std::string raw = text.substr(i + 1, end - i - 1), note;
            std::vector<NoteArrow> arrows;
            if (std::string error = takeArrows(raw, arrows); !error.empty())
                return error;
            std::istringstream words(raw);
            for (std::string word; words >> word;)
                note += (note.empty() ? "" : " ") + word;
            if (!note.empty())
                course.notes.emplace(pendingKey, note);
            if (!arrows.empty())
                course.arrows.emplace(pendingKey, arrows);
            i = end + 1;
        } else {
            size_t end = i;
            while (end < text.size() && !std::isspace(static_cast<unsigned char>(text[end])) && text[end] != '{')
                ++end;
            std::string token = text.substr(i, end - i);
            i = end;
            // a move number, alone or joined to its move, as in "1." or "1.e4"
            size_t digits = 0;
            while (digits < token.size() && std::isdigit(static_cast<unsigned char>(token[digits])))
                ++digits;
            if (digits > 0 && digits < token.size() && token[digits] == '.') {
                const size_t start = token.find_first_not_of('.', digits);
                token = start == std::string::npos ? std::string() : token.substr(start);
            }
            if (token.empty())
                continue;
            const Move m = fromSan(board, token);
            if (m.isNull())
                return token + " is not a legal move there";
            pendingKey = noteKey(board, m);
            line.moves.push_back(m);
            board.makeMove(m);
        }
    }
    return line.moves.empty() ? "the line " + line.name + " has no moves" : std::string();
}

} // namespace

std::string Course::note(const Board &board, Move move) const
{
    const auto found = notes.find(noteKey(board, move));
    return found == notes.end() ? std::string() : found->second;
}

std::vector<NoteArrow> Course::noteArrows(const Board &board, Move move) const
{
    const auto found = arrows.find(noteKey(board, move));
    return found == arrows.end() ? std::vector<NoteArrow>() : found->second;
}

std::string readCourses(const std::string &text, std::vector<Course> &courses)
{
    courses.clear();
    // each field with its row, its continued rows joined to it with spaces
    struct Field {
        int row;
        std::string word, value;
    };
    std::vector<Field> fields;
    std::istringstream in(text);
    int row = 0;
    for (std::string raw; std::getline(in, raw);) {
        ++row;
        const std::string value = trimmed(raw);
        if (value.empty() || raw.starts_with('#'))
            continue;
        if (std::isspace(static_cast<unsigned char>(raw[0]))) {
            if (fields.empty())
                return "row " + std::to_string(row) + ": a continued row without a field before it";
            fields.back().value += ' ' + value;
            continue;
        }
        const size_t space = value.find(' ');
        fields.push_back({row, value.substr(0, space), space == std::string::npos ? std::string() : trimmed(value.substr(space + 1))});
    }

    // a course or line without lines or moves is found when the next one starts, and reported on its own row
    int courseRow = 0, lineRow = 0;
    const auto finished = [&](bool course) -> std::string {
        if (lineRow > 0 && courses.back().lines.back().moves.empty())
            return "row " + std::to_string(lineRow) + ": the line " + courses.back().lines.back().name + " has no moves";
        if (course && courseRow > 0 && courses.back().lines.empty())
            return "row " + std::to_string(courseRow) + ": the course " + courses.back().name + " has no lines";
        return {};
    };
    for (const Field &field : fields) {
        const std::string where = "row " + std::to_string(field.row) + ": ";
        if (field.word == "course") {
            if (std::string error = finished(true); !error.empty())
                return error;
            courses.emplace_back().name = field.value;
            courseRow = field.row;
            lineRow = 0;
        } else if (courses.empty()) {
            return where + field.word + " before the first course";
        } else if (field.word == "side") {
            if (field.value != "white" && field.value != "black")
                return where + "the side is white or black, not " + field.value;
            courses.back().side = field.value == "white" ? White : Black;
        } else if (field.word == "group") {
            courses.back().group = field.value;
        } else if (field.word == "themes") {
            std::istringstream words(field.value);
            for (std::string word; words >> word;)
                courses.back().themes.push_back(word);
        } else if (field.word == "about") {
            (lineRow > 0 ? courses.back().lines.back().about : courses.back().about) = field.value;
        } else if (field.word == "line") {
            if (std::string error = finished(false); !error.empty())
                return error;
            courses.back().lines.emplace_back().name = field.value;
            lineRow = field.row;
        } else if (field.word == "fen") {
            if (lineRow == 0)
                return where + "a position before the first line of the course";
            if (!courses.back().lines.back().moves.empty())
                return where + "a position after the line's moves";
            if (Board board; !board.setFen(field.value))
                return where + field.value + " is not a position that can be set up";
            courses.back().lines.back().fen = field.value;
        } else if (field.word == "practice") {
            if (lineRow == 0)
                return where + "a practice position before the first line of the course";
            if (Board board; !board.setFen(field.value))
                return where + field.value + " is not a position that can be set up";
            courses.back().lines.back().practice.push_back(field.value);
        } else if (field.word == "moves") {
            if (lineRow == 0)
                return where + "moves before the first line of the course";
            if (std::string error = readMoves(field.value, courses.back().lines.back(), courses.back()); !error.empty())
                return where + error;
        } else {
            return where + "unknown field " + field.word;
        }
    }
    if (courses.empty())
        return "no course";
    return finished(true);
}

CourseFollow followCourses(const std::vector<Course> &courses, const std::vector<int> &chosen, Color side, Board start,
                           const std::vector<Move> &moves, int startPly)
{
    // each chosen course's positions: the lines with a move from each, and those that end in each
    struct Positions {
        std::unordered_map<std::string, std::vector<int>> moving, ending;
    };
    std::vector<Positions> positions(chosen.size());
    for (size_t c = 0; c < chosen.size(); ++c) {
        const Course &course = courses[size_t(chosen[c])];
        for (int l = 0; l < int(course.lines.size()); ++l) {
            const CourseLine &line = course.lines[size_t(l)];
            Board board;
            if (!line.fen.empty())
                board.setFen(line.fen);
            for (Move m : line.moves) {
                std::vector<int> &lines = positions[c].moving[positionKey(board)];
                if (lines.empty() || lines.back() != l)
                    lines.push_back(l);
                board.makeMove(m);
            }
            positions[c].ending[positionKey(board)].push_back(l);
        }
    }
    // the game's positions from startPly on with the side to move in each, and the courses that have each
    std::vector<std::string> keys;
    std::vector<Color> movers;
    for (int i = 0; i <= int(moves.size()); ++i) {
        if (i >= startPly) {
            keys.push_back(positionKey(start));
            movers.push_back(start.sideToMove());
        }
        if (i < int(moves.size()))
            start.makeMove(moves[size_t(i)]);
    }
    std::vector<std::vector<int>> having(keys.size());
    for (size_t k = 0; k < keys.size(); ++k)
        for (size_t c = 0; c < chosen.size(); ++c)
            if (positions[c].moving.count(keys[k]) || positions[c].ending.count(keys[k]))
                having[k].push_back(chosen[c]);
    // nothing unless one of the side's moves kept the game in a course
    bool entered = false;
    for (size_t k = 0; k + 1 < keys.size(); ++k)
        entered = entered || (movers[k] == side && !having[k + 1].empty());
    if (!entered)
        return {};
    CourseFollow follow;
    follow.following.assign(having.begin() + 1, having.end());
    // the last position in a course: left there where a course has a move for it and the game went on
    int lastIn = 0;
    for (int k = 0; k < int(keys.size()); ++k)
        if (!having[size_t(k)].empty())
            lastIn = k;
    if (lastIn + 1 < int(keys.size()))
        for (size_t c = 0; c < chosen.size(); ++c)
            if (const auto found = positions[c].moving.find(keys[size_t(lastIn)]); found != positions[c].moving.end())
                follow.leftLines.push_back({chosen[c], found->second});
    if (!follow.leftLines.empty())
        follow.left = startPly + lastIn;
    // the lines whose last position the game reached
    for (size_t k = 1; k < keys.size(); ++k)
        for (size_t c = 0; c < chosen.size(); ++c)
            if (const auto found = positions[c].ending.find(keys[k]); found != positions[c].ending.end())
                for (int l : found->second)
                    follow.finished.push_back({startPly + int(k) - 1, chosen[c], l});
    return follow;
}

} // namespace chess
