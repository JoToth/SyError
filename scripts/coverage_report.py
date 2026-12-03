#!/usr/bin/env python3
"""Aggregate GCC gcov JSON data for SyError production sources only."""

import argparse
import gzip
import json
from pathlib import Path
import subprocess
import sys


def project_source(path: Path, root: Path) -> bool:
    try:
        relative = path.resolve().relative_to(root.resolve())
    except ValueError:
        return False
    return len(relative.parts) >= 2 and relative.parts[0] in {"include", "src"} and path.suffix in {".h", ".hpp", ".hxx", ".c", ".cc", ".cpp", ".cxx"}


def expected_production_files(root: Path) -> set[str]:
    """Detect sources completely absent from gcov, not just uncovered lines."""
    return {
        path.relative_to(root).as_posix()
        for directory in (root / "include", root / "src")
        if directory.is_dir()
        for path in directory.rglob("*")
        if path.is_file() and project_source(path, root)
    }


def accumulate(totals: dict, report: dict, root: Path) -> None:
    for source in report.get("files", []):
        path = Path(source["file"])
        if not path.is_absolute():
            path = (Path(report.get("current_working_directory", str(root))) / path).resolve()
        if not project_source(path, root):
            continue
        relative = path.relative_to(root.resolve()).as_posix()
        lines = totals.setdefault(relative, {})
        for line in source.get("lines", []):
            number = int(line["line_number"])
            count = int(line.get("count", 0))
            entry = lines.setdefault(number, {"count": 0, "branches": {}, "exception_edges": {}})
            entry["count"] += count
            # A header line can be attributed to multiple template instantiations.
            # The gcov branch *index* is scoped to the function, not to the line.
            # Keep each CFG edge separate, merging only equivalent edges from
            # repeated compilation units of the same function.
            function = line.get("function_name", "<unknown>")
            for index, branch in enumerate(line.get("branches", [])):
                edge = (function, index, int(branch.get("source_block_id", -1)),
                        int(branch.get("destination_block_id", -1)))
                entry["branches"][edge] = entry["branches"].get(edge, 0) + int(branch.get("count", 0))
                entry["exception_edges"][edge] = (
                    entry["exception_edges"].get(edge, False) or bool(branch.get("throw", False))
                )


def coverage_counts(totals: dict) -> tuple[int, int, int, int]:
    lines_total = sum(len(lines) for lines in totals.values())
    lines_covered = sum(
        entry["count"] > 0 for lines in totals.values() for entry in lines.values()
    )
    branches = [count for lines in totals.values() for entry in lines.values()
                for count in (entry["branches"].values() if isinstance(entry["branches"], dict)
                              else entry["branches"])]
    return lines_covered, lines_total, sum(count > 0 for count in branches), len(branches)


def release_gate_failures(totals: dict, root: Path | None = None) -> list[str]:
    """Strict 100% gate; absence of coverage data must never be treated as PASS."""
    lines_covered, lines_total, branches_covered, branches_total = coverage_counts(totals)
    failures = []
    if not lines_total or lines_covered != lines_total:
        failures.append(f"Lines: {lines_covered}/{lines_total} (requires 100%)")
    if not branches_total or branches_covered != branches_total:
        failures.append(f"Branches: {branches_covered}/{branches_total} (requires 100%)")
    if root is not None:
        for missing in sorted(expected_production_files(root) - totals.keys()):
            failures.append(f"Uninstrumented production file: {missing}")
    return failures


def uncovered_branch_categories(totals: dict) -> tuple[int, int]:
    """Return uncovered gcov exceptional and other edges without excluding either.

    GCC's ``throw`` flag describes the CFG edge; it is not an assertion that
    the edge is unreachable. The release gate continues to count every edge.
    """
    exception_edges = 0
    ordinary_edges = 0
    for lines in totals.values():
        for entry in lines.values():
            branches = entry["branches"]
            items = branches.items() if isinstance(branches, dict) else enumerate(branches)
            flags = entry.get("exception_edges", {})
            for edge, count in items:
                if count != 0:
                    continue
                if isinstance(flags, dict):
                    is_exception = bool(flags.get(edge, False))
                else:
                    is_exception = edge < len(flags) and bool(flags[edge])
                if is_exception:
                    exception_edges += 1
                else:
                    ordinary_edges += 1
    return exception_edges, ordinary_edges


def format_summary(totals: dict, root: Path) -> str:
    lines_covered, lines_total, branches_covered, branches_total = coverage_counts(totals)
    percentage = 100 * lines_covered / lines_total if lines_total else 0.0
    branch_percentage = 100 * branches_covered / branches_total if branches_total else 0.0
    exception_missing, other_missing = uncovered_branch_categories(totals)
    assert exception_missing + other_missing == branches_total - branches_covered
    output = ["SyError project coverage summary (production include/ + src/)",
              f"Lines: {lines_covered}/{lines_total} ({percentage:.2f}%)",
              f"Branches taken: {branches_covered}/{branches_total} ({branch_percentage:.2f}%)",
              f"Uncovered branches: {exception_missing + other_missing} "
              f"(gcov exception edges: {exception_missing}, other: {other_missing})",
              "", "Uncovered lines (file:line - code):"]

    def source_code(path: str, number: int) -> str:
        source = root / path
        try:
            source_lines = source.read_text(encoding="utf-8").splitlines()
        except OSError:
            return "<source unavailable>"
        return source_lines[number - 1].strip() if 1 <= number <= len(source_lines) else "<source unavailable>"

    missing_lines = [(path, number) for path, lines in totals.items()
                     for number, entry in lines.items() if entry["count"] == 0]
    for path, number in sorted(missing_lines):
        output.append(f"{path}:{number} - {source_code(path, number)}")
    if not missing_lines:
        output.append("(none)")

    output.extend(["", "Uncovered branches (file:line - code [branch index]):"])
    missing_branches = []
    for path, lines in totals.items():
        for number, entry in lines.items():
            branches = entry["branches"]
            branch_items = branches.items() if isinstance(branches, dict) else enumerate(branches)
            for edge, count in branch_items:
                if count == 0:
                    missing_branches.append((path, number, edge))
    for path, number, edge in sorted(missing_branches):
        edge_types = totals[path][number].get("exception_edges", {})
        if isinstance(edge, tuple):
            function, index, _src, _dst = edge
            exception = bool(edge_types.get(edge, False))
            # Always identify the exact template instantiation; otherwise two
            # missing branches on the same line cannot be distinguished.
            owner = f" [function {function}]" if function != "<unknown>" else ""
        else:
            index = edge
            exception = index < len(edge_types) and bool(edge_types[index])
            owner = ""
        annotation = " [gcov exception edge]" if exception else ""
        output.append(f"{path}:{number} - {source_code(path, number)} [branch {index}]{annotation}{owner}")
    if not missing_branches:
        output.append("(none)")

    output.extend(["", "Uninstrumented production files:"])
    missing_files = sorted(expected_production_files(root) - totals.keys())
    output.extend(missing_files if missing_files else ["(none)"])
    return "\n".join(output) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--release-gate", action="store_true",
                        help="Fail unless both production line and branch coverage are 100%%")
    args = parser.parse_args()
    root, build = args.root.resolve(), args.build.resolve()
    report_dir = build / "coverage" / "gcov"
    report_dir.mkdir(parents=True, exist_ok=True)
    data_files = sorted(build.rglob("*.gcda"))
    if not data_files:
        print("No gcov .gcda files generated; coverage is unavailable.", file=sys.stderr)
        return 1
    totals = {}
    for data_file in data_files:
        # Isolate each gcov run so generated JSON names cannot overwrite each other.
        result = subprocess.run(["gcov", "--json-format", "--branch-probabilities", "--branch-counts",
                                 "--object-directory", str(data_file.parent), str(data_file)],
                                cwd=report_dir, capture_output=True, text=True)
        if result.returncode:
            print(result.stderr or result.stdout, file=sys.stderr)
            return result.returncode
        reports = list(report_dir.glob("*.gcov.json.gz"))
        if not reports:
            print(f"gcov did not emit JSON for {data_file}", file=sys.stderr)
            return 1
        for report_path in reports:
            with gzip.open(report_path, "rt", encoding="utf-8") as stream:
                accumulate(totals, json.load(stream), root)
            report_path.unlink()
    if not totals:
        print("No instrumented project sources were found in gcov data.", file=sys.stderr)
        return 1
    summary = format_summary(totals, root)
    gate_failures = release_gate_failures(totals, root) if args.release_gate else []
    if args.release_gate:
        summary += "\nCoverage threshold: " + ("FAIL" if gate_failures else "PASS") + " (100% lines AND 100% branches required)\n"
        if gate_failures:
            summary += "\n".join(gate_failures) + "\n"
    (report_dir / "summary.txt").write_text(summary, encoding="utf-8")
    print(summary, end="")
    print(f"Report: {report_dir / 'summary.txt'}")
    return 1 if gate_failures else 0


if __name__ == "__main__":
    sys.exit(main())
