#!/bin/sh
# Builds the Windows release, chess-<version>-windows-x64.zip, in the work folder: the game cross-compiled with
# MinGW-w64 against Qt's MinGW build, with Qt, the MinGW runtime, Stockfish and Maia-3 beside it.
#   packaging/windows.sh [work folder]     (default ~/.cache/chess-release; the downloads are kept there)
# Needs x86_64-w64-mingw32-g++-posix, cmake, ninja, ffmpeg, aqt (aqtinstall), uv, git, curl, 7z and cabextract.
set -eu
src=$(cd "$(dirname "$0")/.." && pwd)
work=${1:-$HOME/.cache/chess-release}
mkdir -p "$work" && work=$(cd "$work" && pwd)
. "$src/packaging/common.sh"
qt=6.5.3

# Qt for MinGW, and Qt for Linux for its build tools (moc, rcc)
qt_install windows win64_mingw mingw_64 "qtbase qtsvg"
qt_install linux gcc_64 gcc_64 "icu qtbase qtsvg"
qtw=$work/qt/$qt/mingw_64

# the game
build=$work/build-windows
cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$src/packaging/mingw.cmake" \
    -DCMAKE_PREFIX_PATH="$qtw" -DQT_HOST_PATH="$work/qt/$qt/gcc_64"
cmake --build "$build"

# the game with Qt and the compiler's runtime
name=chess-$version-windows-x64
out=$work/$name
rm -rf "$out" && mkdir -p "$out"
cp "$build/chess.exe" "$out/"
for dll in Qt6Core Qt6Gui Qt6Widgets Qt6Svg; do
    cp "$qtw/bin/$dll.dll" "$out/"
done
for plugin in platforms/qwindows styles/qwindowsvistastyle iconengines/qsvgicon imageformats/qsvg imageformats/qwebp \
    imageformats/qjpeg imageformats/qgif imageformats/qico; do
    mkdir -p "$out/${plugin%/*}" && cp "$qtw/plugins/$plugin.dll" "$out/$plugin.dll"
done
runtime=$(dirname "$(x86_64-w64-mingw32-g++-posix -print-libgcc-file-name)")
cp "$runtime/libgcc_s_seh-1.dll" "$runtime/libstdc++-6.dll" "$(x86_64-w64-mingw32-g++-posix -print-file-name=libwinpthread-1.dll)" "$out/"

# Stockfish and Maia-3
stockfish_fetch windows-x86-64.zip
cp "$work/stockfish-windows/stockfish/stockfish-windows-x86-64-universal.exe" "$out/stockfish.exe"
maia_bundle x86_64-pc-windows-msvc "$out/maia"

# the Microsoft C++ runtime that PyTorch needs and Windows does not include, from Microsoft's redistributable, beside
# Maia-3's Python
fetch vc_redist.x64.exe https://aka.ms/vs/17/release/vc_redist.x64.exe
vc=$work/vc_redist
rm -rf "$vc" && cabextract -q -d "$vc" "$work/dl/vc_redist.x64.exe"
for cab in "$vc"/a*; do
    if cabextract -l "$cab" 2>/dev/null | grep -q '| vcruntime140_threads.dll_amd64$'; then cabextract -q -d "$vc/dlls" "$cab"; fi
done
for dll in vcruntime140 vcruntime140_1 vcruntime140_threads msvcp140 msvcp140_atomic_wait; do
    cp "$vc/dlls/$dll.dll_amd64" "$out/maia/$dll.dll"
done

# the licences, and what the folder holds
notices "$out/licenses" "$work/stockfish-windows/stockfish"
mkdir -p "$out/licenses/mingw"
cp /usr/share/doc/gcc-mingw-w64-base/copyright "$out/licenses/mingw/gcc-runtime.txt"
cp /usr/share/doc/mingw-w64-common/copyright "$out/licenses/mingw/mingw-w64.txt"
{
    cat <<END
Chess $version for Windows
https://github.com/FlamingLeo/chess

Run chess.exe. Nothing needs installing; keep the files of this folder together. The settings are kept in the
registry under HKEY_CURRENT_USER\\Software\\chess\\chess, and the kept games and imports in %LOCALAPPDATA%\\chess.

END
    included
    cat <<END
- The MinGW-w64 runtime: libgcc and libstdc++ (GPL-3.0 with the GCC Runtime Library Exception) and winpthreads
  (MIT), in licenses/mingw.
- Microsoft's Visual C++ runtime (msvcp140.dll and four other DLLs in the maia folder), which PyTorch needs, from
  Microsoft's Visual C++ Redistributable.
END
} | sed 's/$/\r/' > "$out/README.txt"

# the zip
rm -f "$work/$name.zip"
(cd "$work" && 7z a -tzip -mx=7 -bd "$name.zip" "$name" > /dev/null)
echo "Built $work/$name.zip"
