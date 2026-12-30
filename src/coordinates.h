#pragma once

#include <string>
#include <vector>

// The coordinates trainer: its drills, the tricks that help to remember the squares' names and colours, and the note
// that fits a wrong answer.
namespace coordinates {

// Find the named square, name the marked square, or tell the named square's colour
enum class Drill { Find, Name, Colour };

bool isLight(int square);

struct Trick {
    std::string name;
    std::string text;                 // the trick, with examples
    std::vector<int> marked;          // squares ringed on the board while it is shown
    bool pieces = false;              // the starting position on the board while it is shown
    std::vector<int> asks;            // the squares its questions ask about
    std::vector<int> alsoMarked = {}; // squares ringed in a second colour while it is shown
    std::string ringNote = {};        // the sentence about the ringed squares, shown with them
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

} // namespace coordinates
