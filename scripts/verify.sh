#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

if [[ "${1:-}" == "--clean" ]]; then
  rm -rf -- "$repo_root/build/tests"
  shift
fi
if (( $# != 0 )); then
  echo "Usage: scripts/verify.sh [--clean]" >&2
  exit 2
fi

cmake --preset tests
cmake --build --preset tests --parallel
ctest --test-dir "$repo_root/build/tests" --output-on-failure
