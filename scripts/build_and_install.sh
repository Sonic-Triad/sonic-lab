#!/bin/zsh
# Build Audio Units, ad-hoc sign them, install them for the current user and validate with auval.
#
#   scripts/build_and_install.sh                  # every plugin in plugins/
#   scripts/build_and_install.sh TriadOverdrive   # just the named plugin folder(s)
#
# SONIC_LAB_CMAKE_ARGS, when set, is a whitespace-separated list of extra cmake
# arguments (ccache launchers, -DSONIC_LAB_ENABLE_LTO=OFF, the snapshot tool).
# Unset, configure stays -G Ninja -DCMAKE_BUILD_TYPE=Release with no extras.
set -euo pipefail

ROOT="${0:A:h:h}"
BUILD_DIR="$ROOT/build"
DEST="$HOME/Library/Audio/Plug-Ins/Components"
AUVAL_TIMEOUT=180
AUVAL_ATTEMPTS=4

if (( $# > 0 )); then
    plugins=("$@")
else
    plugins=("$ROOT"/plugins/*/CMakeLists.txt(N:h:t))
fi

for plugin in "${plugins[@]}"; do
    [[ -f "$ROOT/plugins/$plugin/CMakeLists.txt" ]] || { echo "No plugin folder: plugins/$plugin" >&2; exit 1; }
done

if [[ ! -f "$ROOT/external/JUCE/CMakeLists.txt" ]]; then
    git -C "$ROOT" submodule update --init
fi

cmake_args=(-S "$ROOT" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release)
if [[ -n "${SONIC_LAB_CMAKE_ARGS:-}" ]]; then
    cmake_args+=(${=SONIC_LAB_CMAKE_ARGS})
fi
cmake "${cmake_args[@]}"
cmake --build "$BUILD_DIR" --target "${plugins[@]/%/_AU}"

mkdir -p "$DEST"
components=()

for plugin in "${plugins[@]}"; do
    built=("$BUILD_DIR/plugins/$plugin/${plugin}_artefacts/Release/AU/"*.component)
    codesign --force --deep --sign - "$built[1]"

    installed="$DEST/${built[1]:t}"
    rm -rf "$installed"
    cp -R "$built[1]" "$DEST/"
    components+=("$installed")
    echo "Installed $installed"
done

# AudioComponentRegistrar keeps a cache of bundles it has already scanned.
# On a fresh machine (and on CI) the first auval after install often runs
# before that rescan finishes and reports that the component does not exist.
refresh_registrar() {
    rm -rf "$HOME/Library/Caches/AudioUnitCache" \
           "$HOME/Library/Caches/com.apple.audiounits.cache"
    killall -9 AudioComponentRegistrar 2>/dev/null || true
    sleep 5
}

# alarm survives exec, so a hung auval is killed and the shell sees exit 142.
run_auval() {
    perl -e 'alarm shift; exec @ARGV or die $!' "$AUVAL_TIMEOUT" auval "$@"
}

component_not_registered() {
    grep -E -q "didn't find the component|did not find the component|Cannot get Component's Name" "$1"
}

refresh_registrar

failed=0

for component in "${components[@]}"; do
    plist="$component/Contents/Info.plist"
    type=$(/usr/libexec/PlistBuddy -c "Print :AudioComponents:0:type" "$plist")
    subtype=$(/usr/libexec/PlistBuddy -c "Print :AudioComponents:0:subtype" "$plist")
    manufacturer=$(/usr/libexec/PlistBuddy -c "Print :AudioComponents:0:manufacturer" "$plist")

    name="${component:t:r}"
    log="$BUILD_DIR/auval-${name// /_}.log"
    passed=0

    for (( attempt = 1; attempt <= AUVAL_ATTEMPTS; attempt++ )); do
        if run_auval -v "$type" "$subtype" "$manufacturer" > "$log" 2>&1; then
            passed=1
            break
        fi

        # A real test failure is not a registrar race. Stop retrying those.
        if ! component_not_registered "$log"; then
            break
        fi

        if (( attempt < AUVAL_ATTEMPTS )); then
            echo "auval did not see $name (attempt $attempt), refreshing AudioComponentRegistrar" >&2
            refresh_registrar
        fi
    done

    if (( passed )); then
        echo "auval PASSED: $name ($type $subtype $manufacturer)"
    else
        echo "auval FAILED: $name ($type $subtype $manufacturer), see $log" >&2
        run_auval -a >> "$log" 2>&1 || true
        failed=1
    fi
done

exit $failed
