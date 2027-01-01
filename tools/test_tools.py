"""uv run --no-project python -I tools/test_tools.py      the logic of build, build_setup, check, check_names, check_recomp, check_unused_parameters, gallery_saves, linux_package, machine, progress, sauber, shots and test"""
import contextlib
import importlib.util
import io
import json
import re
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import zipfile
from pathlib import Path
from unittest import mock

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import build_setup
import check
import check_names
import check_recomp
import check_unused_parameters
import compare_renderers
import gallery_saves
import linux_package
import machine
import progress
import sauber
import shots

# Not "import test": the standard library has a package of that name.
spec = importlib.util.spec_from_file_location("runner", TOOLS / "test.py")
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)

RECOMP = b'{"game": "g", "system": "s", "type": "port", "status": "playable"%s}'
SLOT = f"import sys; sys.path.insert(0, {str(TOOLS)!r}); import machine, time\nwith machine.build_slot(): "


class Names(unittest.TestCase):
    def test_namespaces(self):
        text = ("namespace a::b {\nstruct One {\n  struct Inner {\nenum class Two : int {\nclass Forward;\n"
                "namespace c {\nclass Three final : One {\n}  // namespace c\nunion Four {\n}  // namespace a::b\nstruct Five {\n")
        self.assertEqual(check_names.type_names(text), {"a::b::One", "a::b::Two", "a::b::c::Three", "a::b::Four", "Five"})


    def test_graphics_api(self):
        self.assertEqual(check_names.graphics_api("int a;  // IDirect3DDevice9\n/* glClear(1) */ D3DCOLOR_x glow(2);"),
                         ["D3DCOLOR_x"])
        self.assertEqual(check_names.graphics_api('#include "render/gl/gl_api.h"\nIDirect3DDevice9* d; glClear(GL_ZERO);'),
                         ['#include "render/gl/', "GL_ZERO", "IDirect3DDevice9", "glClear"])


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


class UnusedParameters(unittest.TestCase):
    def names(self, code):
        return [name for _, name in check_unused_parameters.check(code)]

    def test_found(self):
        # Each of them compiled with v141 (C4100) and v143 (silent), NFS-6637.
        for code in (
                "template <size_t I = 0>\nstd::optional<M> f(int value) {\n  if constexpr (I == 3) {\n    return {};\n"
                "  } else {\n    if (value != I) return f<I + 1>(value);\n    return value;\n  }\n}",
                "template <class T> int f(T t, int value) { if constexpr (A<T>) { return value + t; } return t; }",
                "auto f = [](auto t, int value) { if constexpr (A<decltype(t)>) return value; else return 0; };"):
            self.assertEqual(self.names(code), ["value"], code)

    def test_nested(self):
        code = ("template <class T> int f(const Car& car, int value = 0) const noexcept { if constexpr (A) { return value; }"
                " else if constexpr (B) { return car.value; } else { return value + car.x; } }")
        self.assertEqual(self.names(code), ["car", "value"])

    def test_good(self):
        for code in (
                "template <class T> int f(int value) { if constexpr (A) { return value; } else { return -value; } }",
                "template <class T> int f(int value) { if constexpr (A) return 1; return value; }",
                "template <class T> int f([[maybe_unused]] int value) { if constexpr (A) return value; return 1; }",
                "template <class T> int f(T value) { if constexpr (A<decltype(value)>) return 1; else return 2; }",
                "template <class T> int f(int, const T&, int /*value*/) { if constexpr (A) return 1; return 2; }",
                "struct S { template <class T> S(int value) : a_(value), b_{1} { if constexpr (A) { b_ = 2; } } };",
                "int f(int value) { return 1; }"):  # that one is for the compilers
            self.assertEqual(self.names(code), [], code)


class Renderers(unittest.TestCase):
    def test_limits(self):
        text = "# name | far | mean | arguments\nmenu |  0.00 |  0.00 | -mode menu -shot-at 4\nrace |  0.10 |  1.00 | -mode race\n"
        changed = compare_renderers.with_limits(text, {"menu": (0.06, 0.58)})
        self.assertEqual(compare_renderers.read_scenes(changed),
                         {"menu": (0.06, 0.58, ["-mode", "menu", "-shot-at", "4"]), "race": (0.1, 1.0, ["-mode", "race"])})
        self.assertTrue(changed.startswith("# name | far | mean | arguments\n"))


class Gallery(unittest.TestCase):
    LIST = "menu | Menu | -mode menu\nmap | Map | -mode menu -career nobody.txt -keys up\n"

    def test_a_missing_save_stops_before_the_first_picture(self):
        with tempfile.TemporaryDirectory() as folder:
            saves = Path(folder)
            with mock.patch.object(shots, "SAVES", saves):
                scenes = shots.read_list(self.LIST)
                self.assertIn(str(saves / "nobody.txt"), "".join(shots.missing_saves(scenes)))
                with mock.patch.dict(sys.modules, {"PIL": mock.Mock()}), mock.patch.object(shots.subprocess, "run") as run:
                    with self.assertRaisesRegex(SystemExit, "nobody.txt"):
                        shots.take(scenes, None)
                    run.assert_not_called()
                self.assertEqual(shots.missing_saves(scenes[:1]), [])  # --only menu
                (saves / "nobody.txt").touch()
                self.assertEqual(shots.missing_saves(scenes), [])

    def test_check_names_a_save_that_no_script_writes(self):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(shots.check(shots.read_list(self.LIST)), 1)
        self.assertIn("map: tools/gallery_saves.py does not write nobody.txt", out.getvalue())

    def test_the_game_gets_the_whole_path_of_a_save(self):
        self.assertEqual(shots.with_save_paths(["-mode", "menu", "-career", "a.txt", "-keys", "up"]),
                         ["-mode", "menu", "-career", str(shots.SAVES / "a.txt"), "-keys", "up"])

    def test_saves_fit_the_engine(self):
        engine = (machine.REPO / "engine/game/career.cpp").read_text(encoding="utf-8")
        self.assertEqual(re.search(r"kVersion = (\d+);", engine)[1], str(gallery_saves.VERSION))
        # An empty career as the game wrote it, with its sum.
        empty = ("nfsu-career 1\ncash 0\nearned 0\nspent 0\ncar -\ndifficulty 1\nbought 000000000\n"
                 "levels 00000000000\nstatus 5" + "0" * 255 + "\n")
        self.assertEqual(gallery_saves.checksum(empty), 0x82491a11)
        status = re.search(r"^status (.*)$", gallery_saves.career(last_won=11), re.M)[1]
        self.assertEqual(status, "2" * 12 + "0" * 244)

    def test_every_write_starts_anew(self):
        with tempfile.TemporaryDirectory() as folder:
            for name in gallery_saves.FILES:
                gallery_saves.write(name, Path(folder))
            changed, extra = Path(folder, "gallery-career.txt"), Path(folder, "gallery-profiles/profile-New.txt")
            before = changed.read_bytes()
            changed.write_text("changed by the game")
            extra.touch()
            for name in gallery_saves.FILES:
                gallery_saves.write(name, Path(folder))
            self.assertEqual(changed.read_bytes(), before)
            self.assertFalse(extra.exists())


class Progress(unittest.TestCase):
    def record(self, cases):
        with tempfile.TemporaryDirectory() as folder:
            results = Path(folder, "test-results.json")
            results.write_text(json.dumps({"failures": 0, "cases": dict.fromkeys(cases, True), "skipped": []}))
            with mock.patch.object(progress, "TEST_RESULTS", results), contextlib.redirect_stdout(io.StringIO()) as out:
                return progress.record([], []), out.getvalue()

    def test_a_run_from_before_a_rebase_is_not_taken(self):
        required = progress.required_cases()
        self.assertNotIn("display_borders", required)  # test_display.cpp is left out off Windows
        got, _ = self.record(required)
        self.assertLessEqual(required, set(got[0]["cases"]))
        got, reason = self.record(required | {"case_removed_since"})
        self.assertIsNone(got)
        self.assertIn("has 1 cases that tests/ no longer has (case_removed_since)", reason)
        missing = min(required)
        got, reason = self.record(required - {missing})
        self.assertIsNone(got)
        self.assertIn(f"lacks 1 cases of tests/ ({missing})", reason)


class LinuxPackage(unittest.TestCase):
    def test_reads_libraries_and_newest_glibc(self):
        dump = """  NEEDED               libm.so.6
  NEEDED               libc.so.6
  required from libc.so.6:
    0x06969187 0x00 04 GLIBC_2.27
    0x09691972 0x00 05 GLIBC_2.2.5
    0x0963cf85 0x00 06 GLIBC_PRIVATE
"""
        self.assertEqual(linux_package.needs(dump), (["libm.so.6", "libc.so.6"], (2, 27)))

    def started(self, log, game_exit, picture, with_data):
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            (folder / linux_package.FOLDER).mkdir()
            (folder / linux_package.FOLDER / "nfsu.log").write_text(log, encoding="utf-8")
            (folder / "launcher.exit").write_text("0\n", encoding="utf-8")
            (folder / "launcher.png").touch()
            (folder / "game.exit").write_text(game_exit, encoding="utf-8")
            if picture:
                (folder / "game.bmp").touch()
            return linux_package.try_problems(folder, with_data)

    def test_judges_the_start_by_log_exit_code_and_picture(self):
        missing = "Renderer: opengl, look: original\nFehler: /game/Global\\GLOBALA.BUN"
        self.assertEqual(self.started(missing, "1", False, False), [])
        self.assertEqual(len(self.started("SDL video: no display", "1", False, False)), 2)
        self.assertEqual(self.started("Renderer: opengl", "0", True, True), [])
        self.assertEqual(self.started("Renderer: opengl", "139", False, True), ["the game drew no race"])


class PortableZip(unittest.TestCase):
    def test_holds_the_files_of_the_setup_and_repeats_byte_for_byte(self):
        with tempfile.TemporaryDirectory() as name:
            repo = Path(name)
            with self.assertRaisesRegex(SystemExit, "nfsu.exe"):
                build_setup.portable("1.0.0", repo)
            for source, _ in build_setup.PORTABLE:
                (repo / source).parent.mkdir(parents=True, exist_ok=True)
                (repo / source).write_text(source)
            archive = build_setup.portable("1.0.0", repo)
            first = archive.read_bytes()
            with mock.patch("time.time", return_value=time.time() + 5000):
                self.assertEqual(build_setup.portable("1.0.0", repo).read_bytes(), first)
            with zipfile.ZipFile(archive) as zipped:
                self.assertEqual(zipped.namelist(), ["re-nfsu/" + n for n in (
                    "nfsu.exe", "re-nfsu-launcher.exe", "LICENSE.txt", "NOTICE.txt", "THIRD_PARTY.txt",
                    "README.txt")])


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
        self.assertEqual(check.options([]).steps, ["format", "tidy", "xp", "asan", "affected", "linux"])
        self.assertEqual(check.options(["--full"]).steps, ["format", "tidy", "asan", "affected", "leak", "linux"])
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


class Tests(unittest.TestCase):
    # The two network cases only pass while the other one runs too.
    PROGRAM = """#!{python}
import pathlib, sys, time
CASES = dict(good=0, bad=1, crash=9, net_a=0, net_b=0)
if sys.argv[1] == "--list":
    print("\\n".join(CASES))
    raise SystemExit
name = sys.argv[2][1:]
print("==", name)
if name == "bad":
    print("FAIL two is three")
if name in ("net_a", "net_b"):
    folder = pathlib.Path(sys.argv[1])
    (folder / name).touch()
    end = time.monotonic() + 20
    while not all((folder / n).exists() for n in ("net_a", "net_b")):
        if time.monotonic() > end:
            raise SystemExit("the other network case does not run")
        time.sleep(0.01)
if name != "crash":
    print("     Fortschritt", name + ": 1 von 2")
    print("BESTANDEN" if name != "bad" else "FEHLGESCHLAGEN", f"({{CASES[name]}} Fehler, 0 übersprungen)", flush=True)
raise SystemExit(CASES[name])
"""

    def test_what_a_case_said(self):
        end = "BESTANDEN (0 Fehler, %d übersprungen)\n"
        for output, code, failures, skipped in (
                ("== a\n" + end % 0, 0, 0, False),
                ("== a (übersprungen, braucht Spieldaten)\n" + end % 1, 0, 0, True),
                ("== a\n     a skipped, no graphics device (x)\n" + end % 0, 0, 0, True),
                ("== a\nFAIL x\nFAIL y\nFEHLGESCHLAGEN (2 Fehler, 0 übersprungen)\n", 1, 2, False),
                ("== a\n" + end % 0, 139, 1, False),  # crashed while it ended
                ("== a\n", 0, 1, False)):  # no verdict
            case = runner.read_case("a", code, output)
            self.assertEqual((case["failures"], case["skipped"]), (failures, skipped), output)

    def test_order(self):
        self.assertEqual(runner.longest_first(["new", "short", "career_all_stages_drive_1", "long"], {"short": 1, "long": 9}),
                         ["career_all_stages_drive_1", "long", "short", "new"])

    def test_quick_workers_take_the_short_cases_first(self):
        times = {"long": 90, "middle": 5, "short": 0.5, "shorter": 0.1}
        run = runner.Runner(Path("x"), Path("y"), ["short", "long", "new", "middle", "shorter"], times, show_all=False)
        self.assertEqual([run.take(quick=True), run.take(quick=False), run.take(quick=True), run.take(quick=True)],
                         ["new", "long", "shorter", "short"])
        self.assertEqual([run.take(quick=True), run.take(quick=True)], ["middle", None])

    def test_a_quarter_of_the_workers_is_quick(self):
        quick = []
        with mock.patch.object(runner, "copy_programs"), \
                mock.patch.object(runner.Runner, "work", lambda _, worker, is_quick: quick.append(is_quick)):
            runner.Runner(Path("x"), Path("y"), [], {}, show_all=False).run(8)
        self.assertEqual(sorted(quick), [False] * 6 + [True] * 2)

    @unittest.skipIf(machine.WINDOWS, "the stand-in for the test program is a script")
    def test_a_failed_case_ends_the_run_with_1_and_shows_its_output(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)
            exe = repo / "build/nfsu_test"
            exe.parent.mkdir()
            exe.write_text(self.PROGRAM.format(python=sys.executable), encoding="utf-8")
            exe.chmod(0o755)
            results = repo / "bin/test-results.json"
            with mock.patch.multiple(runner, REPO=repo, RESULTS=results, TIMES=repo / "times.json"), \
                    mock.patch("os.nice"), contextlib.redirect_stdout(io.StringIO()) as out:
                (repo / ".local").mkdir()
                code = runner.main(["--exe", str(exe), "--game", folder, "-j", "2"])
                self.assertEqual(runner.main(["=good", "--exe", str(exe), "--game", folder]), 0)
            self.assertEqual(code, 1)
            self.assertIn("FAIL two is three", out.getvalue())
            self.assertIn("FAIL crash: exit code 9", out.getvalue())
            got = json.loads(results.read_text(encoding="utf-8"))
            self.assertEqual(list(got["cases"].items()),
                             [("good", True), ("bad", False), ("crash", False), ("net_a", True), ("net_b", True)])
            self.assertEqual((got["failures"], got["skipped"], got["progress"]["good"]), (2, [], [1, 2]))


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
