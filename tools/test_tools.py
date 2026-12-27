"""uv run --no-project python -I tools/test_tools.py      the logic of build, check, check_names, check_recomp, machine and sauber"""
import contextlib
import io
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import check
import check_names
import check_recomp
import machine
import sauber

RECOMP = b'{"game": "g", "system": "s", "type": "port", "status": "playable"%s}'
SLOT = f"import sys; sys.path.insert(0, {str(TOOLS)!r}); import machine, time\nwith machine.build_slot(): "


class Names(unittest.TestCase):
    def test_namespaces(self):
        text = ("namespace a::b {\nstruct One {\n  struct Inner {\nenum class Two : int {\nclass Forward;\n"
                "namespace c {\nclass Three final : One {\n}  // namespace c\nunion Four {\n}  // namespace a::b\nstruct Five {\n")
        self.assertEqual(check_names.type_names(text), {"a::b::One", "a::b::Two", "a::b::c::Three", "a::b::Four", "Five"})


class Sauber(unittest.TestCase):
    def test_files_finds_duplicates_in_other_files(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)
            block = "".join(f"int value_{i} = compute_{i}(first, second);\n" for i in range(12))
            for name, text in {"tools/check.py": 'FOLDERS = "engine"\nEXTENSIONS = "cpp"\n', "engine/core/a.cpp": block,
                               "engine/core/b.cpp": block, "engine/core/c.cpp": "int other;\n"}.items():
                (repo / name).parent.mkdir(parents=True, exist_ok=True)
                (repo / name).write_text(text, encoding="utf-8")
            subprocess.run(["git", "init", "-q", folder], check=True)
            subprocess.run(["git", "-C", folder, "add", "."], check=True, capture_output=True)
            for name, expected in (("a", True), ("b", True), ("c", False)):
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    sauber.main(["--repo", folder, "--only", "text", "--files", f"engine/core/{name}.cpp"])
                self.assertEqual("[sauber-doppelt]" in out.getvalue(), expected, name)


class Recomp(unittest.TestCase):
    def test_good(self):
        self.assertEqual(check_recomp.problems(RECOMP % b""), [])
        self.assertEqual(check_recomp.problems(b'{"moved": "https://example.com"}'), [])

    def test_bad(self):
        for extra in (b', "version": 1', b', "notes": "needs the ISO"', b', "notes": "<name>"', b', "wikidata": "123"',
                      b', "maintainers": [{"name": "n", "url": "u"}]', b', "original": {"sha1": "12"}',
                      b', "approach": "%s"' % (b"x" * 201), b', "notes": "' + b"x" * 500 + b'", "x-a": "' + b"x" * 8000 + b'"'):
            self.assertEqual(len(check_recomp.problems(RECOMP % extra)), 1, extra[:60])
        self.assertEqual(len(check_recomp.problems(b'{"type": ["port", "clone"], "status": "done"}')), 4)
        self.assertEqual(len(check_recomp.problems(b"{")), 1)


class Check(unittest.TestCase):
    def test_steps(self):
        self.assertEqual(check.options([]).steps, ["format", "tidy", "asan", "linux"])
        self.assertEqual(check.options(["--full"]).steps, ["format", "tidy", "asan", "leak", "linux"])
        self.assertEqual(check.options(["--only", "format,tidy"]).steps, ["format", "tidy"])
        self.assertEqual(check.options(["--fix"]).steps, ["format"])

    def test_leaks(self):
        self.assertEqual(check.leak_problem("x\nleaks: 0 bytes in 900 measurements\n"), "")
        self.assertIn("nothing", check.leak_problem("x\n"))
        self.assertIn("nothing", check.leak_problem("leaks: 0 bytes in 0 measurements"))
        self.assertIn("12 bytes", check.leak_problem("leaks: 0 bytes in 5 measurements\nleaks: 12 bytes in 5 measurements"))

    def test_anvil_tag(self):
        text = "FetchContent_Declare(anvil\n  GIT_REPOSITORY https://example.com/anvil.git\n  GIT_TAG %s)"
        self.assertEqual(check.anvil_problem(text % "v1.2.3"), "")
        self.assertIn("master", check.anvil_problem(text % "master"))
        self.assertIn("missing", check.anvil_problem(""))


class Run(unittest.TestCase):
    def test_failure_ends_the_tool(self):
        machine.run(sys.executable, "-c", "")
        with self.assertRaisesRegex(SystemExit, "exit 3"):
            machine.run(sys.executable, "-c", "raise SystemExit(3)")


@unittest.skipUnless(machine.WINDOWS, "the slots are Windows mutexes")
class Slots(unittest.TestCase):
    # Own names, so that real builds on this machine neither wait nor disturb.
    def holder(self, body):
        code = SLOT.replace("import machine, time", "import machine, time; machine.SLOTS = 'nfsu-test-slot-'") + body
        return subprocess.Popen([sys.executable, "-c", code], stdout=subprocess.PIPE)

    def setUp(self):
        self.old, machine.SLOTS = machine.SLOTS, "nfsu-test-slot-"

    def tearDown(self):
        machine.SLOTS = self.old

    def test_third_waits_and_a_killed_one_gives_back(self):
        holders = [self.holder("print('in', flush=True); time.sleep(60)") for _ in range(2)]
        try:
            for holder in holders:
                holder.stdout.readline()
            threading.Timer(2, holders[0].kill).start()
            begin = time.monotonic()
            with machine.build_slot():
                self.assertGreater(time.monotonic() - begin, 1)
        finally:
            for holder in holders:
                holder.kill()
                holder.communicate()


if __name__ == "__main__":
    unittest.main()
