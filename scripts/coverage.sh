#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

clean=0
gate=0
for argument in "$@"; do
  case "$argument" in
    --clean) clean=1 ;;
    --gate) gate=1 ;;
    *) echo "Usage: scripts/coverage.sh [--clean] [--gate]" >&2; exit 2 ;;
  esac
done

if (( clean )); then
  rm -rf -- "$repo_root/build/coverage"
fi

command -v gcov >/dev/null 2>&1 || { echo "Missing gcov" >&2; exit 1; }
command -v python3 >/dev/null 2>&1 || { echo "Missing python3" >&2; exit 1; }
command -v cmake >/dev/null 2>&1 || { echo "Missing cmake" >&2; exit 1; }
command -v ctest >/dev/null 2>&1 || { echo "Missing ctest" >&2; exit 1; }

if (( gate )); then
  # Test the GCC report parser itself before trusting its release verdict.
  python3 -m unittest discover -s "$repo_root/tests" -p 'test_coverage_report.py'
fi

cmake --preset coverage
cmake --build --preset coverage --parallel

build_dir="$repo_root/build/coverage"
report_dir="$build_dir/coverage/gcov"
mkdir -p -- "$report_dir"
# Avoid mixing results from earlier runs; compiled .gcno files stay intact.
find "$build_dir" -type f -name '*.gcda' -delete
find "$report_dir" -maxdepth 1 -type f -name '*.gcov' -delete

# Even when tests are RED, generate diagnostics and preserve CTest failure.
ctest_args=(--test-dir "$build_dir" --output-on-failure)
if (( gate )); then
  ctest_args+=(--no-tests=error)
fi
test_status=0
ctest "${ctest_args[@]}" || test_status=$?

report_args=(--root "$repo_root" --build "$build_dir")
if (( gate )); then
  report_args+=(--release-gate)
fi
report_status=0
python3 "$repo_root/scripts/coverage_report.py" "${report_args[@]}" || report_status=$?

if (( test_status != 0 )); then
  echo "CTest failed (RED); coverage is partial, not a passing gate." >&2
fi
if (( gate )); then
  if (( test_status != 0 || report_status != 0 )); then
    echo "Release gate: FAIL (tests and 100% line + branch coverage required)" >&2
    exit 1
  fi
  echo "Release gate: PASS (tests and 100% line + branch coverage)"
fi
if (( report_status != 0 )); then
  exit "$report_status"
fi
exit "$test_status"
