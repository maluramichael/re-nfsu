"""uv run --no-project python -I tools/test_autopilot.py"""
import importlib.util
import sys
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location("autopilot", Path(__file__).with_name("autopilot.py"))
autopilot = importlib.util.module_from_spec(spec)
spec.loader.exec_module(autopilot)

NONE = "Hilfen: 0 (keine)"
CAR = "Hilfen: 1 (Über-Auto 3.0/2.2)"


class Result(unittest.TestCase):
    def test_passed(self):
        self.assertEqual(autopilot.problems(f"Finale ja, Abspann ja, {NONE}", False, False), [])
        self.assertEqual(autopilot.problems(f"Finale nein, Abspann nein, {NONE}", True, False), [])
        self.assertEqual(autopilot.problems(f"Finale ja, Abspann ja, {CAR}", False, True), [])

    def test_failed(self):
        self.assertEqual(len(autopilot.problems(f"Finale nein, Abspann nein, {NONE}", False, False)), 2)
        self.assertEqual(len(autopilot.problems(f"Finale ja, Abspann ja, {CAR}", False, False)), 1)
        self.assertEqual(len(autopilot.problems("Finale ja, Abspann ja, Hilfen: 2 (Über-Auto 3.0/2.2, Skip)", False, True)), 1)


class Play(unittest.TestCase):
    def run_code(self, code, limit):
        return autopilot.play([sys.executable, "-c", code], Path.cwd(), limit)

    def test_exit_code(self):
        self.assertEqual(self.run_code("raise SystemExit(2)", 60), 2)

    def test_time_limit(self):
        self.assertIsNone(self.run_code("import time; time.sleep(60)", 1))


if __name__ == "__main__":
    unittest.main()
