#pragma once

#include <string>
#include <vector>

#include "board.h"

// The coordinates trainer: its drills, the tricks that help to remember the squares' names and colours and to read
// moves, and the note that fits a wrong answer.
namespace coordinates {

// Find the named square, name the marked square, tell the named square's colour, or play the named move
enum class Drill { Find, Name, Colour, Move };

// The kinds of moves the move drill asks, by what their names show: a piece or pawn and its square, a capture,
// castling, a piece named by the file or rank it comes from, and check, mate or promotion
enum class MoveKind { None, Plain, Capture, Castling, Ambiguous, Special };

bool isLight(int square);

struct Trick {
    std::string name;
    std::string text;                 // the trick, with examples
    std::vector<int> marked;          // squares ringed on the board while it is shown
    bool pieces = false;              // the starting position on the board while it is shown
    std::vector<int> asks;            // the squares its questions ask about
    std::vector<int> alsoMarked = {}; // squares ringed in a second colour while it is shown
    std::string ringNote = {};        // the sentence about the ringed squares, shown with them
    MoveKind moveKind = MoveKind::None; // the moves its questions ask, in the move drill
};
const std::vector<Trick> &tricks(Drill drill);

// The note after `answered` was given for `asked`: the quarter `asked` is in if the answer is in another, the piece
// that starts on its file if the file is wrong, what happens on its rank if the rank is wrong, and the rule of a long
// diagonal it is on.
std::string squareNote(int asked, int answered);
// the colour of `asked`, counted out
std::string colourNote(int asked);

// a square at random from `from`, or from the whole board if it is empty, other than `last` where there is another
int pick(const std::vector<int> &from, int last);

// the kind of `move`'s name in `board`
MoveKind moveKind(chess::Board board, chess::Move move);
// a legal move of `kind` at random, a pawn promoting only to a queen; a null move if there is none
chess::Move pickMove(chess::Board board, MoveKind kind);
// The note after `played` was played for `asked` in `board`: what each part of the asked move's name means.
std::string moveNote(chess::Board board, chess::Move asked, chess::Move played);

} // namespace coordinates
