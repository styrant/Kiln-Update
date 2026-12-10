#!/usr/bin/env bash
# Build Kiln on macOS (Audio Unit + VST3 + Standalone) and install it for Logic / any DAW.
#   ./build_mac.sh                 Apple Silicon (or Intel) native build
#   KILN_UNIVERSAL=1 ./build_mac.sh   arm64 + x86_64 universal build
set -euo pipefail
cd "$(dirname "$0")"

say() { printf "\n\033[1;33m==> %s\033[0m\n" "$*"; }

say "Kiln: macOS build"

# 1. Xcode Command Line Tools (compiler + codesign)
if ! xcode-select -p >/dev/null 2>&1; then
    say "Installing Xcode Command Line Tools (a system dialog will appear)"
    xcode-select --install || true
    echo "Re-run ./build_mac.sh once that installer finishes."
    exit 1
fi

# 2. CMake: already installed, or via Homebrew (standard or ~/.homebrew), or via pip
if ! command -v cmake >/dev/null 2>&1; then
    for b in /opt/homebrew/bin/brew /usr/local/bin/brew "$HOME/.homebrew/bin/brew"; do
        if [ -x "$b" ]; then eval "$("$b" shellenv)"; break; fi
    done
fi
if ! command -v cmake >/dev/null 2>&1; then
    if command -v brew >/dev/null 2>&1; then
        say "Installing CMake with Homebrew"
        brew install cmake
    else
        say "Installing CMake with pip (user install)"
        python3 -m pip install --user --upgrade cmake
        export PATH="$(python3 -m site --user-base)/bin:$PATH"
    fi
fi
echo "Using $(cmake --version | head -n 1)"

# 3. Configure and build (JUCE 8 is fetched from GitHub on the first run)
EXTRA=()
if [ "${KILN_UNIVERSAL:-0}" = "1" ]; then EXTRA+=(-DKILN_UNIVERSAL=ON); fi
if [ -n "${KILN_JUCE_PATH:-}" ]; then EXTRA+=(-DKILN_JUCE_PATH="$KILN_JUCE_PATH"); fi

say "Configuring"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release ${EXTRA[@]+"${EXTRA[@]}"}

say "Building (takes a few minutes the first time)"
cmake --build build --config Release --target Kiln_AU Kiln_VST3 Kiln_Standalone -j "$(sysctl -n hw.ncpu)"

# 4. Install into your user plug-in folders and sign ad hoc (required on Apple Silicon)
PLUGINS_DIR="$HOME/Library/Audio/Plug-Ins"
AU_DIR="$PLUGINS_DIR/Components"
VST3_DIR="$PLUGINS_DIR/VST3"

writable() {
    for d in "$@"; do
        mkdir -p "$d" 2>/dev/null || return 1
        [ -w "$d" ] || return 1
        if [ -e "$d/Kiln.component" ] || [ -e "$d/Kiln.vst3" ]; then
            rm -rf "$d/Kiln.component" "$d/Kiln.vst3" 2>/dev/null || return 1
        fi
    done
}

if ! writable "$AU_DIR" "$VST3_DIR"; then
    say "Your plug-in folder isn't writable by your account"
    echo "  $PLUGINS_DIR is owned by another user (plug-in installers often leave it owned by root)."
    echo "  The fix gives it back to you: sudo chown -R $(id -un):staff \"$PLUGINS_DIR\""
    printf "  Fix it now? macOS will ask for your password. [y/N] "
    read -r answer
    case "$answer" in
        [Yy]*)
            sudo mkdir -p "$AU_DIR" "$VST3_DIR"
            sudo chown -R "$(id -un)":staff "$PLUGINS_DIR"
            writable "$AU_DIR" "$VST3_DIR" || { echo "Still not writable; check $PLUGINS_DIR in Finder > Get Info."; exit 1; }
            ;;
        *)
            echo "Run the command above, then ./build_mac.sh again (the build is cached, so it's quick)."
            exit 1
            ;;
    esac
fi
cp -R build/Kiln_artefacts/Release/AU/Kiln.component "$AU_DIR/"
cp -R build/Kiln_artefacts/Release/VST3/Kiln.vst3 "$VST3_DIR/"
codesign --force --deep --sign - "$AU_DIR/Kiln.component" "$VST3_DIR/Kiln.vst3"
xattr -dr com.apple.quarantine "$AU_DIR/Kiln.component" "$VST3_DIR/Kiln.vst3" 2>/dev/null || true

# 5. Refresh the Audio Unit cache and validate the way Logic does
say "Validating the Audio Unit (auval)"
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
if auval -v aufx Kiln Vrip > build/auval.log 2>&1; then
    tail -n 3 build/auval.log
else
    tail -n 25 build/auval.log
    echo "auval reported a problem; full log in build/auval.log"
    exit 1
fi

say "Done"
echo "  AU:         $AU_DIR/Kiln.component"
echo "  VST3:       $VST3_DIR/Kiln.vst3"
echo "  Standalone: $(pwd)/build/Kiln_artefacts/Release/Standalone/Kiln.app"
echo
echo "In Logic: Audio FX slot > Audio Units > Velvet Ripple > Kiln."
echo "If it doesn't show up, open Logic Pro > Settings > Plug-in Manager and click Reset & Rescan Selection."
