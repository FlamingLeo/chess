# Settings

The settings are kept in `~/.config/chess/chess.conf` on Linux, and in the registry under `HKEY_CURRENT_USER\Software\chess\chess` on Windows.

- **Board and pieces…**: the piece set (Cburnett, or an imported set) and the board: ten colour presets, chosen colours or an imported image.
  - **Import pieces…**: a folder with an image of each piece, named wp, wn, wb, wr, wq, wk, bp, bn, bb, br, bq and bk, as SVG, PNG or WebP files.
  - **Import board…**: a PNG, JPEG or WebP image of the whole board, with a light square at the top left.
- **Sound**: the sounds on or off.
- **Sound set**: the built-in sounds or an imported set.
  - **Import sounds…**: a folder of files named after the sounds (move-self, move-opponent, capture, castle, promote, move-check, game-start, game-end, illegal, premove, tenseconds and notify), in any format ffmpeg reads. Missing sounds are played as built in.
- **Piece icons in moves**: piece images instead of letters in moves, e.g. a knight for N.
- **Activity in the window title**: the status and the tab in the window title.
- **Animation**: how fast pieces slide: Off, Fast, Normal or Slow.
- **Reply delay**: the shortest time before Maia-3's reply, 0.5 s at first.
- **Human-like thinking time**: in games with a clock, Maia-3 takes about as long as lichess players of the same rating.
- **Draw offers and resigning** (needs Stockfish): Maia-3 offers and accepts draws and resigns as lichess bots do.
- **While playing** (needs Stockfish): help in games against Maia-3. Your level is not changed by games with any of these on.
  - **Evaluation bar** beside the board.
  - **Move feedback**: each move's label and the review's note.
  - **Best move**: Stockfish's best move as a blue arrow.
  - **Threat**: what Maia-3 would play if it could move again, as a red arrow.
- **Analysis and review** (needs Stockfish): what is shown on the analysis board, in opened games and in reviews: **Evaluation bar**, **Best move**, **Threat**, **Note arrows** and **Stockfish's lines**.
  - **Opening check**: the openings of games are compared with the learned lines, see [Study](study.md).
- **Keep finished games**: games are kept for [Insights](insights.md).
- **Ask before leaving a game**: a question to save a game that is not saved before the game is replaced.
- **Ask before closing the analysis**: a question before the analysis board's moves, a review or an opened game are closed.
- **Reset progress…**: the progress ticked is deleted: the puzzle rating, mistakes, opening lines, tactics, checkmates, coordinates scores or Your level.

Imported piece sets, boards and sounds are stored in `~/.local/share/chess` (on Windows `%LOCALAPPDATA%\chess`). An import with the same name replaces the old one.
