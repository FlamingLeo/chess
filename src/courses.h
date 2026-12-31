#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "board.h"

namespace chess {

// a line of a course: its moves from the usual starting position, or from a position of its own
struct CourseLine {
    std::string name;  // e.g. "Against 4...d6"
    std::string about; // what happens in it
    std::string fen;   // the position it starts from, "" for the usual one
    std::vector<Move> moves;
};

// An arrow on the board, or a circled square where `from` is `to`, for a note on a move: in green (G) where a piece
// protects or supports, red (R) where it attacks, yellow (Y) for a plan, or blue (B).
struct NoteArrow {
    int from;
    int to;
    char color;
    bool operator==(const NoteArrow &) const = default;
};

// An opening course: lines for one side, the main line first, and notes on their moves with arrows.
struct Course {
    std::string name; // e.g. "Italian Game"
    Color side = White;
    std::string about;
    std::vector<std::string> themes; // lichess puzzle themes, for the tactics' practice
    std::vector<CourseLine> lines;
    std::unordered_map<std::string, std::string> notes;             // by positionKey, a space and the move in UCI
    std::unordered_map<std::string, std::vector<NoteArrow>> arrows; // the notes' arrows, by the same keys

    // the note on `move` from the board's position, in any line, "" if it has none
    std::string note(const Board &board, Move move) const;
    // the arrows of that note, none if it has none
    std::vector<NoteArrow> noteArrows(const Board &board, Move move) const;
};

// Reads courses written as in courses/courses.txt into `courses`. Returns "" on success, otherwise what is wrong
// and on which row.
std::string readCourses(const std::string &text, std::vector<Course> &courses);

} // namespace chess
