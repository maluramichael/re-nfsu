"""uv run --no-project python -I tools/test_check.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check


class Steps(unittest.TestCase):
    def test_release_build_runs_before_a_push(self):
        self.assertIn("xp", check.options([]).steps)
        hook = (check.REPO / ".githooks/pre-push").read_text(encoding="utf-8")
        self.assertIn("steps=$steps,xp", hook)
        source = (check.REPO / "tools/check.py").read_text(encoding="utf-8")
        self.assertRegex(source, r'(?m)^STEPS = .*"xp"')  # what the hook looks for

    def test_ci_leaves_the_release_build_to_build_yml(self):
        steps = check.options(["--full"]).steps
        self.assertNotIn("xp", steps)
        self.assertIn("leak", steps)


if __name__ == "__main__":
    unittest.main()
