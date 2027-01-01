# Getting started

The buttons at the top of the right-hand column choose what the board is for:

- **Play**: games against Maia-3, which plays like a person of a chosen rating.
- **Puzzles**: positions from real games to solve.
- **Study**: openings, tactics, checkmates, endgames and coordinates.
- **Analysis**: the analysis board, opened or pasted games, and reviews.

A game, puzzle or lesson left for another tab is there again on return. The clocks of a game are stopped meanwhile.

## Moving pieces

- Click a piece and then a square, or drag the piece. The squares the piece can go to are marked with dots, captures with rings.
- For a pawn on the last rank, pick the new piece from the column that opens.
- Right-click a square to tint the square red, or drag with the right button to draw an arrow. Left-click the board to clear the tints and arrows.
- Step through the moves with **Left** and **Right**, the ◀ and ▶ buttons, or a click in the move list.
- **Flip board** (Ctrl+F): the board is turned around.

## Game menu

- **New game** (Ctrl+N): a new game against Maia-3, see [Playing](playing.md).
- **Open game…** (Ctrl+O): a PGN file, saved here or by another program or site, opened in the Analysis tab. For a file with several games, a list of the games is shown.
- **Paste game…**: a game in PGN or a position in FEN, typed or pasted.
- **Save game…** (Ctrl+S): the game as a PGN file, with the review and the clock times where there are any.
- **Insights…**: results and mistakes over the kept games, see [Insights](insights.md).
- **Quit** (Ctrl+Q).

## Engines

- **Maia-3** is needed to play games, and in a review for the estimated ratings and for how often players of a rating play each move. Without Maia-3, New game and Play on are greyed out.
- **Stockfish** is needed for reviews, the analysis board's lines, draw offers and resigning, the help while playing and the endgame practice.
- With the **Syzygy tablebases** in `~/.local/share/syzygy` (on Windows `%LOCALAPPDATA%\syzygy`), endgames of up to 5 pieces are judged exactly.

The Windows and Linux downloads include Maia-3 and Stockfish. The engines found are listed in **About Chess** in the Help menu. For a game built from the source, `install.sh` installs the engines and tablebases; see the README on [GitHub](https://github.com/FlamingLeo/chess).
