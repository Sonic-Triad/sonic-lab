#!/bin/zsh
# Render each plugin editor to build/snapshots/<Name>.png (dark) and
# build/snapshots/<Name>-light.png.
#
# The build directory must already be configured with -DSONIC_LAB_BUILD_SNAPSHOT_TOOL=ON
# (scripts/build_and_install.sh does that when SONIC_LAB_CMAKE_ARGS includes the flag).
# This does not install or validate Audio Units.
#
# Optional plugins/<Name>/snapshot.args: the first line is extra arguments, split on
# whitespace, passed through to the snapshot tool (normalised parameter assignments).
set -euo pipefail

ROOT="${0:A:h:h}"
BUILD_DIR="$ROOT/build"
OUT_DIR="$BUILD_DIR/snapshots"
CACHE="$BUILD_DIR/CMakeCache.txt"

[[ -f "$CACHE" ]] || { echo "ci_snapshot.sh: no CMake cache at $CACHE; configure first" >&2; exit 1; }

if ! grep -q '^SONIC_LAB_BUILD_SNAPSHOT_TOOL:BOOL=ON$' "$CACHE"; then
    echo "ci_snapshot.sh: build was not configured with -DSONIC_LAB_BUILD_SNAPSHOT_TOOL=ON" >&2
    exit 1
fi

build_type=Release
cache_type=$(grep '^CMAKE_BUILD_TYPE:' "$CACHE" || true)
if [[ "$cache_type" == *=* ]]; then
    build_type="${cache_type#*=}"
fi

plugins=("$ROOT"/plugins/*/CMakeLists.txt(N:h:t))
if (( ${#plugins} == 0 )); then
    echo "ci_snapshot.sh: no plugins under plugins/" >&2
    exit 1
fi

targets=()
for plugin in "${plugins[@]}"; do
    targets+=("${plugin}Snapshot")
done

cmake --build "$BUILD_DIR" --target "${targets[@]}"

mkdir -p "$OUT_DIR"

for plugin in "${plugins[@]}"; do
    tool="$BUILD_DIR/plugins/$plugin/${plugin}Snapshot_artefacts/$build_type/${plugin}Snapshot"
    [[ -x "$tool" ]] || { echo "ci_snapshot.sh: missing snapshot tool $tool" >&2; exit 1; }

    extra=()
    args_file="$ROOT/plugins/$plugin/snapshot.args"
    if [[ -f "$args_file" ]]; then
        line="${$(<"$args_file")%%$'\n'*}"
        if [[ -n "${line//[[:space:]]/}" ]]; then
            extra=(${=line})
        fi
    fi

    for theme in dark light; do
        suffix=""
        if [[ "$theme" == "light" ]]; then
            suffix="-light"
        fi

        out="$OUT_DIR/${plugin}${suffix}.png"
        echo "Snapshot $plugin ($theme) -> $out"
        "$tool" "$out" "theme=$theme" "${extra[@]}"
        [[ -f "$out" ]] || { echo "ci_snapshot.sh: $tool did not write $out" >&2; exit 1; }
    done
done
