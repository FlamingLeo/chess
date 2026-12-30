#include "coordinates.h"

#include <random>

#include "board.h"

using namespace chess;

namespace coordinates {

namespace {

int sq(const char *name)
{
    return makeSquare(name[0] - 'a', name[1] - '1');
}

std::vector<int> squares(std::initializer_list<const char *> names)
{
    std::vector<int> out;
    for (const char *name : names)
        out.push_back(sq(name));
    return out;
}

bool onDarkDiagonal(int s)
{
    return fileOf(s) == rankOf(s);
}

bool onLightDiagonal(int s)
{
    return fileOf(s) + rankOf(s) == 7;
}

std::vector<int> diagonals()
{
    std::vector<int> out;
    for (int s = 0; s < 64; ++s)
        if (onDarkDiagonal(s) || onLightDiagonal(s))
            out.push_back(s);
    return out;
}

std::vector<int> allSquares()
{
    std::vector<int> out(64);
    for (int s = 0; s < 64; ++s)
        out[size_t(s)] = s;
    return out;
}

std::vector<int> ranks(std::initializer_list<int> numbers)
{
    std::vector<int> out;
    for (int s = 0; s < 64; ++s)
        for (int n : numbers)
            if (rankOf(s) == n - 1)
                out.push_back(s);
    return out;
}

// the queen's side of White's half and the king's side of Black's
std::vector<int> quarters()
{
    std::vector<int> out;
    for (int s = 0; s < 64; ++s)
        if ((fileOf(s) < 4) == (rankOf(s) < 4))
            out.push_back(s);
    return out;
}

std::string fileName(int s)
{
    return std::string(1, char('a' + fileOf(s)));
}

std::string quarterSentence(int s)
{
    return squareName(s) + (fileOf(s) < 4 ? " is on the queen's side (files a to d)" : " is on the king's side (files e to h)") +
           (rankOf(s) < 4 ? ", in White's half (ranks 1 to 4)." : ", in Black's half (ranks 5 to 8).");
}

std::string fileSentence(int s)
{
    static const char *pieces[8] = {"a rook's: the rooks start on a1 and h1",     "a knight's: the knights start on b1 and g1",
                                    "a bishop's: the bishops start on c1 and f1", "the queen's: the queen starts on d1",
                                    "the king's: the king starts on e1",          "a bishop's: the bishops start on c1 and f1",
                                    "a knight's: the knights start on b1 and g1", "a rook's: the rooks start on a1 and h1"};
    return "The " + fileName(s) + "-file is " + pieces[fileOf(s)] + ".";
}

std::string rankSentence(int s)
{
    static const char *ranks[8] = {"Rank 1 is White's back rank, where White's pieces start.",
                                   "Rank 2 is where White's pawns start.",
                                   "Rank 3 is just in front of White's pawns.",
                                   "Rank 4 is where White's pawns land with a double step, as in e4.",
                                   "Rank 5 is where Black's pawns land with a double step, as in e5.",
                                   "Rank 6 is just in front of Black's pawns.",
                                   "Rank 7 is where Black's pawns start.",
                                   "Rank 8 is Black's back rank, where Black's pieces start."};
    return ranks[rankOf(s)];
}

std::string diagonalSentence(int s)
{
    if (onDarkDiagonal(s))
        return squareName(s) + " is on the long diagonal from a1 to h8, where the file's number matches the rank.";
    if (onLightDiagonal(s))
        return squareName(s) + " is on the long diagonal from a8 to h1, where the file's number and the rank add up to 9.";
    return {};
}

std::mt19937 &random()
{
    static std::mt19937 generator{std::random_device{}()};
    return generator;
}

} // namespace

bool isLight(int square)
{
    return (fileOf(square) + rankOf(square)) % 2 == 1;
}

const std::vector<Trick> &tricks(Drill drill)
{
    static const std::vector<Trick> squareTricks = {
        {"Halves and quarters",
         "Files a to d are the queen's side, e to h the king's side. Ranks 1 to 4 are White's half, 5 to 8 Black's. Find the "
         "quarter first, then the square in it.",
         quarters(), false, allSquares(), {},
         "The ringed squares are the queen's side of White's half and the king's side of Black's."},
        {"The pieces' files",
         "Each piece starts on a file of its own: the rooks on a and h, the knights on b and g, the bishops on c and f, the queen "
         "on d and the king on e. Look for the piece of the file.",
         {}, true, ranks({3, 4, 5, 6})},
        {"The pieces' ranks",
         "White's pieces start on rank 1 and the pawns on rank 2; Black's pawns on rank 7 and the pieces on rank 8. A pawn's "
         "double step lands on rank 4 for White, as in e4, and on rank 5 for Black, as in e5.",
         {}, true, ranks({1, 2, 4, 5, 7, 8})},
        {"The long diagonals",
         "Number the files a = 1 to h = 8. On the long diagonal from a1 to h8 the file's number matches the rank: b2, c3, f6. On "
         "the one from a8 to h1 they add up to 9: b7, d5, e4.",
         diagonals(), false, diagonals()},
        {"The centre",
         "d4, e4, d5 and e5 are the centre. In front of it are the knights' best squares: c3 and f3 for White, c6 and f6 for "
         "Black.",
         squares({"d4", "e4", "d5", "e5"}), false, squares({"d4", "e4", "d5", "e5", "c3", "f3", "c6", "f6"}),
         squares({"c3", "f3", "c6", "f6"}), "The centre is ringed in yellow, the knights' squares in blue."},
    };
    static const std::vector<Trick> colourTricks = {
        {"The corners",
         "a1 is dark and h1 is light: light on the right, for both players. So a8 is light and h8 is dark.",
         squares({"a1", "h1", "a8", "h8"}), false, squares({"a1", "h1", "a8", "h8", "b1", "g1", "a2", "h2", "a7", "h7", "b8", "g8"})},
        {"Counting",
         "Number the files a = 1 to h = 8 and add the rank. An even total is dark, an odd one light: e4 is 5 + 4 = 9, so light; "
         "c3 is 3 + 3 = 6, so dark.",
         {}, false, allSquares()},
        {"Diagonals keep their colour",
         "All squares of a diagonal have one colour: a1 to h8 is dark, a8 to h1 light. Squares next to each other on a rank or "
         "file never share a colour.",
         diagonals(), false, diagonals()},
        {"The queens on their colour",
         "Each queen starts on her own colour: White's on d1, a light square, Black's on d8, a dark one. The kings start on the "
         "other colour: e1 dark, e8 light.",
         squares({"d1", "d8", "e1", "e8"}), false, squares({"d1", "d8", "e1", "e8", "d4", "e4", "d5", "e5"})},
    };
    return drill == Drill::Colour ? colourTricks : squareTricks;
}

std::string squareNote(int asked, int answered)
{
    std::vector<std::string> parts;
    if (fileOf(asked) / 4 != fileOf(answered) / 4 || rankOf(asked) / 4 != rankOf(answered) / 4)
        parts.push_back(quarterSentence(asked));
    if (fileOf(asked) != fileOf(answered))
        parts.push_back(fileSentence(asked));
    if (rankOf(asked) != rankOf(answered))
        parts.push_back(rankSentence(asked));
    if (const std::string diagonal = diagonalSentence(asked); !diagonal.empty())
        parts.push_back(diagonal);
    std::string note;
    for (const std::string &part : parts)
        note += (note.empty() ? "" : " ") + part;
    return note;
}

std::string colourNote(int asked)
{
    static const char *ordinals[8] = {"1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th"};
    const int file = fileOf(asked) + 1, rank = rankOf(asked) + 1, total = file + rank;
    return squareName(asked) + (isLight(asked) ? " is light: " : " is dark: ") + fileName(asked) + " is the " + ordinals[file - 1] +
           " file, and " + std::to_string(file) + " + " + std::to_string(rank) + " = " + std::to_string(total) +
           (total % 2 == 0 ? " is even." : " is odd.");
}

int pick(const std::vector<int> &from, int last)
{
    const std::vector<int> &pool = from.empty() ? allSquares() : from;
    std::vector<int> choices;
    for (int s : pool)
        if (s != last)
            choices.push_back(s);
    if (choices.empty())
        return pool.front();
    return choices[std::uniform_int_distribution<size_t>(0, choices.size() - 1)(random())];
}

} // namespace coordinates
