#!/bin/sh
# Builds the game and installs it for the current user, with an entry in the applications menu, and on request
# Stockfish, Maia-3 and the Syzygy tablebases.
#   ./install.sh              install, or reinstall after changes; in a terminal, asks about the parts not found
#   ./install.sh --all        also Stockfish, Maia-3 and the tablebases, without questions
#   ./install.sh --stockfish --maia --tablebases
#                             also the parts named, without questions
#   ./install.sh --uninstall  remove the game; the settings, engines and tablebases stay
set -eu

id=io.github.FlamingLeo.chess
bin=$HOME/.local/bin
data=${XDG_DATA_HOME:-$HOME/.local/share}
desktop=$data/applications/$id.desktop
icon=$data/icons/$id.png
tables=$data/syzygy

usage() {
    echo "usage: $0 [--all | --stockfish | --maia | --tablebases ... | --uninstall]" >&2
    exit 2
}

# options
stockfish= maia= tablebases= chosen=
for arg; do
    case $arg in
    --uninstall)
        [ $# -eq 1 ] || usage
        rm -f "$bin/chess" "$desktop" "$icon"
        echo "Removed the game. Its settings in ${XDG_CONFIG_HOME:-$HOME/.config}/chess are kept, as are Stockfish, Maia-3 and the tablebases."
        exit 0 ;;
    --all) stockfish=1 maia=1 tablebases=1 chosen=1 ;;
    --stockfish) stockfish=1 chosen=1 ;;
    --maia) maia=1 chosen=1 ;;
    --tablebases) tablebases=1 chosen=1 ;;
    *) usage ;;
    esac
done

# where an engine is, if it is on the PATH or in ~/.local/bin
found() {
    command -v "$1" 2>/dev/null || { [ -x "$bin/$1" ] && echo "$bin/$1"; }
}

# a yes or no question; the default for an empty answer is y or n
ask() {
    printf '%s ' "$1"
    read -r answer || answer=
    case ${answer:-$2} in [Yy]*) return 0 ;; *) return 1 ;; esac
}

# in a terminal without options: questions about the parts not found
if [ -z "$chosen" ] && [ -t 0 ] && [ -t 1 ]; then
    if [ -z "$(found stockfish)" ] && ask "Install Stockfish (80 MB), needed for reviews and analysis? [Y/n]" y; then stockfish=1; fi
    if [ -z "$(found maia3-uci)" ] && ask "Install Maia-3 (1.2 GB, with uv), needed to play games? [Y/n]" y; then maia=1; fi
    if [ ! -d "$tables" ] && ask "Download the Syzygy tablebases (939 MiB), for exact endgames? [y/N]" n; then tablebases=1; fi
fi

# build
src=$(cd "$(dirname "$0")" && pwd)
cmake -S "$src" -B "$src/build" >/dev/null
cmake --build "$src/build" --parallel

# copy the program and rename it into place, so a running game keeps its file
mkdir -p "$bin" "$data/applications" "$data/icons"
cp "$src/build/chess" "$bin/.chess.new"
mv -f "$bin/.chess.new" "$bin/chess"

# menu entry and icon
cp "$src/icons/icon.png" "$icon"
cat > "$desktop" <<END
[Desktop Entry]
Type=Application
Name=Chess
Comment=Play against a bot or Maia-3, review games and solve puzzles
Exec=$bin/chess
Icon=$id
Categories=Game;BoardGame;
StartupWMClass=chess
END
echo "Installed $bin/chess, with Chess in the applications menu."

tmp=$(mktemp -d)
trap 'rm -rf "$tmp" "$bin/.stockfish.new"' EXIT

# Stockfish: the official build for the processor
if [ -n "$stockfish" ]; then
    if path=$(found stockfish); then
        echo "Stockfish is already installed: $path"
    else
        case $(uname -m) in
        x86_64) arch=x86-64 ;;
        aarch64 | arm64) arch=arm64 ;;
        riscv64) arch=riscv64 ;;
        *) echo "There is no Stockfish build for $(uname -m) processors; install Stockfish with your package manager." >&2; exit 1 ;;
        esac
        name=stockfish-linux-$arch-universal
        echo "Downloading Stockfish..."
        curl -fL --progress-bar -o "$tmp/stockfish.tar.gz" "https://github.com/official-stockfish/Stockfish/releases/latest/download/$name.tar.gz"
        tar -xzf "$tmp/stockfish.tar.gz" -C "$tmp" "stockfish/$name"
        cp "$tmp/stockfish/$name" "$bin/.stockfish.new"
        chmod 755 "$bin/.stockfish.new"
        mv -f "$bin/.stockfish.new" "$bin/stockfish"
        echo "Installed $bin/stockfish."
    fi
fi

# Maia-3: with uv, installed first by its own installer if missing, then the model
if [ -n "$maia" ]; then
    if path=$(found maia3-uci); then
        echo "Maia-3 is already installed: $path"
    else
        command -v git >/dev/null || { echo "Maia-3 needs git; install it first, e.g. with: sudo apt install git" >&2; exit 1; }
        if ! uv=$(found uv); then
            echo "Installing uv..."
            curl -LsSf -o "$tmp/uv-install.sh" https://astral.sh/uv/install.sh
            env UV_INSTALL_DIR="$bin" UV_NO_MODIFY_PATH=1 sh "$tmp/uv-install.sh"
            uv=$bin/uv
        fi
        echo "Installing Maia-3..."
        "$uv" tool install --extra-index-url https://download.pytorch.org/whl/cpu "maia3 @ git+https://github.com/CSSLab/maia3"
        "$("$uv" tool dir --bin)/maia3-cache" --model maia3-79m
        echo "Installed Maia-3."
    fi
fi

# the tablebases: lichess's mirror, resuming a download that was cut off
if [ -n "$tablebases" ]; then
    command -v wget >/dev/null || { echo "The tablebases need wget; install it first, e.g. with: sudo apt install wget" >&2; exit 1; }
    echo "Downloading the tablebases into $tables..."
    curl -fsS -o "$tmp/tables.txt" "https://syzygy-tables.info/download.txt?source=lichess&max-pieces=5"
    mkdir -p "$tables"
    wget -c -q --show-progress -P "$tables" -i "$tmp/tables.txt"
    echo "Downloaded the tablebases."
fi

# what the game will not find
if [ -n "$stockfish$maia" ]; then
    case :$PATH: in
    *":$bin:"*) ;;
    *) echo "$bin is not on the PATH, so the game will not find the engines there. Add it to PATH, or log out and in again (Debian, Ubuntu and Mint add it then)." ;;
    esac
fi
[ -n "$(found stockfish)" ] || echo "Stockfish was not found; ./install.sh --stockfish installs it."
[ -n "$(found maia3-uci)" ] || echo "Maia-3 was not found; ./install.sh --maia installs it."
