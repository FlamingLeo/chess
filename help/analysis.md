# Analysis board

**Analysis**: the analysis board, at the shown move of a finished game, a puzzle or a lesson. During an unfinished game the board starts from the usual position, and the game waits in Play.

- Move either side; there is no opponent and no clock. A move at an earlier position replaces the moves after it.
- Stockfish searches the shown position up to depth 24; the best three lines are listed. The evaluation is shown in the bar beside the board, the best move as an arrow.
- **Show threat**: what the side that just moved would play if it could move again, as a red line and arrow.
- In the field at the bottom, enter a game in PGN or a position in FEN and press Enter or **Load**. **Open…**: a PGN file.
- **Save game…**: the board's moves are saved as PGN.
- **Play on**: a game against Maia-3 from the shown position.

## Edit position

Pick a piece in the box, then left-click squares to place the piece; right-click empties a square. **Start position** and **Empty board** reset the board. Set the side to move and castling, then press **Done**. The position needs one king for each side, no pawn on the first or last rank, and the side not to move not in check. **Cancel**: back to the analysis.

## Opened games

For an opened or pasted game, the players and the status card are kept, with **Review game** over Edit position. After a move on the board, the board is an analysis board from the shown position. Click the **×** at the top right of the status card to close the game.

What is shown is set in Settings > Analysis and review, see [Settings](settings.md).
