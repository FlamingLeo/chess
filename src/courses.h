#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "board.h"

namespace chess {

// a line of an opening course: its moves from the usual starting position
struct CourseLine {
    std::string name;  // e.g. "Against 4...d6"
    std::string about; // what happens in it
    std::vector<Move> moves;
};

// An opening course: lines for one side, the main line first, and notes on their moves.
struct Course {
    std::string name; // e.g. "Italian Game"
    Color side = White;
    std::string about;
    std::vector<CourseLine> lines;
    std::unordered_map<std::string, std::string> notes; // by positionKey, a space and the move in UCI

    // the note on `move` from the board's position, in any line, "" if it has none
    std::string note(const Board &board, Move move) const;
};

// Reads courses written as in courses/courses.txt into `courses`. Returns "" on success, otherwise what is wrong
// and on which row.
std::string readCourses(const std::string &text, std::vector<Course> &courses);

} // namespace chess
