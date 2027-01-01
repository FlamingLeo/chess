# Reviewing

**Review game**, under a finished or opened game: Stockfish evaluates every position. The results are filled in as they come, in about 20 s for a game of 40 moves.

## Labels

Each move is labelled by the drop in the mover's chances of winning:

| Label | Chances lost |
|---|---|
| Book | a move of a named opening |
| Best | none, or Stockfish's choice |
| Excellent | up to 2% |
| Good | up to 5% |
| Inaccuracy | up to 10% |
| Mistake | up to 20% |
| Blunder | more |

- **Miss**: an opponent's mistake of 10% or more, left unpunished.
- **Great** (needs Maia-3): the only good move, and hard to find.
- **Brilliant** (needs Maia-3): a good move that is hard to find and gives up a piece.
- **Tricky** (needs Maia-3): a hard-to-find move that sets a trap for players of the opponent's rating.

A move is hard to find when, by Maia-3, players of the mover's rating play the move less than 20% of the time.

## The review

- Above the moves: a graph of White's chances, each side's accuracy and the count of each label. Click the graph to go to that position. With Maia-3, the purple line is the practical chances: what players of the side to move's rating get from the position on average.
- With Maia-3, each side's estimated rating, for a side with at least 15 moves.
- In the box under the moves, the shown move is explained: the evaluation before and after, how often players play the move, the reason for the label, Stockfish's best line and the best reply. With the mouse over a move of a line, the position after that move is shown on the board.
- At the start position: each side's accuracy in the opening, middlegame and endgame, and a summary of the game for the side at the bottom of the board. **Went well** lists strengths, such as converting a winning position, finding mate or keeping every piece safe. **To work on** lists the costliest problems first, such as hanging pieces, missed forks or leaving a course's line. The tooltip names the moves; click a problem for puzzles of that theme or phase, the Endgames topic, or the course's line.
- **By rating** (needs Maia-3): how often players of each rating from 400 to 2800 play the likely moves.
- **Move times**, for games with clock times: how long each move took.
- On the board: an arrow for Stockfish's best move, and fainter arrows for the moves and pieces in the note.

## Buttons

- **Next key move**: the next inaccuracy, mistake, miss or blunder.
- **Retry**: the position before the shown move, to find a better one, judged by Stockfish. **Try again**: the move tried is taken back.
- Moves made on the board form a branch, judged like the game's moves. A branch is not saved and does not count for the accuracy.
- **Close review**: back to the game.

The review is kept in **Analysis** until a new game is started or another game is opened.
