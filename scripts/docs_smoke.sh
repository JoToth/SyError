#!/usr/bin/env bash
# Validate local Markdown references and compile/run guide snippets with strict warnings.
set -euo pipefail

repo_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cxx="${CXX:-g++}"
command -v "$cxx" >/dev/null 2>&1 || { echo "Missing compiler: $cxx" >&2; exit 1; }
command -v python3 >/dev/null 2>&1 || { echo "Missing python3" >&2; exit 1; }

python3 "$repo_root/scripts/check_docs_links.py"
workdir="$(mktemp -d)"
trap 'rm -rf -- "$workdir"' EXIT

snippets=(quick_start ownership delegates converter)
for name in "${snippets[@]}"; do
  "$cxx" -std=c++20 -Wall -Wextra -Wpedantic -Werror \
    -I"$repo_root/include" \
    "$repo_root/docs/snippets/$name.cpp" -o "$workdir/$name"
  "$workdir/$name"
  echo "PASS: documentation snippet $name"
done

echo "SyError documentation smoke: PASS (${#snippets[@]}/${#snippets[@]} snippets)"
