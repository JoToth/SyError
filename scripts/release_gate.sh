#!/usr/bin/env bash
set -euo pipefail
repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
# Backwards-compatible alias. GCC/gcov via coverage.sh is the only release gate.
exec "$repo_root/scripts/coverage.sh" --gate "$@"
