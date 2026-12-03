#!/usr/bin/env python3
"""Check relative links to local files in documentation Markdown."""

from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
LINK = re.compile(r"(?<!!)\[[^\]]+\]\(([^)]+)\)")


def main() -> int:
    files = [ROOT / 'README.md', ROOT / 'examples' / 'README.md']
    files += sorted((ROOT / 'docs').rglob('*.md'))
    failures = []
    count = 0
    for document in files:
        content = document.read_text(encoding='utf-8')
        for match in LINK.finditer(content):
            target = match.group(1).strip().split('#', 1)[0].split('?', 1)[0]
            if not target or target.startswith(('http://', 'https://', 'mailto:', '/')):
                continue
            if target.startswith('<') and target.endswith('>'):
                target = target[1:-1]
            count += 1
            resolved = (document.parent / target).resolve()
            if not resolved.is_relative_to(ROOT.resolve()) or not resolved.exists():
                failures.append(f'{document.relative_to(ROOT)}: {match.group(1)}')
    for failure in failures:
        print(f'BROKEN: {failure}', file=sys.stderr)
    if failures:
        print(f'Documentation links: FAIL ({len(failures)} broken)', file=sys.stderr)
        return 1
    print(f'Documentation links: PASS ({count} local links, {len(files)} Markdown files)')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
