#!/bin/sh
# Builds the game and installs it for the current user, with an entry in the applications menu.
#   ./install.sh              install, or reinstall after changes
#   ./install.sh --uninstall  remove what it installed; the settings stay
set -eu

id=io.github.FlamingLeo.chess
bin=$HOME/.local/bin
data=${XDG_DATA_HOME:-$HOME/.local/share}
desktop=$data/applications/$id.desktop
icon=$data/icons/$id.png

case ${1:-} in
--uninstall)
    rm -f "$bin/chess" "$desktop" "$icon"
    echo "Removed the game. Its settings in ${XDG_CONFIG_HOME:-$HOME/.config}/chess are kept."
    exit 0 ;;
"") ;;
*)
    echo "usage: $0 [--uninstall]" >&2
    exit 2 ;;
esac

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
