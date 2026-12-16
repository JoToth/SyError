#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
workdir="$(mktemp -d)"
trap 'rm -rf -- "$workdir"' EXIT

exercise_layout() {
  local layout="$1"
  local custom_include="$2"
  local build="$workdir/library-build-$layout"
  local staging="$workdir/staging-$layout"
  local relocated="$workdir/relocated-$layout"
  local consumer="$workdir/consumer-build-$layout"
  local extra_args=()
  if [[ -n "$custom_include" ]]; then
    extra_args+=("-DCMAKE_INSTALL_INCLUDEDIR=$custom_include")
  fi

  # No test dependency, network bootstrap, or global installation.
  cmake -S "$repo_root" -B "$build" \
    -DCMAKE_CXX_COMPILER=g++ \
    -DBUILD_TESTING=OFF \
    -DSYERROR_USE_CPPDEPS=OFF \
    -DCMAKE_INSTALL_PREFIX="$staging" \
    "${extra_args[@]}"
  cmake --build "$build" --parallel
  cmake --install "$build"

  # Moving the installation catches source/build-tree paths in the export.
  mv "$staging" "$relocated"
  # The BSD-3-Clause notice must ship with the installed package, not just GitHub.
  local installed_license="$relocated/share/licenses/SyError/LICENSE"
  if [[ ! -f "$installed_license" ]] || ! cmp -s "$repo_root/LICENSE" "$installed_license"; then
    echo "FAIL: missing or modified installed SyError BSD-3-Clause license ($layout)." >&2
    exit 1
  fi
  cmake -S "$repo_root/tests/consumer" -B "$consumer" \
    -DCMAKE_CXX_COMPILER=g++ \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$relocated"

  # The version configuration must reject an incompatible major version.
  if cmake -S "$repo_root/tests/consumer" -B "$workdir/incompatible-$layout" \
       -DCMAKE_CXX_COMPILER=g++ \
       -DCMAKE_PREFIX_PATH="$relocated" \
       -DSYERROR_CONSUMER_VERSION=2 \
       >"$workdir/incompatible-$layout.log" 2>&1; then
    echo 'FAIL: incompatible SyError major version unexpectedly resolved.' >&2
    exit 1
  fi
  if ! grep -q 'not accepted' "$workdir/incompatible-$layout.log" || \
     ! grep -q 'requested version "2"' "$workdir/incompatible-$layout.log"; then
    echo 'FAIL: incompatible version was not rejected by the version check.' >&2
    cat "$workdir/incompatible-$layout.log" >&2
    exit 1
  fi

  cmake --build "$consumer" --parallel
  ctest --test-dir "$consumer" --output-on-failure --no-tests=error
  echo "SyError installed package consumer: PASS ($layout, relocated, BUILD_TESTING=OFF)"
}

exercise_layout default ''
exercise_layout custom 'include/syerror-custom'

# Also verify in-tree use as a subproject; no test-only downloads required.
cmake -S "$repo_root/tests/consumer" -B "$workdir/subdirectory-consumer" \
  -DCMAKE_CXX_COMPILER=g++ \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF \
  -DSYERROR_USE_CPPDEPS=OFF \
  -DSYERROR_CONSUMER_FROM_SOURCE=ON \
  -DSYERROR_SOURCE_DIR="$repo_root"
cmake --build "$workdir/subdirectory-consumer" --parallel
ctest --test-dir "$workdir/subdirectory-consumer" --output-on-failure --no-tests=error
echo 'SyError add_subdirectory consumer: PASS (BUILD_TESTING=OFF)'

# A consuming project can have BUILD_TESTING=ON for its own tests. SyError
# must not bootstrap cppdeps or build Catch2 when used as a dependency.
# The intentionally invalid bootstrap URL makes a regression fail immediately
# without relying on network availability.
cmake -S "$repo_root/tests/consumer" -B "$workdir/subdirectory-parent-testing-on" \
  -DCMAKE_CXX_COMPILER=g++ \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON \
  -DSYERROR_CONSUMER_FROM_SOURCE=ON \
  -DSYERROR_SOURCE_DIR="$repo_root" \
  -DCPPDEPS_BOOTSTRAP_URL="file://$workdir/absent-bootstrap.cmake"
cmake --build "$workdir/subdirectory-parent-testing-on" --parallel
ctest --test-dir "$workdir/subdirectory-parent-testing-on" --output-on-failure --no-tests=error
if [[ -e "$workdir/subdirectory-parent-testing-on/_deps/cppdeps-src" ]]; then
  echo 'FAIL: SyError nested consumer unexpectedly bootstrapped cppdeps.' >&2
  exit 1
fi
echo 'SyError add_subdirectory consumer: PASS (parent BUILD_TESTING=ON, no cppdeps bootstrap)'
