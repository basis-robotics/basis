import os
import subprocess
import sys
import tempfile
import unittest

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GEN_SCRIPT = os.path.join(REPO_ROOT, "python", "unit", "generate_unit.py")


class TestGenerateUnit(unittest.TestCase):
    def _run_gen(self, yaml_filename, yaml_content):
        with tempfile.TemporaryDirectory() as d:
            unit_path = os.path.join(d, yaml_filename)
            with open(unit_path, "w") as f:
                f.write(yaml_content)
            out_dir = os.path.join(d, "out")
            src_dir = os.path.join(d, "src")
            res = subprocess.run(
                [sys.executable, GEN_SCRIPT, unit_path, out_dir, src_dir],
                capture_output=True,
                text=True,
            )
            unit_name = yaml_filename.split(".")[0]
            base_cpp = ""
            base_h = ""
            base_cpp_path = os.path.join(out_dir, "unit", unit_name, "unit_base.cpp")
            base_h_path = os.path.join(out_dir, "unit", unit_name, "unit_base.h")
            if os.path.exists(base_cpp_path):
                with open(base_cpp_path) as f:
                    base_cpp = f.read()
            if os.path.exists(base_h_path):
                with open(base_h_path) as f:
                    base_h = f.read()
            return res, base_cpp, base_h

    def test_missing_cpp_includes(self):
        res, _, _ = self._run_gen(
            "no_includes.unit.yaml",
            """
threading_model: single
handlers:
  Tick:
    sync:
      type: all
      rate: 1
""",
        )
        self.assertEqual(res.returncode, 0, res.stderr)

    def test_runs_once(self):
        res, _, _ = self._run_gen(
            "once.unit.yaml",
            """
threading_model: single
cpp_includes: []
handlers:
  Tick:
    sync:
      type: all
      rate: 1
""",
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertEqual(res.stdout.count("unit_base.h successfully."), 1)

    def test_quotes_in_help(self):
        res, base_cpp, _ = self._run_gen(
            "quoted_help.unit.yaml",
            """
threading_model: single
cpp_includes: []
args:
  foo:
    type: string
    help: say "hello"
handlers:
  Tick:
    sync:
      type: all
      rate: 1
""",
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertNotIn('"say " hello ""', base_cpp)

    def test_hyphenated_unit_name(self):
        res, _, base_h = self._run_gen(
            "my-unit.unit.yaml",
            """
threading_model: single
cpp_includes: []
handlers:
  Tick:
    sync:
      type: all
      rate: 1
""",
        )
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertNotIn("namespace unit::my - unit", base_h)


if __name__ == "__main__":
    unittest.main()
