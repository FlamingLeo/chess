#pragma once

#include <array>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "board.h"

namespace chess {

// An engine's evaluation of a position for the side to move: centipawns, or with mate the moves until mate,
// positive if that side mates and negative if it gets mated; 0 if it is checkmated already.
struct Score {
    bool mate = false;
    int value = 0;
    bool operator==(const Score &) const = default;
};

// Whether a score is Stockfish's for a position the endgame tablebases decide as won or lost: 20000 centipawns less
// the half-moves to the position they decide, for the side that wins. Their draws are 0.
inline bool tablebaseScore(Score score) { return std::abs(score.value) > 19000; }

// A move an engine considers in a position: its score for the side to move and the moves it expects, this one
// first.
struct EngineLine {
    Score score;
    std::vector<Move> moves;
};

// What an engine found in a position, the best line first; empty if it found nothing. Where the game has ended
// there is one line without moves: checkmate (mate 0) or stalemate (0).
using Evaluation = std::vector<EngineLine>;

// A line seen from the position after its first move: its score for the opponent and its other moves.
Evaluation lineAfter(const EngineLine &line);

// The chances in percent (0 to 100) of the side a score is for, as lichess computes them: a logistic curve over
// centipawns capped at ±1000, which a mate counts as.
double winPercent(Score score);

// The chances a move lost, 0 to 1: the mover's win percent before it minus after it, divided by 100, and 0 if
// they rose. `before` is the score of the position before the move, for the mover; `after` the score of the
// position after it, for the opponent.
double chancesLost(Score before, Score after);

// A move's accuracy in percent, from the mover's chances before and after it, by lichess's formula.
double moveAccuracy(double winBefore, double winAfter);

// Each side's accuracy over a game, from White's chances in each position, the first one before the first move.
// This is lichess's game accuracy: the average of a mean weighted by how much the chances swing around each
// move and the harmonic mean of the move accuracies. Empty if a side has no moves.
std::optional<std::array<double, 2>> gameAccuracy(const std::vector<double> &whiteWinPercents, Color firstMover);
// Each side's accuracy over the moves from index `from` up to before `to`, by the same formula, with the weights
// from the whole game; empty for a side without moves there.
std::array<std::optional<double>, 2> accuracyBetween(const std::vector<double> &whiteWinPercents, Color firstMover, int from, int to);

// The phases of a game as lichess divides them, by the positions where they start, 0 being the first. The
// middlegame starts at the first position with at most 10 queens, rooks, bishops and knights, with fewer than 4
// pieces of a side on its first rank, or with the two sides' pieces mixed together (lichess's mixedness, of each 2x2
// block of squares by how many pieces of each side it holds and how far up the board it is, over 150); the endgame
// at the first position with at most 6 of those pieces. Empty where a phase does not start, and no middlegame where
// the endgame starts at the same position.
struct Phases {
    std::optional<int> middlegame;
    std::optional<int> endgame;
    bool operator==(const Phases &) const = default;
};
Phases gamePhases(Board board, const std::vector<Move> &moves);
// The moves of the opening, the middlegame and the endgame of a game of `moves` moves with these phases, from
// gamePhases: each as the index of its first move and the index after its last, both the same where it has none. A
// move is in the phase of the position it is played in.
std::array<std::pair<int, int>, 3> phaseMoves(const Phases &phases, int moves);

// What kind of move it was, from best to worst after Book
enum class Label { Book, Brilliant, Great, Tricky, Best, Excellent, Good, Inaccuracy, Mistake, Miss, Blunder };
inline constexpr int labelCount = 11;

// A move's label from the chances it lost, with chess.com's limits: Best for the engine's choice or no loss,
// then up to 0.02 Excellent, up to 0.05 Good, up to 0.10 Inaccuracy, up to 0.20 Mistake, and Blunder above.
// Book moves are labelled by the caller.
Label classify(double lost, bool engineChoice);

// A score of a position for `side`, the side to move there, as lichess writes it in a PGN comment: for White, in
// pawns as in "[%eval 0.17]", or with mate the moves until it, as in "[%eval #-2]" where Black mates in 2.
std::string pgnEval(Score score, Color side);

// A label's mark after a move in PGN: "!!" Brilliant, "!" Great, "!?" Tricky, "?!" Inaccuracy, "?" Mistake and Miss,
// "??" Blunder, "" for the others.
std::string labelMark(Label label);

// How a position stands for a side, by the side's chances (winPercent): winning from winningChances percent
// (about +2.0), better from betterChances (about +0.7), level between those of the two sides.
enum class Standing { Losing, Worse, Level, Better, Winning };
inline constexpr double betterChances = 56;
inline constexpr double winningChances = 68;
Standing standing(double win);

// What a move gives up, in pawns (knight and bishop 3, rook 5, queen 9): the mover's material before it less what
// the mover is left with after the opponent's best captures straight after it (captures and queen promotions; every
// move while in check, a mate counting as a loss of 100), in all and in pieces other than pawns along the same
// captures. Negative where it wins.
struct Sacrifice {
    int material = 0;
    int pieces = 0;
    bool operator==(const Sacrifice &) const = default;
};
Sacrifice sacrificedMaterial(Board board, Move move);

// Why a move was good or bad, as far as the board and Stockfish's lines show it for sure; one reason at most, none
// for a book move. Mates come first, from Stockfish's scores, a mate allowed or missed only for a move labelled
// Inaccuracy or worse. Then, for such a move, the material it loses or misses, by each line's material after its
// first reasonPlies half-moves from the position before the move and on while it captures, the captures after
// those played out (a line whose captures run into a mate says nothing), with the pieces each side takes along it,
// less those that trade evenly (of the same value, on the same square first). The move counts if it leaves at
// least a pawn less than the best line. Its reason is what the opponent's reply wins, if the best line loses a
// pawn at most and the reply's line wins at least as much as the best line from the position before the move, a
// single pawn only where the reply is a capture or a check; otherwise what the best line wins, if at least as
// much, where its first move is a capture or a check and the played line takes none of its pieces (none of the
// same type, no pawn on the same square). For a good move (Good or better) that takes nothing, what it threatens:
// a mate, or at least threatGain in material, that the mover would win with another move, by a line that takes
// something and does not start with a capture the mover could make before the move.
inline constexpr int reasonPlies = 4;
inline constexpr int threatGain = 2;
// One thing a move does, which a sentence names after the move, as in "Nc6 develops the knight"
struct Deed {
    enum class Kind {
        TakesBack,        // takes back `piece`, which took on the last move
        Wins,             // wins won[] for given[], as in Reason, by the captures it starts
        Trades,           // trades `piece` for `other`
        Promotes,         // promotes to `piece`
        Saves,            // moves `piece`, which the opponent threatened to take, to safety
        Defends,          // defends `piece` on `square`, which the opponent threatened to take
        Stops,            // stops the opponent's `move`, which mates in `mate` moves if `mate`
        Attacks,          // attacks `piece` on `square`, which can be taken for gain
        Pins,             // pins `piece` on `square` to `other`
        Castles,          //
        Develops,         // brings `piece` out from its first square
        ClaimsCentre,     // a pawn to the centre in the opening
        Frees,            // frees `piece` on `square`, a bishop on its first square
        PreparesCastling, // clears the way for castling
        OpenFile,         // puts the rook on the open file of `square`
        HalfOpenFile,     // puts the rook on the file of `square`, which has only the opponent's pawns
        ConnectsRooks,    // leaves the rooks on the first rank with nothing between them
        PushesPassed,     // pushes a passed pawn
        CreatesPassed,    // makes a passed pawn, the moved one or the one on `square`
        KingToPassed,     // in the endgame, brings the king closer to the passed pawn on `square`
        KingToCentre,     // in the endgame, brings the king towards the centre
        KingToPawns,      // in the endgame, brings the king closer to the pawns
        Blocks,           // stands in front of the opponent's passed pawn on `square`
        Prepares,         // makes `move` possible, the one Stockfish would play next
        Provokes,         // a check answered by the opponent's `move`, after which the mover's `back` returns the piece
        ThreatensMate,    // a capture after which the mover would mate in `mate`, starting with `move`
    };
    Kind kind;
    PieceType piece = NoPiece, other = NoPiece;
    int square = -1;
    std::string move = {}; // in SAN
    int mate = 0;
    std::vector<std::pair<PieceType, int>> won = {};
    std::vector<PieceType> given = {};
    bool exact = true;
    std::string back = {}; // in SAN
    bool operator==(const Deed &) const = default;
};

struct Reason {
    enum class Kind {
        None,
        AllowsMate,      // the opponent mates in `mate` moves, starting with `move`, and could not before
        MissesMate,      // `move` would have mated in `mate`, which the move played does not
        MissesDraw,      // `move` would have drawn by perpetual check, where the move played loses at least a pawn
        ForcesMate,      // the move mates in `mate` moves
        ThreatensMate,   // with another move, the mover would mate in `mate`, starting with `move`
        Hangs,           // the opponent's reply `move` takes won[0] for nothing
        Allows,          // the opponent's reply `move` starts a line that wins material
        MissedWin,       // `move` would have won material
        MissedRecapture, // `move` would have taken back won[0], the piece that took the mover's on the last move
        Threatens,       // with another move, the mover would win material, starting with `move`
        // the reasons of labelReason, for the move `played`:
        GivesUp,      // the move gives up won[] for given[], and forces mate in `mate`, or else `move`, the next best, leaves `score`
                      // and the standing `from`, where that is worse than `to`, the move's
        OnlyGood,     // only the moves in `good` keep the chances; `move`, the next best, leaves `score`
        MissedChance, // the opponent's last move gave chances away that the move does not take
        Turns,        // the position stood `from` for the mover and stands `to` after the move
        LosesGround,  // the move loses chances, but the position stands `to` for the mover as before
        Ends,         // the move ends the game: `ending`
        Does,         // the move does `deeds`
        LetsReply,    // the move allows the opponent's `move`, which does `deeds`
        BetterWas,    // `move`, the best move, would have done `deeds`, or else been followed by `line`
        Continues,    // Stockfish expects `line` next, from the opponent's reply on
    };
    Kind kind = Kind::None;
    int mate = 0;
    std::string move = {}; // in SAN
    // what the line takes and the squares it is taken on, -1 where it is taken back there, and what it gives for that
    // of other types; not exact where the material won is not just these pieces, e.g. with a promotion
    std::vector<std::pair<PieceType, int>> won = {};
    std::vector<PieceType> given = {};
    bool exact = true;
    std::string played = {};            // in SAN
    std::vector<std::string> good = {}; // in SAN, `played` first
    Score score = {};                   // for the mover
    Standing from = Standing::Level, to = Standing::Level;
    Result ending = Result::Ongoing;
    std::vector<Deed> deeds = {};
    std::vector<std::string> line = {}; // in SAN, the first move with its number and White's moves with theirs, up to two of the mover's
    bool operator==(const Reason &) const = default;
};
// `board` is the position before `move`; `before` and `after` are Stockfish's lines there and after the move, and
// `threat` its lines in threatPosition(board, move), where it searched that.
Reason explainMove(const Board &board, Move move, Label label, const Evaluation &before, const Evaluation &after, const Evaluation *threat = nullptr);
// Up to two things `move` does from `board`, of different kinds and on different squares (that of a capture for
// Prepares), in the order a sentence names them (castling and developing first, the others in the order below). `after` is Stockfish's line after the move, its score for the opponent; `threat` its
// line in threatPosition(board, move) and `opponentThreat` its line in `board` with the opponent to move instead,
// where it searched those. Only Promotes for a move that takes nothing where `after` starts by taking the moved
// piece for gain (by the captures from there). In this order:
// - Promotes; then for a capture TakesBack where the last move took on its square a piece worth at least as much as
//   the one it takes back, else Wins where the captures
//   along `after` gain at least a pawn (pieces traded evenly left out, those taken later first), or Trades where they
//   gain nothing and the moved piece, worth as much as the one it takes, is taken back; for a check that takes
//   nothing, Wins where the captures along `after` gain at least a pawn and more than the mover's first of them would
//   have gained if made before the check; then for a capture, ThreatensMate where `threat` mates and `after` does not
//   take the moved piece next.
// - Against what `opponentThreat` wins, where `after` does not start with its first move unless that mates: a mate
//   in 1 or 2 that `after` no longer holds (Stops); where that move takes the moved piece and wins a mate or at least
//   a pawn, and the move does not take the piece that would make it, Saves if the piece now stands where it cannot
//   be taken for gain and `after` does not take it in the opponent's next two moves; a longer mate `after` no longer
//   holds (Stops); where the move takes the piece that would make the threat's first move, only Stops of a threat
//   that takes, for Trades or a capture without TakesBack or Wins that `after` does not take next; at least a pawn by
//   captures starting with that move, where the move gives no check and `after` does not take the threatened piece
//   in the opponent's next two moves: Defends where the piece has more defenders, else Stops where that move is no
//   longer possible or no longer wins a pawn by the captures after it; else, for a move that takes nothing and gives
//   no check, at least 10% of the chances, where its first move is no longer possible or its piece can now be taken
//   there for gain (Stops).
// - Pins: a bishop, rook or queen moved in front of the opponent's piece with a more valuable one behind it, the king
//   or one worth more than the moved piece, where the piece in front cannot take it but has a move off the line, and
//   `after` does not take the moved piece next.
// - Attacks: the moved piece, where it cannot be taken for gain itself and `after` does not take it next, attacks the
//   opponent's most valuable piece other than the king that it can take for gain (undefended, or worth more than the
//   attacker), could not be before and Wins does not take.
// - Castles; Develops (a knight or bishop from its first square); ConnectsRooks; OpenFile or HalfOpenFile for a rook
//   moved to another file.
// - PushesPassed; CreatesPassed (the most advanced pawn that became passed, unless that is the moved one and `after`
//   takes it next); Blocks.
// - In the endgame (at most 6 knights, bishops, rooks and queens), a king move that brings the king closer:
//   KingToPassed, else KingToCentre, else KingToPawns.
// - PreparesCastling: castling would be possible after it with the mover to move again, and was not before, nor was
//   the mover in check.
// - Up to move 12 and before the endgame: ClaimsCentre for a pawn to d4 or e4 (d5 or e5 for Black); Frees for a
//   bishop on its first square that reaches at least 2 more squares.
// - Prepares: `threat`'s first move, other than castling, where it was not possible before the move and the mover was
//   not in check; of the moved piece, only a capture it could not make from where it stood, where it cannot be taken
//   for gain and `after` does not take it next.
// Where `after` takes nothing and then moves the piece straight back, none of Pins, Attacks, Develops,
// ConnectsRooks, OpenFile, HalfOpenFile, Blocks, the king deeds, PreparesCastling and Prepares, and for a check
// that takes nothing Provokes; where it moves the piece back as the mover's second move, none of those but Pins and
// Attacks.
std::vector<Deed> moveDeeds(const Board &board, Move move, const EngineLine &after, const EngineLine *threat = nullptr,
                            const EngineLine *opponentThreat = nullptr);
// Why a move got its label where explainMove does not tell it, from the board and Stockfish's lines there,
// `before`, all of them, and after the move, `after`, and as for moveDeeds; none for a book move. First how a move
// that ends the game ends it. Brilliant: what the move gives up (the pieces of the captures straight after it, as in
// sacrificedMaterial, less those that trade evenly, inexact where that is not what it gives up in all) and the mate it
// forces, or else the next best move's score, and where the next best leaves a worse standing than the move, both
// standings. Great, where the listed moves that keep the chances are followed by one
// that loses greatGap or more: those moves and the next one's score. Miss: the move alone. Inaccuracy, Mistake and
// Blunder: what the opponent's best reply does (one of Promotes, Wins, Saves, Pins, Attacks, PushesPassed,
// CreatesPassed, KingToPassed; Wins only where the move and the reply's line leave the mover down in material); else, unless `answerHidden`, what the best move would have done that the move does
// not (and no mate stopped where `after` holds none for the opponent), or else its line;
// else how the position stood with the best move and stands after the move, Turns where those differ. Other moves:
// what they do, where the opponent mates only Promotes, TakesBack, Wins, Trades, Saves and Stops and else nothing;
// else for Best and Excellent the only good moves as for Great; else the mover's next two moves in `after`.
Reason labelReason(const Board &board, Move move, Label label, const Evaluation &before, const Evaluation &after, const Evaluation *threat = nullptr,
                   const Evaluation *opponentThreat = nullptr, bool answerHidden = false);
// An arrow on the board for a note on a move, or a ring around a square where `from` is `to`: a threat (a capture or
// mate, made or stopped), a defence, or a plan
struct ReasonArrow {
    enum class Kind { Threat, Defence, Plan };
    Kind kind;
    int from;
    int to;
    bool operator==(const ReasonArrow &) const = default;
};
// The arrows for a reason of moveReason for `move` from `board`, with `after` Stockfish's lines after the move:
// - the opponent's reply named by AllowsMate, Hangs, Allows and LetsReply, and the mover's move named by
//   ThreatensMate and Threatens, as threats;
// - for Does: from the moved piece to the piece it attacks or pins (threats) or defends (a defence, or a ring around
//   the defended piece where the moved piece does not attack its square); the opponent's move it stops and the mate
//   it threatens (threats); the move it prepares, and the reply it provokes and the move after that (plans);
// - for Continues: the mover's next two moves in `after` (plans), and a move of the opponent's before them that one of
//   them takes on the square of (a threat).
// A move named in SAN is the legal move written so in the position it is made in; none where there is none.
std::vector<ReasonArrow> reasonArrows(const Board &board, Move move, const Reason &reason, const Evaluation &after);
// Whether the reason names moves or material of Stockfish's line after the move, so that its text goes with that line
// and not with another search of the position.
bool citesReply(const Reason &reason);
// The review's reason for a move: explainMove's, but with `answerHidden` none that names the best move; labelReason's
// where explainMove has none, for Brilliant, and for Great without a mate.
Reason moveReason(const Board &board, Move move, Label label, const Evaluation &before, const Evaluation &after, const Evaluation *threat,
                  const Evaluation *opponentThreat, bool answerHidden);
// The position after `move` with the mover to move again, to search what it threatens; empty if the opponent is in
// check there or the game has ended.
std::optional<Board> threatPosition(Board board, Move move);
// The tactic `move` makes from `board`, the first that fits: HangingPiece, taking a knight, bishop, rook or queen that
// has no defender; then, where the moved piece cannot be taken for gain after the move: Fork, the moved piece attacks
// two or more of the opponent's pieces other than pawns that are the king, have no defender or are worth more than
// it; Pin, a bishop, rook or queen attacks a piece other than the king with the king or a piece worth more behind it
// on the line; Skewer, it attacks the king or a piece worth more than the one behind it, which has no defender or is
// worth more than the moved piece.
enum class Motif { None, HangingPiece, Fork, Pin, Skewer };
Motif moveMotif(const Board &board, Move move);

// The ratings at which Maia-3 scores a game's moves, and a side's scores there for the estimated rating: the sum of
// the log probabilities of its moves, with both players at that rating
inline constexpr std::array<int, 13> ratingGrid{400, 600, 800, 1000, 1200, 1400, 1600, 1800, 2000, 2200, 2400, 2600, 2800};
using RatingCurve = std::array<double, ratingGrid.size()>;

// How likely Maia-3 finds the moves in a position, at each rating of ratingGrid with both players at that rating:
// the likely moves (UCI notation) with their chances, 0 to 1
using MoveChances = std::array<std::vector<std::pair<std::string, double>>, ratingGrid.size()>;

// the chance of a move at a rating, straight between the grid ratings around it, at the nearest end outside the
// grid; 0 where the move is not listed
double moveChance(const MoveChances &chances, int rating, const std::string &move);

// The labels that look beyond the chances a move lost. A move "keeps the chances" if it loses at most 0.02 (Best or
// Excellent); it is "hard to find" if players of the mover's rating play it less than hardToFind of the time, by
// Maia-3. The limits were chosen on 58 rated lichess games of September 2025 (116 players, 800 to 2600), reviewed as
// the game reviews: per player and game there were 1.10 misses, 0.18 great moves and 0.03 brilliant ones.
inline constexpr double hardToFind = 0.20;
// Miss, in place of Inaccuracy, Mistake or Blunder: the opponent's last move, not a book move, lost at least
// missGift, and this one gives back at least half of that, but no more than that plus 0.05.
inline constexpr double missGift = 0.10;
// Great: a move that keeps the chances where Stockfish's best move that does not loses at least greatGap, and the
// moves that keep them are, together, hard to find.
inline constexpr double greatGap = 0.10;
// Brilliant: a hard-to-find move that keeps the chances and gives up a piece (at least 1 in material and 2 in
// pieces, so a knight for two pawns or a rook for a knight, not a pawn), where the best other listed move would
// leave the mover's chances under brilliantWithout percent, and that leaves them at least brilliantAfter percent.
inline constexpr double brilliantWithout = 90;
inline constexpr double brilliantAfter = 45;
// Tricky, in place of Good or Inaccuracy: a hard-to-find move, not a retreat or a recapture, that puts the opponent
// in a hard spot and does one of these where Stockfish's best move does not: gives up a piece (as for Brilliant),
// threatens mate, or threatens material (as explainMove tells a threat). Whether a move is all but the last: hard to
// find, not a retreat (a piece other than a pawn moving back toward its side, taking nothing) or a recapture (on the
// square the opponent's last move captured on), and leaving the opponent practical chances (see practicalChances) at
// least trickyGap percent below Stockfish's chances for them, `after`, the score of the position after it:
inline constexpr double trickyGap = 10;
bool mayBeTricky(const Board &board, Move move, const MoveChances &chances, int rating, Score after, double practicalAfter);

// The label of each move whose positions before and after it are evaluated, empty for the others. `evals` holds
// one entry per position, the first, `start`, before the first move. The first `bookMoves` moves are Book. Great,
// Brilliant and Tricky need Maia-3's chances in each position before a move, read at each side's rating. Tricky
// also needs the practical chances of the side to move in the position after the move (`practical`, one entry per
// position), and per move Stockfish's lines in threatPosition after the move (`threats`) and after the best move
// (`bestThreats`): until those are known, the move threatens nothing and the best move threatens all it might.
std::vector<std::optional<Label>> labelMoves(const std::vector<std::optional<Evaluation>> &evals, const Board &start, const std::vector<Move> &moves,
                                             int bookMoves, const std::vector<MoveChances> &chances = {}, std::array<int, 2> ratings = {},
                                             const std::vector<std::optional<double>> &practical = {},
                                             const std::vector<std::optional<Evaluation>> &threats = {},
                                             const std::vector<std::optional<Evaluation>> &bestThreats = {});

// Practical chances: what players of the mover's rating get from a position on average, Stockfish's evaluation
// after each move they might play, weighted by how often they play it, by Maia-3. Stockfish's lines and the move
// played leave out some likely moves; practicalMoves are the ones to score as well: the likeliest others at the
// rating, until the scored moves hold practicalCover of Maia-3's chances there, at most practicalMost.
inline constexpr double practicalCover = 0.95;
inline constexpr int practicalMost = 10;
std::vector<std::string> practicalMoves(const MoveChances &chances, int rating, const Evaluation &lines, Move played);

// The mover's practical chances in percent: the mean of the mover's win percent after each scored move, weighted
// by its chance at the rating, among the scored moves. Those are the first moves of `lines` and `extra`, scored for
// the mover, and the move played, scored by `after`, the score of the position after it for the opponent. Empty if
// none of them is among Maia-3's moves.
std::optional<double> practicalChances(const MoveChances &chances, int rating, const Evaluation &lines, const Evaluation &extra, Move played,
                                       Score after);

// Moves by rating, as maiachess.com's analysis shows them (CSSLab/maia-platform-frontend): which moves players of
// each rating play in a position, by Maia-3, and what Stockfish makes of them. A move is good if it loses at most
// goodLoss (Good or better) and a mistake if it loses more (Mistake or worse) than mistakeLoss.
inline constexpr double goodLoss = 0.05;
inline constexpr double mistakeLoss = 0.10;
// the chart draws the moves some rating plays at least chartShare of the time, at most chartMost, and may add a
// mistake some rating plays at least chartMistakeShare of the time
inline constexpr double chartShare = 0.15;
inline constexpr double chartMistakeShare = 0.05;
inline constexpr int chartMost = 6;
// the likeliest moves at each rating that the note weighs
inline constexpr int noteTop = 4;

// The moves to have Stockfish score for the chart and its note: each rating's noteTop likeliest, and every move
// some rating plays at least chartMistakeShare of the time; the move with the highest chance at any rating first.
std::vector<std::string> ratingMoves(const MoveChances &chances);

// A move scored by Stockfish for the mover, and the chances it loses against the best scored move, 0 to 1
struct ScoredMove {
    std::string move; // UCI notation
    Score score;
    double lost = 0;
};
// The first moves of `lines` and of each of `extra`, scored for the mover, and the move played, scored by `after`,
// the score of the position after it for the opponent; each once, the move played by `after`; the best first.
std::vector<ScoredMove> scoredMoves(const Evaluation &lines, const std::vector<const Evaluation *> &extra, Move played, Score after);

// The chart's moves: the best scored move, then the move with the highest chance at any rating and every other
// move some rating plays at least chartShare of the time, the highest chance first, at most chartMost; the move
// played in place of the last if it is not among them; and where there is room and none of them is a mistake, the
// mistake with the highest chance at any rating if that is at least chartMistakeShare.
std::vector<std::string> chartMoves(const MoveChances &chances, const std::vector<ScoredMove> &scored, const std::string &played);

// What a position asks of players, for the note under the chart, by the rules of maiachess.com's note with win
// chances in place of its own scale:
// - the good moves, the best first, at most 3, and what they get by their mean score in pawns: over 3 decisive, over
//   1.5 winning, over 0.35 an advantage, from -0.35 equal, from -1.5 defending, else resisting;
// - who finds one, by the ratings at which Maia-3's likeliest scored move is good: all, those from a rating up,
//   some, or none; who finds the best move where that is fewer ratings and the second good move does not keep the
//   chances (loses more than 0.02);
// - a likely mistake: weighing each rating's noteTop likeliest scored moves by their chances there, added over the
//   ratings, the likeliest move that is not good if it is a mistake, else the likeliest mistake of the noteTop
//   likeliest, where its mean chance over the ratings is over 0.5/9; and whether two or more mistakes hold over 40%
//   of it all;
// - without a mistake, a likely move that is not good where not all ratings find a good one and some rating plays
//   a move other than the best over 0.1 of the time, or at over 4/9 of the ratings the second or third
//   likeliest move is not good and played at most 0.08 less than the likeliest: the move that is so most often,
//   else the likeliest that is not good;
// - whether the likeliest move of it all is a mistake, which the note then says first.
// Empty without scored moves.
struct PositionNote {
    enum class Outcome { Decisive, Winning, Advantage, Equal, Defending, Resisting };
    // the ratings that find a move: none, some, those from a rating up, or all
    enum class Finding { None, Some, From, All };
    struct Finders {
        Finding who = Finding::None;
        int from = 0; // the lowest rating with From
        bool operator==(const Finders &) const = default;
    };
    std::vector<std::string> good;
    Outcome outcome = Outcome::Equal;
    Finders found;
    std::optional<Finders> best;
    std::string mistake;
    bool manyMistakes = false;
    std::string alternative;
    bool mistakeFirst = false;
};
std::optional<PositionNote> positionNote(const MoveChances &chances, const std::vector<ScoredMove> &scored);

// the score in centipawns, within ±1000, that has these chances in percent: the inverse of winPercent
Score scoreOfWinPercent(double win);

// A side's rating estimated from its scores: where they peak (between grid ratings, at the top of the parabola
// through the best one and its neighbours), less 110, by which these estimates ran high for 230 lichess players
// from September 2025. Rounded to 10.
int estimatedRating(const RatingCurve &scores);

// fewest moves a side needs for an estimate, and how far off an estimate from one game typically is (the mean
// error on those players) for a side with that many moves or more
inline constexpr int ratingMinMoves = 15;
int ratingError(int moves);

} // namespace chess
