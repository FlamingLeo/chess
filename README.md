# Chess

![A game review in the Analysis tab](docs/screenshot.png)

A chess program for Linux and Windows, written in C++20 with Qt 6.

- Play against Maia-3, a neural network that plays like a person of a chosen rating, with an optional clock.
- Review games with Stockfish.
- Solve puzzles from lichess. Missed puzzles and mistakes from your own games come back on later days.
- Study openings, tactics, basic checkmates, basic endgames and board coordinates.
- Analyse positions with Stockfish, set up your own, and open, paste or save games as PGN.
- Import your own piece sets, board images and sounds.

See the Help menu in the program for how each part works.

## Download

The [releases](https://github.com/FlamingLeo/chess/releases) have ready-made builds with Stockfish 19 and Maia-3 included:

- **Windows** 10 or later, 64-bit: `chess-1.1.0-windows-x64.zip` (607 MB, 1.2 GB unpacked). Unpack it and run `chess.exe`. The program is not signed, so SmartScreen may warn at the first start: choose More info, then Run anyway.
- **Linux**, 64-bit, with glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36 and later): `Chess-1.1.0-x86_64.AppImage` (633 MB). Make it executable with `chmod +x Chess-1.1.0-x86_64.AppImage` and run it. The AppImage uses Qt's own look, not the desktop theme.

What each download includes, with the licences and sources, is listed in its `README.txt` (in the AppImage under `usr/share/doc/chess`).

## Build

You need CMake 3.16 or newer, a C and C++20 compiler, ffmpeg, and the development files for Qt 6 Widgets and Qt 6 SVG. On Debian, Ubuntu and Mint:

```sh
sudo apt install cmake g++ ffmpeg qt6-base-dev qt6-svg-dev
```

Sound plays through [miniaudio](https://miniaud.io) (in `third_party/`), which uses PulseAudio or PipeWire on Linux and WASAPI on Windows.

Imported WebP images also need `qt6-image-formats-plugins`.

```sh
cmake -S . -B build
cmake --build build
./build/chess
```

`packaging/windows.sh` builds the Windows download with MinGW-w64, and `packaging/appimage.sh` builds the AppImage in an Ubuntu 22.04 container with podman. Both keep their downloads and builds in `~/.cache/chess-release`; the top of each script lists what it needs.

## Install

```sh
./install.sh              # build and install as ~/.local/bin/chess, with a menu entry
./install.sh --all        # also install Stockfish, Maia-3 and the tablebases
./install.sh --uninstall  # remove the program, menu entry and icon; the settings and engines stay
```

In a terminal, `install.sh` asks about each of Stockfish, Maia-3 and the tablebases that it does not find. `--stockfish`, `--maia` and `--tablebases` install one part without asking.

## Engines

The engines are separate programs. The game first looks for them beside its own program, where the release downloads have them, then on the PATH. Without them the game still runs, with some buttons greyed out. `install.sh` puts them in `~/.local/bin`.

**Maia-3** is needed to play games. `install.sh` installs it with [uv](https://docs.astral.sh/uv/), and installs uv first if needed. Maia-3 with CPU-only PyTorch and the model takes about 1.2 GB. The game runs Maia-3 offline and cannot fetch the model itself.

**Stockfish** is needed for reviews, the analysis board, draw offers and the endgame practice. `install.sh` downloads the official Linux build from [Stockfish's releases](https://github.com/official-stockfish/Stockfish/releases).

**Syzygy tablebases** are optional. With them, Stockfish judges endgames of up to 5 pieces exactly. They take 939 MiB and go in `~/.local/share/syzygy` (on Windows `%LOCALAPPDATA%\syzygy`).

To install them by hand instead:

```sh
uv tool install --extra-index-url https://download.pytorch.org/whl/cpu "maia3 @ git+https://github.com/CSSLab/maia3"
maia3-cache --model maia3-79m
sudo apt install stockfish
curl -s 'https://syzygy-tables.info/download.txt?source=lichess&max-pieces=5' | wget -c -P ~/.local/share/syzygy -i -
```

## Files

| | Linux | Windows |
|---|---|---|
| Settings | `~/.config/chess/chess.conf` | the registry, under `HKEY_CURRENT_USER\Software\chess\chess` |
| Imported piece sets, boards and sounds | `~/.local/share/chess/` | `%LOCALAPPDATA%\chess\` |
| Kept games, when Keep finished games is on | `~/.local/share/chess/history/` | `%LOCALAPPDATA%\chess\history\` |
| Syzygy tablebases | `~/.local/share/syzygy/` | `%LOCALAPPDATA%\syzygy\` |

## Data scripts

Pick the puzzles again from a newer lichess puzzle file (needs `zstd`):

```sh
python3 puzzles/select.py lichess_db_puzzle.csv.zst puzzles/puzzles.qz
```

Check the opening courses with Stockfish and Maia-3 (takes about 12 minutes):

```sh
"$(dirname "$(readlink -f ~/.local/bin/maia3-uci)")/python" -I courses/check.py
```

## Credits

- Pieces: [Cburnett](https://commons.wikimedia.org/wiki/Category:SVG_chess_pieces), under the 3-clause BSD licence (`pieces/cburnett/LICENSE`).
- Icon: [Nuvola icon set](https://commons.wikimedia.org/wiki/Category:Nuvola_icons) by David Vignoni, LGPL 2.1.
- Sounds: [freesound.org](https://freesound.org), CC0.
- Opening names: [lichess chess-openings](https://github.com/lichess-org/chess-openings), CC0.
- Puzzles: [lichess puzzle database](https://database.lichess.org/#puzzles), CC0.
- [Maia-3](https://github.com/CSSLab/maia3) (University of Toronto, AGPL-3.0) and [Stockfish](https://stockfishchess.org) (GPL-3.0) are not part of this repository. The downloads include them as separate programs, which the game runs.
