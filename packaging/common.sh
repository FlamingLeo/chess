# Shared by windows.sh and appimage.sh: what goes into the release packages, the downloads, and the Maia-3 bundle.
# Expects $src (the repository) and $work (the folder for downloads and builds) to be set.

version=$(sed -n 's/^project(chess VERSION \([0-9.]*\).*/\1/p' "$src/CMakeLists.txt")
# Qt for the AppImage, the version the game is tested with; windows.sh sets 6.5.3, as the WebP plugin of 6.4's MinGW
# build needs DLLs that Qt does not include
qt=6.4.2
stockfish=sf_19
python=3.12.16
python_release=20261215
maia_commit=1e13597c42d4858b7cfd7cfdae01e297263364b2
model_commit=a107d6ceb7b298cb04ae1da4edffe2939858b894
model_sha256=3fc6181d5db789b45a15305732148757ae74efa3e0028e81ba335b462dac45c2
torch_index=https://download.pytorch.org/whl/cpu

mkdir -p "$work/dl"

# fetch <name> <url>: downloads once into $work/dl/<name>
fetch() {
    [ -s "$work/dl/$1" ] || { echo "Downloading $2"; curl -fL --retry 3 -o "$work/dl/$1.part" "$2" && mv "$work/dl/$1.part" "$work/dl/$1"; }
}

# qt_install <linux|windows> <arch> <folder> <archives>: Qt with the parts the game uses, once, into $work/qt/$qt/<folder>
qt_install() {
    [ -d "$work/qt/$qt/$3" ] && return
    (cd "$work" && aqt install-qt "$1" desktop "$qt" "$2" --archives $4 --modules qtimageformats --outputdir qt)
}

# stockfish_fetch <windows-x86-64.zip|linux-x86-64.tar.gz>: Stockfish's universal build, unpacked into
# $work/stockfish-<system>/stockfish (the program, its licence and its source)
stockfish_fetch() {
    system=${1%%-*}
    fetch "stockfish-$1" "https://github.com/official-stockfish/Stockfish/releases/download/$stockfish/stockfish-$system-x86-64-universal.${1#*.}"
    rm -rf "$work/stockfish-$system" && mkdir -p "$work/stockfish-$system"
    case $1 in
    *.zip) (cd "$work/stockfish-$system" && 7z x -bd -y "$work/dl/stockfish-$1" > /dev/null) ;;
    *) tar -xzf "$work/dl/stockfish-$1" -C "$work/stockfish-$system" ;;
    esac
}

# maia_bundle <x86_64-unknown-linux-gnu|x86_64-pc-windows-msvc> <folder>: a Python of its own in <folder>, with Maia-3
# and the package versions the game is tested with (maia-requirements.txt), CPU PyTorch without its C++ headers, link
# libraries and tests, the files compiled, and the 79M model in <folder>/hub as Hugging Face's cache keeps it
maia_bundle() {
    fetch "python-$1.tar.gz" "https://github.com/astral-sh/python-build-standalone/releases/download/$python_release/cpython-$python%2B$python_release-$1-install_only_stripped.tar.gz"
    fetch "python-$python_release-SHA256SUMS" "https://github.com/astral-sh/python-build-standalone/releases/download/$python_release/SHA256SUMS"
    sum=$(grep " cpython-$python+$python_release-$1-install_only_stripped.tar.gz\$" "$work/dl/python-$python_release-SHA256SUMS" | cut -d' ' -f1)
    echo "$sum  $work/dl/python-$1.tar.gz" | sha256sum -c --quiet
    fetch maia3-79m.pt "https://huggingface.co/UofTCSSLab/Maia3-79M/resolve/$model_commit/maia3-79m.pt"
    echo "$model_sha256  $work/dl/maia3-79m.pt" | sha256sum -c --quiet
    rm -rf "$2" "$2.new" && mkdir -p "$2.new"
    tar -xzf "$work/dl/python-$1.tar.gz" -C "$2.new"
    mv "$2.new/python" "$2" && rmdir "$2.new"
    case $1 in
    *windows*) site=$2/Lib/site-packages ;;
    *) site=$2/lib/python${python%.*}/site-packages ;;
    esac
    uv pip install --quiet --target "$site" --python-platform "$1" --python-version "${python%.*}" --extra-index-url "$torch_index" \
        --index-strategy unsafe-best-match -c "$src/packaging/maia-requirements.txt" "maia3 @ git+https://github.com/CSSLab/maia3@$maia_commit"
    # not needed to run a model
    rm -rf "$site/torch/include" "$site/torch/test"
    find "$site/torch/bin" -mindepth 1 -maxdepth 1 ! -name torch_shm_manager -exec rm -rf {} +
    find "$site/torch/lib" -name '*.lib' -delete
    # compiled once, as the AppImage cannot be written to; by a Linux Python of the same version
    python_host=$work/python-host
    if [ ! -x "$python_host/bin/python3" ]; then
        fetch python-x86_64-unknown-linux-gnu.tar.gz "https://github.com/astral-sh/python-build-standalone/releases/download/$python_release/cpython-$python%2B$python_release-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz"
        mkdir -p "$python_host.new" && tar -xzf "$work/dl/python-x86_64-unknown-linux-gnu.tar.gz" -C "$python_host.new"
        mv "$python_host.new/python" "$python_host" && rmdir "$python_host.new"
    fi
    "$python_host/bin/python3" -I -m compileall -q "$site" > /dev/null
    hub=$2/hub/models--UofTCSSLab--Maia3-79M
    mkdir -p "$hub/refs" "$hub/snapshots/$model_commit"
    printf %s "$model_commit" > "$hub/refs/main"
    cp "$work/dl/maia3-79m.pt" "$hub/snapshots/$model_commit/maia3-79m.pt"
}

# notices <folder> <Stockfish's folder>: the licences and sources of what the packages include besides the game
notices() {
    mkdir -p "$1/stockfish" "$1/qt" "$1/miniaudio"
    cp -r "$2/Copying.txt" "$2/AUTHORS" "$2/README.md" "$2/src" "$1/stockfish/"
    cp /usr/share/common-licenses/LGPL-3 /usr/share/common-licenses/GPL-3 "$1/qt/"
    cp "$src/third_party/miniaudio/LICENSE" "$1/miniaudio/"
}

# included: the list of what the packages include besides the game, for their README
included() {
    cat <<END
Included with the game:

- Stockfish 19, GPL-3.0. Licence and source in licenses/stockfish, and at
  https://github.com/official-stockfish/Stockfish/tree/$stockfish
- Maia-3 (the maia folder): Maia-3 at commit ${maia_commit%"${maia_commit#???????}"} (AGPL-3.0, https://github.com/CSSLab/maia3; its Python
  code is in the maia folder) and its 79M model (AGPL-3.0, https://huggingface.co/UofTCSSLab/Maia3-79M), with
  Python $python (PSF licence), PyTorch for CPUs (BSD-3-Clause) and the other Python packages Maia-3 needs, each
  with its licence in its .dist-info folder.
- Qt $qt (qtbase, qtsvg, qtimageformats), LGPL-3.0, in licenses/qt. Source:
  https://download.qt.io/archive/qt/${qt%.*}/$qt/submodules/
- miniaudio, public domain or MIT No Attribution, in licenses/miniaudio.
END
}
