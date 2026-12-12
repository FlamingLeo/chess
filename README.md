# Chess

Chess against Maia-3, which plays like a person of a chosen rating. Games, also ones from other programs and sites, can be reviewed with Stockfish. Maia-3 and Stockfish are installed separately, see below. Written in C++20 with Qt 6 Widgets.

## Build

Needs CMake 3.16 or newer, a C++20 compiler, the Qt 6 Widgets and Multimedia development files (`qt6-base-dev` and `qt6-multimedia-dev` on Debian, Ubuntu and Mint) and `ffmpeg`, which decodes the MP3 files in `sounds/` during the build.

```sh
cmake -S . -B build
cmake --build build
./build/chess
```

The build defaults to Release.

## Install

`./install.sh` builds the game and installs it for your user: the program as `~/.local/bin/chess`, and Chess in the applications menu under Games, with the white knight as its icon. Run it again after changes to reinstall, also while the game is open. `./install.sh --uninstall` removes the program, the menu entry and the icon, and keeps the settings in `~/.config/chess`.

## Maia-3

[Maia-3](https://github.com/CSSLab/maia3), from the University of Toronto, is a neural network that plays the moves people of a given rating would play, from 600 to 2600, mistakes included. It is not part of the game, but needed to play games. To play against it, and for the estimated ratings and how often players play each move in a review, install it with [uv](https://docs.astral.sh/uv/) (here with the CPU-only build of PyTorch, about 900 MB) and download its model (300 MB) once:

```sh
uv tool install --extra-index-url https://download.pytorch.org/whl/cpu "maia3 @ git+https://github.com/CSSLab/maia3"
maia3-cache --model maia3-79m
```

The game looks for `maia3-uci` on the PATH (uv puts it in `~/.local/bin`); without it, the **Start** or **New game** button, **Drill opening** and New game in the Game menu are greyed out and the board takes no moves in play; the puzzles, reviews and the analysis board still work. The game runs it as a separate program, started with the game, which takes about a second; after that its moves take about 0.1 s. The game runs it offline, so it never contacts Hugging Face, where the model comes from; that is why the model has to be downloaded first. For the review the game runs its own small script, `maia/review.py` (built into the game), on Maia-3's Python, which uv installs beside `maia3-uci`. Maia-3 is licensed under the AGPL-3.0.

## Stockfish

[Stockfish](https://stockfishchess.org) is the chess engine that reviews games, shows the best lines on the analysis board, judges draw offers and resigning and gives the help while playing (see Playing, Reviewing and Analysis board below). It is not part of the game. Install it with your package manager (`sudo apt install stockfish`), or put the program from its [download page](https://stockfishchess.org/download/) on the PATH, e.g. in `~/.local/bin`. The game looks for `stockfish` on the PATH; without it, **Review game**, **Draw offers and resigning** and the **While playing** switches are greyed out and the analysis board shows no lines. Stockfish is licensed under the GPL-3.0.

## Tablebases

The Syzygy endgame tablebases hold the result with best play (win, draw or loss) of every position with up to 5 pieces, kings included. They are not part of the game. With them, Stockfish gets these endgames right for certain in the review, on the analysis board and in the threat search. Without them it misjudges some: king, bishop and knight against king, a win, comes out at about +2, and king and rook against king and bishop, mostly a draw, at +0.4. A move that throws away such a win is then labelled a mistake instead of a blunder. Download the 290 files (939 MiB) from lichess's mirror into `~/.local/share/syzygy`, with the list of [syzygy-tables.info](https://syzygy-tables.info) (`-c` resumes a download that was cut off):

```
curl -s 'https://syzygy-tables.info/download.txt?source=lichess&max-pieces=5' | wget -c -P ~/.local/share/syzygy -i -
```

If that folder exists (`$XDG_DATA_HOME/syzygy` if that is set), the game gives it to each Stockfish program it starts. A position the tablebases decide shows as "White wins" or "Black wins" instead of Stockfish's +200.0, and the bar beside the board shows "Win"; their draws show as 0.0.

## Playing

The buttons at the top of the column choose what the board is for: **Play** (games against Maia-3), **Puzzles** or **Analysis**. Under the moves are ◀, ▶ and **Flip board**, then the boxes of the mode: in Play, one with the game's buttons and one with the choices for a new game. The **Game** menu has New game, Open game…, Paste game…, Save game…, Insights… and Quit (Ctrl+Q); the **Settings** menu has the settings below.

- Move a piece by clicking it and then its target square, or by dragging it. Dots show where it can go, rings show captures. Any of your pieces can be picked up, also one that cannot move.
- When a pawn reaches the last rank, pick the new piece from the column that opens.
- Right-click a square to tint it red, or drag with the right button to draw an arrow. Doing the same again removes it; a left click on the board clears them all.
- Above and below the board are the pieces each side has taken, and how far it is ahead in material (pawn 1, knight and bishop 3, rook 5, queen 9), e.g. "+3".
- Under the status is the name of the opening, found by position, so other move orders that reach a named position are recognized too. Its ECO code shows when you hover over it. Once the game leaves the known positions, the last name stays.
- While Maia-3 is thinking, or before its first move in a game that waits for New game, you can premove: pick up one of your pieces and put it where it should go, as for a move. Its two squares turn grey-blue, and once the opponent's piece has landed it is played if it is legal then, and dropped if not. Only one premove is kept, the last one made; clicking a square without one of your pieces cancels it, as do Take back, looking back and a new game. A premoved pawn promotes to a queen.
- To look back, press Left or the ◀ button, or click a move in the list; Right or ▶ goes forward again. The board shows that position and the list marks its move, with the move's sound; going back one move sounds like a plain move. You cannot move while looking back; the game continues when you return to the last move.
- **Take back** (Ctrl+Z) takes back your last move and Maia-3's reply.
- **Resign** ends the game after asking.
- **Offer draw**, beside Take back and Resign while Draw offers and resigning is on, offers Maia-3 a draw on your turn. It answers at once: it accepts where Stockfish finds the position level or worse for it (0.00 or less), with at most 10 pieces on the board, kings and pawns counted, and declines otherwise. You can offer again after your next move. When the opponent offers a draw, the button says **Accept draw**, and your next move declines the offer.
- **Play on**, in Resign's place once a game is over, in a replay and in a review, starts a game from the position on the board against Maia-3, also from a move tried again in a review. You play the side at the bottom of the board. The moves before it stay in the list, and Take back stops at them.
- **Flip board** (Ctrl+F) turns the board around.
- **Save game…** (Game menu, Ctrl+S) saves the game as a PGN file, the usual format for chess games, which other chess programs and sites can also open. Saved while its review is open, the file also has the review as lichess writes it: after each move a comment with White's evaluation, as in `{ [%eval 0.17] }` or `{ [%eval #-2] }` when Black mates in 2, and the move's mark: `!!` for Brilliant, `!` Great, `?!` Inaccuracy, `?` Mistake or Miss, `??` Blunder. Lichess's analysis board and other programs show them. A game with a clock is saved with its time control and each move's clock time, as in `{ [%clk 0:02:51.3] }`, as lichess and chess.com write them.
- **Open game…** (Game menu, Ctrl+O) opens a saved game, or a PGN file from another program or site, to replay it from the start with Left, Right or clicks in the move list. For a file with several games it asks which one. Players' ratings and clock times are read where the file has them, as lichess and chess.com write them; with clock times, the clocks beside the board show each side's time at the shown move, also in a review. **Start** begins a new game.
- **Paste game…** (Game menu) opens a game in PGN or a position in FEN that you copied, e.g. from lichess or chess.com.
- **Review game** lets Stockfish judge every move of a game that has ended or was opened or pasted, see Reviewing.
- **Puzzles** shows chess puzzles to solve, see Puzzles.
- **Analysis** lets you move both sides from the shown position, or set up a position, with Stockfish's best lines, see Analysis board.
- **Insights…** (Game menu) shows your results, accuracy and mistakes over the games you keep, see Insights. No games are kept unless Keep finished games in the Settings menu is on.
- **New game**: choose your color (White, Black or Random) and press **New game**, or choose New game in the Game menu (Ctrl+N), also from the puzzles or the analysis board. The game at launch, and the new game after going back to Play from the puzzles or the analysis board, waits instead, and its button says **Start**: it begins when you press Start, make your first move as White, or premove as Black, which has Maia-3 move first and then plays your premove. Until then Maia-3 does not move, the clocks do not run, and Resign and Offer draw are off. A color, time or opening chosen while the game waits shows on the board at once; with Random the side is drawn when the game is set up, and Start keeps it.
- **Time** gives both sides a clock: None (the default), 3 min + 2 s, 5 min + 3 s, 10 min + 5 s or 15 min + 10 s, where the seconds are added after each move. The clocks are at the right end of the rows above and below the board, the running one highlighted; under 10 s they turn red and show tenths, and a sound warns when your time drops under 10 s (again only after it was above 15 s). As on lichess, each side's first move takes no time; after a chosen opening or a drill, that is its first move after the opening's moves. A side whose time runs out loses, or the game is drawn if the other side cannot checkmate with the pieces it has left. The clocks keep running while you look back, and Take back puts them back to their times after the moves before. The reply delay is cut to fit Maia-3's time: to a 30th of its time left plus three quarters of the increment, and at most half its time left.
- **Opening**, to practise one: click it and type words of the opening's name in any order, or its ECO code, e.g. "sicilian najdorf", "grunfeld" or "B90"; accents and case do not matter. Up and Down move through the names found, Enter takes one, and the moves of the selected opening show under the list. New games then start after its moves, and Take back stops there. **None** starts from the usual position. The names are lichess's, see below; where several lines have the same name, the shortest one is used, so 3,177 names are listed.
- **Drill opening**, beside New game once an opening is chosen, starts from the usual position: you find your side's moves of the opening, and Maia-3 plays its side's after the reply delay. The drill covers all lines of the name and of the names under it: "Sicilian Defense: Najdorf Variation" has 33, with "Sicilian Defense: Najdorf Variation, English Attack" and the others; "Sicilian Defense" has 400. A move order that reaches the position of another of these lines goes on with that line's moves. Any of your moves on the lines counts, and where they part, the opponent picks one of its moves at random. Another move gets a red cross and is taken back; after one wrong try a blue ring marks the piece to move, after two a blue arrow shows the move, the one most of the lines go on with. Each move found gets the Book badge, and a premove counts like a move. A position where you made a wrong move is kept, also for the next start of the game, and comes back the next day: from then, in drills of the same opening, the opponent picks moves that can lead back to it until you find a book move there at the first try. It then comes back after 3 days, then 7, 14 and 30, each time you find the move at the first try once it is due, and after that no more; another wrong move there brings it back the next day. Where the lines end, the status says how many wrong moves you made, and the game goes on against Maia-3; Take back stops there.
- **Maia rating** (1500 by default) is the rating of the players whose moves Maia-3 plays, from 600 to 2600. It applies from Maia-3's next move.
- **Human-like thinking time** (Settings menu, in games with a clock) has Maia-3 take about as long for a move as lichess players of its rating: less in the first moves, more with many moves to choose from or in check, less with little time left or at a higher rating. Each time is drawn at random around the typical one, from a fit on 4,000 lichess games of September 2025 that explains only a third of how real times vary, so it gives the rhythm roughly. It takes at most a quarter of Maia-3's time left, and replaces the reply delay.
- **Your level**, the first choice there, is your own rating against Maia-3, and Maia-3 plays at it (from 600 to 2600). It starts at 1500 and changes after each game against Maia-3 that counts, in the rating system the puzzles use, with Maia-3's rating as the opponent's. A game counts if it began with New game, your first move or premove, or Drill opening, took no move back, had none of the While playing switches on, and each side made a move after the opening, all of Maia-3's at one rating. The rating itself is not shown.
- **Reply delay** (Settings menu) is the shortest time from your move to Maia-3's reply (0.5 s by default). Time spent thinking counts toward it.
- **Draw offers and resigning** (Settings menu, off by default, needs Stockfish) has Maia-3 offer draws, answer yours and resign as [lichess-bot](https://github.com/lichess-bot-devs/lichess-bot), the program that runs engines as lichess accounts, does by default. At each of its turns Stockfish scores the position, searching 300,000 positions while Maia-3 finds its move. It resigns instead of moving once the score has been −10 or worse, or a mate against it, at three turns in a row. It offers a draw with its move once it has been 0.00 at ten turns in a row and there are at most 10 pieces on the board; after an offer it counts ten turns again. Stockfish gives 0.00 in dead draws such as rook against rook and in every draw the tablebases find; a queen down early in a game is about −9, so it plays on there. Not during the book moves of a drill. A resigned game is a win and a draw by agreement a draw, also for your level against Maia-3.
- **While playing** (Settings menu, needs Stockfish) shows in games against Maia-3 what the review shows, with four switches, all off at first: **Evaluation bar** beside the board; **Move feedback**, each move's label on the board and in the move list and the review's comment on the shown move; **Best move**, Stockfish's best move as a blue arrow on your turn; and **Threat**, what Maia-3 would play if it could move again, as a red arrow on your turn. Stockfish searches each position as in the review, so a move's label comes about 2 to 3 s after it and matches the review's, but for Great and Brilliant, which need Maia-3's scores of the whole game and show only in the review. Not in the puzzles, during the book moves of a drill or in a game you opened. Games with any of the switches on, for any part of the game, do not change your level.
- **Animation** (Settings menu) sets how fast moved pieces slide to their squares: Off, Fast (0.1 s), Normal (0.2 s, the default) or Slow (0.4 s). A piece you drag stays where you drop it.
- **Sound** (Settings menu) turns the sounds on or off: your moves, Maia-3's moves, captures, castling, promotion, check, the start and end of a game, dropping a piece where it cannot go, making a premove, stepping through moves, and your time dropping under 10 s. If the sound output takes nothing for a second, the game opens it again.
- **Piece icons in moves** (Settings menu) shows the move list and the review's lines with piece images instead of letters, e.g. a knight instead of N.

The settings (Maia rating, human-like thinking time, reply delay, draw offers and resigning, animation, sound, piece icons, the color to play, the time, the opening and whether finished games are kept) are kept in `~/.config/chess/chess.conf` and restored at the next start; the first game uses the saved color. The puzzle rating, the puzzles played, the puzzle filters, your rating against Maia-3, and the puzzles and drill positions you got wrong with the days they come back are kept there too.

All rules are supported, including castling, en passant and promotion. Checkmate, stalemate, threefold repetition, the 50-move rule and positions where neither side can mate end the game automatically.

The piece images in `pieces/`, the sounds in `sounds/`, the opening names in `openings/` and the puzzles in `puzzles/` are built into the program. The opening names come from [lichess's chess-openings](https://github.com/lichess-org/chess-openings), which is in the public domain (CC0).

## Puzzles

**Puzzles** shows the **Puzzle** box, with Hint, Solution and Next puzzle, over **Choose puzzles**, the lists that pick them; **Play** goes back to a new game, as do opening or pasting a game.

- Each puzzle starts from a position in a real game. After a moment the opponent makes a move; then find the best reply for the side the status names, which is at the bottom of the board.
- Only the solution's moves count, except that any move that gives mate also solves the puzzle. A right move gets a green star and the opponent answers; keep going until the puzzle is solved. A wrong move gets a red cross and is taken back, and you can try again.
- **Hint** circles the piece that makes the next move of the solution in blue; pressed again, it shows the move as a blue arrow. Each of your moves has its own hint. Like a wrong move, a hint means the puzzle counts as not solved.
- **Solution** plays out the rest of the solution.
- **New** and **Missed**, at the top of Choose puzzles, choose what **Next puzzle** gives. In New, a puzzle you have not played, near your rating or above or below it as Difficulty says, that fits the lists below. Once you have played every puzzle that fits, played ones come again.
- A puzzle you did not solve (after a wrong move, a hint or Solution) comes back the next day, in Missed: it shows how many are due, and gives them the one due longest first, whatever the lists say. The status says when a missed puzzle is back. Solved then, it comes back after 3 days, then 7, 14 and 30, and after that no more; missed again, it comes back the next day. The status says when it comes back. When no other missed puzzle is due, Next puzzle goes back to New and says so.
- **Your puzzle rating**, which is not shown, starts at 1500. It goes up when you solve a puzzle without a wrong move or a hint, and down otherwise, including after Solution. Only the first time you play a puzzle counts, with the puzzle's rating as the opponent's in the Glicko rating system. The first puzzles move it by a few hundred points; after a few dozen it changes by about 10 a puzzle. The puzzles' ratings are lichess's puzzle ratings, which are not game ratings.
- The lists **Difficulty**, **Theme**, **Length**, **Phase** and **Opening** pick new puzzles. In each you can tick several entries, and a puzzle fits with any of them; the lists all apply at once. A list stays open while you tick, and the next puzzle comes when it closes. The box shows what is ticked, or how many where the names do not fit, with all of them in its tooltip. Hover over an entry for how many puzzles have it.
- **Difficulty** aims the puzzles at your rating (Normal), 300 or 600 below it (Easier, Easiest) or above it (Harder, Hardest), as on lichess. With several ticked, each puzzle aims at one of them at random; one stays ticked. Your rating counts each puzzle by its own rating, so solving an easier one gains less and missing it costs more.
- **Theme** picks puzzles by kind, e.g. Fork, Mate in 2 or Rook endgame; All themes clears the ticks.
- **Length** picks puzzles by how many moves the solution asks of you: 1 to 4, or 5 or more. **Phase** picks puzzles from the opening, the middlegame or the endgame, as lichess tags them.
- **Opening** picks puzzles from games that began with the openings ticked: type words of a name, as for a new game's Opening, and click it to tick it. Enter after typing, or a double click, ticks the selected one and closes the dialog; Any clears the ticks. Under the status is the opening of the game the shown puzzle comes from. Lichess gives the opening only for puzzles that start before move 20, 28% of these; it tags some with older names, e.g. "Russian Game" for what its opening names now call Petrov's Defense, and those are listed as lichess spells them.
- Once the puzzle is over, the Puzzle box shows its lichess id, its rating and its themes. Left and Right step through its moves.

The puzzles are 105,242 of the 6,193,530 in [lichess's puzzle database](https://database.lichess.org/#puzzles), which is in the public domain (CC0). `puzzles/select.py` picked them from the November 2026 file. From each 100-point rating band it takes the 3,500 most played puzzles with a popularity of at least 85 (lichess's score from −100 to 100, likes minus dislikes as a share of the votes) and a rating deviation of at most 90; where a band has fewer, it fills up with ones of at least 80 and 100, played at least 100 times. Then it adds the 300 most played of each theme, the 50 of each opening and the 5 of each variation, where there are that many. They are stored as tab-separated lines compressed for Qt's `qUncompress`, 5.2 MB. To pick them again from a newer file (needs `zstd`):

```sh
python3 puzzles/select.py lichess_db_puzzle.csv.zst puzzles/puzzles.qz
```

## Reviewing

**Review game** has Stockfish evaluate each position of the game. It runs one Stockfish program per two processor threads (4 on an 8-thread processor), each with one thread and 64 MB of memory for its search, and each evaluating its own positions; a game of 40 moves takes about 20 s with 4. Each position is evaluated on its own, so reviewing a game again gives the same results. The results fill in as they come:

- In the move list, each move gets a label for how much it lowered the mover's chances of winning. The chances come from Stockfish's score on lichess's curve, and the limits are chess.com's:

| Label | Chances lost |
|---|---|
| Book (≡) | a move of a named opening: the moves up to the last position with an opening name |
| Best (★) | none, or Stockfish's own choice |
| Excellent (thumbs up) | up to 2% |
| Good (✓) | up to 5% |
| Inaccuracy (?!) | up to 10% |
| Mistake (?) | up to 20% |
| Blunder (??) | more |

- Three labels look beyond the chances a move lost. A move "keeps the chances" if it loses at most 2% (Best or Excellent), and is "hard to find" if, by Maia-3, players of the mover's rating play it less than 20% of the time.
  - **Miss** (✕) takes the place of Inaccuracy, Mistake or Blunder when the opponent's last move, not a book move, lost at least 10%, and this move gives back at least half of that, but not more than that plus 5%: it failed to punish the opponent's mistake.
  - **Great** (!), if Maia-3 is installed: a move that keeps the chances where Stockfish's best move that does not loses at least 10%, and the moves that keep the chances are, together, hard to find.
  - **Brilliant** (!!), if Maia-3 is installed: a hard-to-find move that keeps the chances and gives up a piece. Giving up a piece means that by capturing straight after it, the opponent wins at least 1 in material and at least 2 in pieces (a knight or bishop counts 3, a rook 5, a queen 9, pawns are left out), so a knight for two pawns or a rook for a knight counts, a pawn does not. Stockfish's best other move must leave the mover under 90% (so not clearly winning anyway), and the move must leave the mover at least 45%.
  - Great and Brilliant use the same rating as the Maia-3 row in the comment box, and appear once Maia-3 has scored the game.
  - These limits were chosen on 58 rated lichess games from September 2025 (116 players rated 800 to 2600, mostly 5 and 10 minute games), reviewed as the game reviews them. Per player and game there were 1.10 misses, 0.18 great moves and 0.03 brilliant ones (3 in all), against 1.57 mistakes and 1.64 blunders. Most sacrifices that keep the chances came in decided positions, where nearly any move does; the conditions on the chances leave those out.

- Above the moves are a graph of White's chances over the game, each side's accuracy computed as lichess does, and how many moves of each label it played. Dots on the graph mark inaccuracies, mistakes, misses and blunders; clicking the graph goes to that position. The Brilliant and Great columns are only there if Maia-3 is installed.
- Each side's accuracy is also given by phase: in a table in the start position's comment, with the move each phase starts with where the box has room for it, and in the accuracy's tooltip. The phases are lichess's: the middlegame starts with at most 10 queens, rooks, bishops and knights on the board, with fewer than 4 pieces of a side on its first rank, or with both sides' pieces mixed together across the board; the endgame with at most 6 of those pieces. A move belongs to the phase of the position it is played in. On the 58 lichess games above, these phases matched lichess's own for every game.
- If the game has clock times, the **Move times** tab, beside the opening's name, shows how long each move took instead: a bar per move, White's up and Black's down, in the colour of its label and scaled to the longest move, which the tooltip names. Each side's first move has no bar, as the clocks start after it. Clicking a bar goes to the position after its move.
- If Maia-3 is installed, a second, purple line on the graph shows the practical chances: what players of the side to move's rating get from a position on average. For each move they might play, Maia-3 gives how often they play it and Stockfish its evaluation after it; the practical chances are the evaluations weighted by those chances. A position that is +3 only if one hard move is found has practical chances well below +3. Alone they swing back and forth, as each position shows one side's mistakes, so the line shows each position's practical chances averaged with the next one's. On the 58 lichess games above, the side to move's practical chances were 4% below Stockfish's on average, and 11% or more below in one position in ten.
- For these, once Maia-3 has scored the game, Stockfish also scores the likely moves its best three and the move played leave out: the likeliest others, up to 10, until the scored moves hold 95% of Maia-3's chances. That takes about 0.13 s per move on one thread; the review of Morphy's Opera game (33 moves) took 19 s in all, where Stockfish's evaluations alone take 9 s and Maia-3's scores 11 s.
- Under these, if Maia-3 is installed, each side's estimated rating: the rating at which Maia-3 finds that side's moves most likely, on lichess's rating scale. It needs at least 15 moves by a side. On 230 players of lichess games from September 2025, after taking off the 110 by which it ran high, it was off by about 260 on average with 15 moves, 220 with 20 and 190 with 30 or more; its tooltip gives the figure for the game. Maia-3 scores the game on the processor threads Stockfish leaves; for a game of 40 moves the rating comes after about 30 s.
- Under the estimated ratings, a box in the color of the shown move's label says what the move is. Under that come sections that stay in place from move to move: the evaluation before and after the move, light where White is ahead and dark where Black is; how often players of the mover's rating play the move and Stockfish's best move, and the practical chances before it, "In practice: +0.4" (both if Maia-3 is installed); the time the move took if the game has clock times; then, after an (i) mark, why the move was good or bad where the review can tell (see below); then Stockfish's best line and, after an inaccuracy or worse or a move the opponent can mate after, the opponent's best reply, each on one row with as many moves as fit and "…" after them. A row with nothing for the move shows a dash. With the mouse over a move of either line, the board shows the position after it on the lighter squares of a branch, until the mouse leaves the line. Practical chances are given as the evaluation with those chances on lichess's curve, so they go up to +10.0, which a mate also counts as.
- The reason is one sentence, made by rules from the board and Stockfish's lines:
  - Mates first: "This allows mate in 3, starting with Rxh7+.", "Qg3+ would have forced mate in 4.", "After this, White mates in 2." A mate allowed or missed is only told for an inaccuracy or worse, as a good move can allow mate where the game was lost anyway.
  - For an inaccuracy or worse, the material it loses or misses, by playing out the move's line and the best line (4 half-moves, on while they capture, then the captures after them): "This hangs the knight on c3.", "This allows Nc2+, which wins the exchange.", "Bxa8 would have won the rook on a8.", "gxf3 would have taken back the bishop." Pieces traded evenly are left out, and nothing is said where it is not clear-cut: when the best line loses the same, when a line's captures run into a mate, when a missed win starts with a quiet move, or when a single pawn is lost to one.
  - For a good move that takes nothing, what it threatens: Stockfish searches the position after it with the mover to move again (at 300,000 positions), and "This threatens Qxf7#." or "This threatens Rxd5, winning the knight on d5." follows if that wins a mate or at least 2 in material, by a line that takes something and does not start with a capture that was possible before the move. These searches run after the review's evaluations, so the threats appear a moment later; without Maia-3 they add about 0.3 s to the Opera game's review.
- The rating for how often a move is played is the player's rating in the game file if it has one, else the estimated rating, else 1500. Maia-3 gives it with both players at that rating, so "Maia-3 at 1500: played 15%, best 2%" means 15% of players rated 1500 would play the move played, and 2% the best move: the best move is hard to find at that level. The row's values appear once Maia-3 has scored the game, with the estimated ratings.
- Beside the board, a bar shows the evaluation of the shown position, e.g. +0.4, M3 when the side ahead mates in 3, or Win where the tablebases decide (see Tablebases). The shown move's label sits on its square, and an arrow shows Stockfish's best move unless it was played, or the move played was Best or Book.
- **Next key move** goes to the next inaccuracy, mistake, miss or blunder.
- **Retry** sets up the position before the shown move, to find a better one. Stockfish judges your move; **Try again** takes it back for another try.
- Moving a piece in the shown position tries another line. The game's next move just goes forward; any other move starts a branch, which the move list shows under the row of the move it starts after, in a lighter color; while a move of the branch is shown, the board's squares are a little lighter. Stockfish judges the branch's moves as the game's, first in its queue, with their labels, evaluation, reason, best line and reply; the time and Maia-3's rows show a dash. Moving on from a position of the branch keeps its next move if you play it and replaces the moves after it otherwise. Clicking a move of the best line or the best reply plays that line up to it, the best line from the position before the shown move and the reply from the one after it. The left and right arrow keys step through the branch, and Left from its first move goes back to the game. A branch from another position replaces the one there was; it does not count toward the accuracy or the graph, is not saved, and goes when the review ends. Retry is only for the game's moves; Play on and Analysis start from the shown position of the branch.
- **Close review** goes back to the game. While reviewing, the box of the game's buttons is titled **Review**, with Next key move, Retry, Play on and Close review, and the new game's box makes room for the review. A new game, or opening or pasting one, also ends the review.

## Analysis board

**Analysis** takes the moves of the game on the board, also one opened, pasted or being reviewed, at the shown move, and shows the analysis box instead of the game's boxes. Opening or pasting a game or position while it is open opens it there. **Play** goes back to a new game; **Puzzles** also closes it.

- Move either side, by clicking or dragging; there is no opponent and no clock. A move at an earlier position replaces the moves after it, except the line's own next move, which just goes forward to it. Left, Right and the move list step through the line.
- Stockfish searches the shown position deeper and deeper, up to depth 24, with one program of as many threads as a review runs programs (4 on an 8-thread processor) and 64 MB of memory per thread. The box shows the depth reached and the best three lines, each with White's evaluation and as many moves as fit. The bar beside the board shows the evaluation, and an arrow the best move. Each new position shown starts a new search.
- **Show threat** adds what the side that just moved would play if it could move again: a second Stockfish program, of one thread, searches the position with that side to move (300,000 positions, as the review's threat searches), and its line follows the box, its first move a red arrow on the board. There is none while the side to move is in check.
- **Edit position** sets up a position: pick a piece in the box, then left-click squares to place it, over any piece there; right-click empties a square. **Start position** and **Empty board** reset the board. Set the side to move and castling; a castling box can only be ticked while that king and rook are on their first squares. **Done** analyses the position, with no moves yet. It needs one king for each side, no pawn on the first or last rank, no more pieces than promotions can give (at most 8 pawns a side, and a pawn gone for each piece beyond the starting set, such as a third knight or a second queen), and the side not to move not in check; otherwise the status says what is wrong. **Cancel** goes back to the analysis as it was.
- **Play on**, beside Edit position, starts a game from the shown position against Maia-3, with the side at the bottom of the board yours.

## Insights

**Insights** opens a window about the games you keep. Games are only kept while **Keep finished games** in the Settings menu is on; it is off at first.

- While it is on, each game you finish against Maia-3 is kept: ended by checkmate, stalemate, a draw by the rules, time, either side resigning or a draw by agreement, with at least one move of yours after any book moves of a drill. Games left unfinished, opened or pasted games, puzzles and the analysis board are not kept. A game ended again after Take back keeps its file, with the new ending.
- Each game is a file in `~/.local/share/chess/history/`, as JSON: when it ended, the game as PGN with its clock times, how many of its moves were there before you started playing (the moves of a chosen opening, or of an opened game you played on from) and, once you review it, each move's label, White's win chances at each position and Maia-3's estimated ratings. Reviewing a kept game, when it ends or after opening it from Games, adds its review once Stockfish and Maia-3 are done, while keeping is on.
- **Delete kept games…**, under the list in Games, deletes the files, after asking. Turning keeping off leaves them there.
- Your moves in the tabs below are those you played: the moves of a chosen opening, or of an opened game before Play on, are not counted; a drill's moves are.
- **Progress**: your accuracy in each reviewed game, oldest first, and Maia-3's estimate of your rating where there is one (it needs Maia-3 and at least 15 of your moves in the game).
- **Results**: games, wins, draws, losses and score, a draw counting half, with each colour, and with each opening and colour. The opening is the last named position of the game without its variation, e.g. "Sicilian Defense" for "Sicilian Defense: Najdorf Variation".
- **Mistakes**: in the reviewed games, for the opening, the middlegame and the endgame (split as in the review), your moves, your average accuracy, and how many were inaccuracies, mistakes, misses and blunders. Below that, in the reviewed games with a clock, your moves and blunders in time trouble and with more time. Time trouble is less than 10% of your time left after the move, counting the starting time and 40 increments, as lichess's insights count time pressure: 42 s in a 5 min + 3 s game.
- **Games**: the kept games, newest first, with the opening's full name. Double-click one to open it, as Open game does, and review it.

## Source

- `src/board.*`: rules, move generation, FEN and move notation
- `src/pgn.*`: reading and writing games as PGN, and splitting files with several games
- `src/openings.*`: opening names by position, each name's line, and the moves of the lines under a name by position, for drills
- `src/puzzles.*`: reading the puzzles, which moves solve them, the puzzle rating, picking a puzzle and when a missed puzzle or drill position comes back
- `puzzles/select.py`: picking the puzzles from lichess's puzzle database
- `src/maia.*`: running Maia-3 and asking it for moves, and running the review script
- `maia/review.py`: scoring a game's moves with Maia-3 at each rating, for the estimated ratings and how often each move is played
- `src/stockfish.*`: running Stockfish, with the tablebases if they are there, and asking it for evaluations, of a game's positions or deeper and deeper of one
- `src/drawresign.*`: when the opponent offers or accepts a draw or resigns
- `src/insights.*`: results, accuracy trend, mistakes by phase and time trouble over the kept games
- `src/history.*`: the kept games' files
- `src/insightswindow.*`: the insights window and its charts
- `src/review.*`: win chances, accuracy, game phases, move labels, why a move was good or bad, estimated ratings, move chances by rating and practical chances
- `src/badges.*`, `src/evalgraph.*`: the label badges and the graphs of a review
- `src/moveline.*`: drawing moves with piece images, for the move list and the review's lines
- `src/checklist.*`: the lists with boxes to tick, for picking puzzles
- `src/boardview.*`, `src/pieces.*`: the board widget, its animations, the taken pieces, the clocks and piece drawing
- `src/clock.*`: the clock's face, the longest reply delay and the human-like thinking time
- `src/mainwindow.*`: the window, game flow, opening drills, looking back, reviewing, puzzles, the analysis board and its position editor, saving, opening, keeping games and settings
- `src/sounds.*`: which sounds a move gets, mixing them, and the audio output
- `install.sh`: building and installing the game with a menu entry, and removing it
