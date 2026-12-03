#!/usr/bin/env bash
# Build and execute every self-contained example with no Catch2, cppdeps or network.
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cxx="${CXX:-g++}"
command -v "$cxx" >/dev/null 2>&1 || { echo "Missing compiler: $cxx" >&2; exit 1; }
workdir="$(mktemp -d)"
trap 'rm -rf -- "$workdir"' EXIT

cmake -S "$repo_root" -B "$workdir/build" \
    -DCMAKE_CXX_COMPILER="$cxx" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS='-Wall -Wextra -Wpedantic -Werror' \
    -DBUILD_TESTING=OFF \
    -DSYERROR_USE_CPPDEPS=OFF \
    -DSYERROR_BUILD_EXAMPLES=ON
cmake --build "$workdir/build" --parallel "${SYERROR_EXAMPLE_JOBS:-2}"

examples=(
    basic_wrapping
    typed_routing
    snapshot_reconfiguration
    selective_exclusions
    cloning_strategies
    legacy_bridge
    concurrent_dispatch
    legacy_converter
)

for example in "${examples[@]}"; do
    executable="$workdir/build/examples/syerror_example_${example}"
    if [[ ! -x "$executable" ]]; then
        echo "FAIL (missing example executable): $example" >&2
        exit 1
    fi
    "$executable"
    echo "PASS: $example"
done

echo "SyError examples: PASS (${#examples[@]}/${#examples[@]}, no Catch2/cppdeps)"
