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

// Plays the moves of a line's text with its notes in braces, keeping the notes in `notes`. Returns "" or what is wrong.
std::string readMoves(const std::string &text, CourseLine &line, std::unordered_map<std::string, std::string> &notes)
{
    Board board;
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
            std::string note;
            std::istringstream words(text.substr(i + 1, end - i - 1));
            for (std::string word; words >> word;)
                note += (note.empty() ? "" : " ") + word;
            notes.emplace(pendingKey, note);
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
        } else if (field.word == "about") {
            (lineRow > 0 ? courses.back().lines.back().about : courses.back().about) = field.value;
        } else if (field.word == "line") {
            if (std::string error = finished(false); !error.empty())
                return error;
            courses.back().lines.emplace_back().name = field.value;
            lineRow = field.row;
        } else if (field.word == "moves") {
            if (lineRow == 0)
                return where + "moves before the first line of the course";
            if (std::string error = readMoves(field.value, courses.back().lines.back(), courses.back().notes); !error.empty())
                return where + error;
        } else {
            return where + "unknown field " + field.word;
        }
    }
    if (courses.empty())
        return "no course";
    return finished(true);
}

} // namespace chess
