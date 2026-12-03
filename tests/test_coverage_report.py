"""Regression checks for project-wide gcov JSON aggregation."""
import sys
import contextlib
import gzip
import io
import json
from unittest import mock
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from coverage_report import accumulate, format_summary, release_gate_failures, main


class CoverageReportTests(unittest.TestCase):
    def test_merges_sources_and_duplicate_instrumentation_and_lists_missing_code(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "include" / "syerror").mkdir(parents=True)
            (root / "src").mkdir()
            (root / "tests").mkdir()
            (root / "include" / "syerror" / "api.hpp").write_text("int a;\nint b;\n")
            (root / "src" / "logic.cpp").write_text("int c;\n")
            (root / "tests" / "test.cpp").write_text("int ignored;\n")
            totals = {}
            accumulate(totals, {"files": [
                {"file": str(root / "include" / "syerror" / "api.hpp"), "lines": [
                    {"line_number": 1, "count": 0}, {"line_number": 2, "count": 0}]},
                {"file": str(root / "src" / "logic.cpp"), "lines": [{"line_number": 1, "count": 0}]},
                {"file": str(root / "tests" / "test.cpp"), "lines": [{"line_number": 1, "count": 5}]},
            ]}, root)
            accumulate(totals, {"files": [{"file": str(root / "include" / "syerror" / "api.hpp"),
                                            "lines": [{"line_number": 1, "count": 4}]}]}, root)
            summary = format_summary(totals, root)
            self.assertIn("Lines: 1/3 (33.33%)", summary)
            self.assertIn("include/syerror/api.hpp:2 - int b;", summary)
            self.assertIn("src/logic.cpp:1 - int c;", summary)
            self.assertNotIn("api.hpp:1 -", summary)
            self.assertNotIn("ignored", summary)
            self.assertLess(summary.index("include/syerror/api.hpp:2"), summary.index("src/logic.cpp:1"))


    def test_gcov_exception_edges_remain_counted_and_are_labeled(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "src").mkdir()
            (root / "src/logic.cpp").write_text("do_work();\n")
            totals = {}
            accumulate(totals, {"files": [{"file": str(root / "src/logic.cpp"),
                            "lines": [{"line_number": 1, "count": 1, "branches": [
                                {"count": 0, "throw": True},
                                {"count": 1, "throw": False}]}]}]}, root)
            summary = format_summary(totals, root)
            self.assertIn("src/logic.cpp:1 - do_work(); [branch 0] [gcov exception edge]", summary)
            self.assertIn("Branches taken: 1/2 (50.00%)", summary)
            self.assertIn("Uncovered branches: 1 (gcov exception edges: 1, other: 0)", summary)
            self.assertTrue(release_gate_failures(totals))

    def test_distinct_template_instances_cannot_hide_each_others_missing_branches(self):
        # GCC reports more than one function instantiation at the same header line.
        # Their branch indexes are local to the individual functions.
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "include/syerror").mkdir(parents=True)
            (root / "include/syerror/api.hpp").write_text("return dispatch();\n")
            totals = {}
            accumulate(totals, {"files": [{"file": str(root / "include/syerror/api.hpp"),
                "lines": [
                    {"line_number": 1, "function_name": "dispatch<int>", "count": 1,
                     "branches": [{"count": 1, "source_block_id": 2, "destination_block_id": 3},
                                  {"count": 0, "source_block_id": 2, "destination_block_id": 4}]},
                    {"line_number": 1, "function_name": "dispatch<double>", "count": 1,
                     "branches": [{"count": 0, "source_block_id": 2, "destination_block_id": 3},
                                  {"count": 1, "source_block_id": 2, "destination_block_id": 4}]},
                ]}]}, root)
            summary = format_summary(totals, root)
            self.assertIn("Branches taken: 2/4 (50.00%)", summary)
            self.assertIn("Uncovered branches: 2 (gcov exception edges: 0, other: 2)", summary)
            self.assertTrue(release_gate_failures(totals))

    def test_repeated_gcov_reports_of_one_function_merge_identical_edges(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "src").mkdir()
            (root / "src/logic.cpp").write_text("if (flag) action();\n")
            totals = {}
            def report(counts):
                return {"files": [{"file": str(root / "src/logic.cpp"), "lines": [
                    {"line_number": 1, "function_name": "same_function", "count": 1,
                     "branches": [
                       {"count": counts[0], "source_block_id": 7, "destination_block_id": 8},
                       {"count": counts[1], "source_block_id": 7, "destination_block_id": 9},
                    ]}
                ]}]}
            accumulate(totals, report((1, 0)), root)
            accumulate(totals, report((0, 1)), root)
            self.assertIn("Branches taken: 2/2 (100.00%)", format_summary(totals, root))
            self.assertFalse(release_gate_failures(totals))

    def test_release_gate_requires_every_executable_line_and_branch(self):
        totals = {"include/syerror/api.hpp": {
            1: {"count": 1, "branches": [3, 0]},
            2: {"count": 0, "branches": []},
        }}
        errors = release_gate_failures(totals)
        self.assertEqual(len(errors), 2)
        self.assertIn("Lines: 1/2", errors[0])
        self.assertIn("Branches: 1/2", errors[1])

    def test_release_gate_accepts_exactly_full_line_and_branch_coverage(self):
        totals = {"include/syerror/api.hpp": {
            1: {"count": 1, "branches": [1, 2]},
            2: {"count": 2, "branches": []},
        }}
        self.assertEqual(release_gate_failures(totals), [])

    def test_release_gate_rejects_an_uninstrumented_production_file(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "src").mkdir()
            (root / "src/covered.cpp").write_text("int covered() { return 1; }\n")
            (root / "src/unseen.cpp").write_text("int unseen() { return 2; }\n")
            totals = {"src/covered.cpp": {1: {"count": 1, "branches": [2, 1]}}}
            errors = release_gate_failures(totals, root)
            self.assertTrue(any("src/unseen.cpp" in message for message in errors))
            self.assertIn("src/unseen.cpp", format_summary(totals, root))

    def test_release_gate_fails_closed_when_instrumentation_is_missing(self):
        self.assertTrue(release_gate_failures({}))
        self.assertTrue(release_gate_failures({"src/logic.cpp": {
            2: {"count": 3, "branches": []}}}))

    def test_summary_lists_missing_branches_with_source_and_index(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "src").mkdir()
            (root / "src/logic.cpp").write_text("if (test) run();\n")
            totals = {"src/logic.cpp": {1: {"count": 1, "branches": [9, 0]}}}
            summary = format_summary(totals, root)
            self.assertIn("Uncovered lines (file:line - code):\n(none)", summary)
            self.assertIn("Uncovered branches", summary)
            self.assertIn("src/logic.cpp:1 - if (test) run(); [branch 1]", summary)

    def test_cli_release_gate_fails_even_when_all_lines_are_covered(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "include/syerror").mkdir(parents=True)
            (root / "include/syerror/api.hpp").write_text("if (condition) use();\n")
            build = root / "build"
            build.mkdir()
            (build / "test.gcda").touch()
            report = {"files": [{"file": str(root / "include/syerror/api.hpp"),
                                 "lines": [{"line_number": 1, "count": 1,
                                            "branches": [{"count": 2}, {"count": 0}]}]}]}

            def fake_gcov(command, cwd, capture_output, text):
                with gzip.open(Path(cwd) / "test.gcov.json.gz", "wt") as output:
                    json.dump(report, output)
                return mock.Mock(returncode=0)

            args = ["coverage_report.py", "--root", str(root), "--build", str(build), "--release-gate"]
            with mock.patch.object(sys, "argv", args), \
                    mock.patch("coverage_report.subprocess.run", side_effect=fake_gcov), \
                    contextlib.redirect_stdout(io.StringIO()) as output:
                status = main()
            self.assertNotEqual(status, 0)
            self.assertIn("Coverage threshold: FAIL", output.getvalue())
            self.assertIn("Uncovered branches", (build / "coverage/gcov/summary.txt").read_text())


    def test_cli_release_gate_passes_only_with_real_full_coverage_data(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "src").mkdir()
            (root / "src/logic.cpp").write_text("if (condition) use();\n")
            build = root / "build"
            build.mkdir()
            (build / "test.gcda").touch()
            report = {"files": [{"file": str(root / "src/logic.cpp"),
                                 "lines": [{"line_number": 1, "count": 1,
                                            "branches": [{"count": 1}, {"count": 2}]}]}]}

            def fake_gcov(command, cwd, capture_output, text):
                with gzip.open(Path(cwd) / "test.gcov.json.gz", "wt") as output:
                    json.dump(report, output)
                return mock.Mock(returncode=0)

            args = ["coverage_report.py", "--root", str(root), "--build", str(build), "--release-gate"]
            with mock.patch.object(sys, "argv", args), \
                    mock.patch("coverage_report.subprocess.run", side_effect=fake_gcov), \
                    contextlib.redirect_stdout(io.StringIO()) as output:
                status = main()
            self.assertEqual(status, 0)
            self.assertIn("Coverage threshold: PASS", output.getvalue())
            self.assertIn("Branches taken: 2/2 (100.00%)", output.getvalue())

    def test_diagnostic_report_does_not_replace_release_gate(self):
        # Daily TDD diagnostics remain available, but only --release-gate enforces.
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "src").mkdir()
            (root / "src/logic.cpp").write_text("if (condition) use();\n")
            build = root / "build"
            build.mkdir()
            (build / "test.gcda").touch()
            report = {"files": [{"file": str(root / "src/logic.cpp"),
                                 "lines": [{"line_number": 1, "count": 1,
                                            "branches": [{"count": 1}, {"count": 0}]}]}]}

            def fake_gcov(command, cwd, capture_output, text):
                with gzip.open(Path(cwd) / "test.gcov.json.gz", "wt") as output:
                    json.dump(report, output)
                return mock.Mock(returncode=0)

            args = ["coverage_report.py", "--root", str(root), "--build", str(build)]
            with mock.patch.object(sys, "argv", args), \
                    mock.patch("coverage_report.subprocess.run", side_effect=fake_gcov), \
                    contextlib.redirect_stdout(io.StringIO()) as output:
                status = main()
            self.assertEqual(status, 0)
            self.assertIn("Branches taken: 1/2 (50.00%)", output.getvalue())
            self.assertNotIn("Coverage threshold: PASS", output.getvalue())


if __name__ == "__main__":
    unittest.main()
