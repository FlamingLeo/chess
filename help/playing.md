# Playing

Choose the rating, the side and the time in the box at the bottom of the column, then press **New game**. At launch the game waits until **Start** is pressed, a first move is made as White or a premove as Black.

- **Maia rating**: from 600 to 2600. With **Your level**, Maia-3 plays at the player's own rating, which starts at 1500 and changes after each game that counts, e.g. "Your level (1580)". A question mark is shown for about the first 10 games. A game counts when the game began with New game or the first move, had no move taken back and had none of the While playing switches on.
- **Time**: None, 3 min + 2 s, 5 min + 3 s, 10 min + 5 s or 15 min + 10 s. Each side's first move takes no time. Under 10 s a clock is red, and for the player's clock a warning sound is played. A side out of time loses, or the game is drawn if the other side cannot mate.
- **Take back** (Ctrl+Z): the last move and Maia-3's reply are taken back.
- **Resign**: give up the game, after a question.
- **Offer draw** (with Draw offers and resigning on): Maia-3 accepts where Stockfish finds the position level or worse for Maia-3, with at most 10 pieces on the board. After a draw offer from Maia-3 the button is named **Accept draw**; making a move declines the offer.
- **Play on**: a game against Maia-3 from the shown position, also from a review, a lesson or the analysis board. The side at the bottom of the board is the player's.
- **Review game**: Stockfish judges every move, see [Reviewing](reviewing.md).

## Premoves

While Maia-3 is thinking, move a piece as usual to premove. Both squares are tinted grey-blue, and further premoves are queued. Each premove is played once legal, or else dropped with those after it. Click a square without one of the player's pieces to cancel all premoves. A premoved pawn promotes to a queen.

## Looking back

Press Left or ◀, or click a move in the list, to see an earlier position. No move can be made there, and the clocks keep running. The game goes on at the last move.

## Status and players

The status card under the mode buttons is coloured by what is happening: green for the player's move, a win or a solved puzzle, blue while Maia-3 thinks, red for a loss or a wrong move, and grey for a draw. Under the card is the opening's name, found by position, with the ECO code in the tooltip.

Above and below the board are the players, the pieces each side has taken, the material lead (e.g. "+3") and the clocks.

## Rules

All rules are supported, including castling, en passant and promotion. A game ends at checkmate, stalemate, threefold repetition, the 50-move rule, or where neither side can mate.
