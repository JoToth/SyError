#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cxx="${CXX:-g++}"
command -v "$cxx" >/dev/null 2>&1 || { echo "Missing compiler: $cxx" >&2; exit 1; }

cases=(
  no_implicit_conversion
  no_delegate_registry
  no_const_borrow_for_noncopyable
  no_implicit_converter
  no_converter_mapping
  no_converter_wrong_signature
)
workdir="$(mktemp -d)"
trap 'rm -rf -- "$workdir"' EXIT
for name in "${cases[@]}"; do
  if "$cxx" -std=c++20 -Wall -Wextra -Wpedantic -Werror -fsyntax-only \
       -I"$repo_root/include" "$repo_root/tests/compile_contract/${name}.cpp" \
       >"$workdir/${name}.stdout" 2>"$workdir/${name}.stderr"; then
    echo "FAIL: ${name} unexpectedly compiled (the public API contract regressed)." >&2
    exit 1
  fi
  # Reject compiler infrastructure failures masquerading as expected compile failures.
  if ! grep -Eq 'error:' "$workdir/${name}.stderr"; then
    echo "FAIL: ${name} failed for an unexpected reason." >&2
    cat "$workdir/${name}.stderr" >&2
    exit 1
  fi
  if [[ "$name" == no_delegate_registry ]] && \
     ! grep -q 'Type must expose static DelegateList& getDelegates()' "$workdir/${name}.stderr"; then
    echo "FAIL: ${name} did not fail at the expected contract check." >&2
    cat "$workdir/${name}.stderr" >&2
    exit 1
  fi
  case "$name" in
    no_implicit_converter)
      expected='conversion from'
      ;;
    no_converter_mapping|no_converter_wrong_signature)
      expected='no matching function for call to'
      ;;
    *) expected='' ;;
  esac
  if [[ -n "$expected" ]] && ! grep -q "$expected" "$workdir/${name}.stderr"; then
    echo "FAIL: ${name} failed for an unrelated diagnostic (expected: $expected)." >&2
    cat "$workdir/${name}.stderr" >&2
    exit 1
  fi
  echo "PASS (expected compilation failure): ${name}"
done

# The positive contract is compiled and executed without Catch2 or cppdeps.
"$cxx" -std=c++20 -Wall -Wextra -Wpedantic -Werror \
     -I"$repo_root/include" "$repo_root/tests/compile_contract/converter_positive.cpp" \
     -o "$workdir/converter_positive"
"$workdir/converter_positive"
echo 'PASS: explicit + opted-in implicit external converter API'
echo 'SyError positive and negative API compile contracts: PASS'
