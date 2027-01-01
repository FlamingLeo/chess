#!/bin/sh
# Builds the Linux release, Chess-<version>-x86_64.AppImage, in the work folder: the game built in an Ubuntu 22.04
# container against Qt's own build, with Qt, Stockfish and Maia-3 inside. It runs on distributions with glibc 2.35
# or later.
#   packaging/appimage.sh [work folder]     (default ~/.cache/chess-release; the downloads are kept there)
# Needs podman, aqt (aqtinstall), uv, git and curl.
set -eu
src=$(cd "$(dirname "$0")/.." && pwd)
work=${1:-$HOME/.cache/chess-release}
mkdir -p "$work" && work=$(cd "$work" && pwd)
. "$src/packaging/common.sh"

# Qt, and the tools that gather the libraries and make the AppImage
qt_install linux gcc_64 gcc_64 "icu qtbase qtsvg"
fetch linuxdeploy-x86_64.AppImage https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
fetch linuxdeploy-plugin-qt-x86_64.AppImage https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
fetch appimagetool-x86_64.AppImage https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
chmod +x "$work"/dl/*.AppImage

# the build container, made once; its containers stay in the caller's cgroup (--cgroups=split)
image=localhost/chess-appimage-build:1
if ! podman image exists "$image"; then
    podman rm -f chess-appimage-setup > /dev/null 2>&1 || true
    podman run --cgroups=split --name chess-appimage-setup docker.io/library/ubuntu:22.04 sh -c '
        apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends g++-12 cmake ninja-build \
            ffmpeg libgl-dev libegl-dev libxkbcommon-dev libfontconfig1 libfreetype6 libdbus-1-3 libglib2.0-0 zlib1g \
            libx11-xcb1 libxcb1 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-randr0 libxcb-render0 \
            libxcb-render-util0 libxcb-shape0 libxcb-shm0 libxcb-sync1 libxcb-xfixes0 libxcb-xkb1 libxkbcommon-x11-0 \
        && rm -rf /var/lib/apt/lists/*'
    podman commit chess-appimage-setup "$image" > /dev/null
    podman rm chess-appimage-setup > /dev/null
fi

# the game with the Qt libraries and plugins it needs, in $work/AppDir
podman run --rm --cgroups=split -v "$src:/src:ro" -v "$work:/work" "$image" sh /src/packaging/appimage-build.sh "$qt"

# Stockfish, Maia-3 and the licences
appdir=$work/AppDir
stockfish_fetch linux-x86-64.tar.gz
cp "$work/stockfish-linux/stockfish/stockfish-linux-x86-64-universal" "$appdir/usr/bin/stockfish"
maia_bundle x86_64-unknown-linux-gnu "$appdir/usr/bin/maia"
doc=$appdir/usr/share/doc/chess
mkdir -p "$doc"
notices "$doc/licenses" "$work/stockfish-linux/stockfish"
{
    cat <<END
Chess $version for Linux
https://github.com/FlamingLeo/chess

END
    included
} > "$doc/README.txt"

# the AppImage
name=Chess-$version-x86_64.AppImage
rm -f "$work/$name"
APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 "$work/dl/appimagetool-x86_64.AppImage" --no-appstream "$appdir" "$work/$name"
echo "Built $work/$name"
