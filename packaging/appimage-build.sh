#!/bin/sh
# Run by appimage.sh in the build container, with the repository in /src and the work folder in /work: builds the
# game against Qt from /work/qt/<version>, and puts it into /work/AppDir with the Qt libraries and plugins it needs.
#   appimage-build.sh <Qt version>
set -eu
qt=/work/qt/$1/gcc_64
build=/work/build-linux
CC=gcc-12 CXX=g++-12 cmake -S /src -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qt"
cmake --build "$build"

# the menu entry and icon
id=io.github.FlamingLeo.chess
files=/work/appimage-files
rm -rf "$files" && mkdir -p "$files"
cat > "$files/$id.desktop" <<END
[Desktop Entry]
Type=Application
Name=Chess
Comment=Play against Maia-3, review games, solve puzzles and study
Exec=chess
Icon=$id
Categories=Game;BoardGame;
StartupWMClass=chess
END
cp /src/icons/icon.png "$files/$id.png"

# the program with its libraries, but D-Bus from the system with the libraries it brings along (the options for
# linuxdeploy, the variable for its Qt plugin)
rm -rf /work/AppDir
set -f
system="libdbus-1.so* libsystemd.so* libgcrypt.so* liblz4.so* liblzma.so* libzstd.so* libcap.so*"
export QMAKE="$qt/bin/qmake" LD_LIBRARY_PATH="$qt/lib" APPIMAGE_EXTRACT_AND_RUN=1 LINUXDEPLOY_EXCLUDED_LIBRARIES="$(echo $system | tr ' ' ';')"
/work/dl/linuxdeploy-x86_64.AppImage --appdir /work/AppDir --executable "$build/chess" --desktop-file "$files/$id.desktop" \
    --icon-file "$files/$id.png" $(printf -- "--exclude-library %s " $system) --plugin qt
