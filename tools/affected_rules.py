"""Table and settings of tools/affected.py for re-nfsu. The engine is a copy of re-playbook templates/tools/affected.py;
this file is the project's own. The links of RULES come from searching the tests for the paths they open."""
import importlib
import re
import sys
from pathlib import Path

EVERYTHING = "*"
_ROOT = Path(__file__).resolve().parent.parent

SOURCES = r"(engine|app|launcher|setup|winui|validate|lobby_server|tests)/.+\.(cpp|h|mm)$"  # the C++ read for the graph
INCLUDE_DIRS = ("engine", "launcher", "")  # after the folder of the including file (CMake include directories)
TESTS = r"tests/test_[^/]+\.cpp$"  # the test sources; the other files in tests/ are helpers that implement headers
CASE = r"^(?:NFSU_TEST|NFSU_TEST_DATA)\((\w+)\)"  # tests/check.h
# Tests that start a program (NFSU_APP_EXE, NFSU_NET_PEER_EXE, NFSU_SETUP_EXE, nfsu_validate.exe) need all its code.
STARTS = {
    r"tests/test_(teleport_keys|split_screen|\w+_posix)\.cpp$": ("app/main.cpp",),
    r"tests/test_installer\.cpp$": ("setup/setup.cpp", "app/main.cpp", "launcher/main.cpp"),
    r"tests/test_game_session\.cpp$": ("tests/net_peer/main.cpp",),
    r"tests/test_validate_scenarios\.cpp$": ("validate/main.cpp",),
}
SMOKE = ()  # every case without game data runs anyway, in one process

# The normal build of the project, so --run finds what the work before it has built.
PROGRAM = {"win32": ".local/bin/nfsu_test.exe", "darwin": ".local/build-mac/tests/nfsu_test",
           "linux": ".local/build-linux/tests/nfsu_test"}
BUILD = {"win32": [["uv", "run", "--no-project", "python", "-I", "tools/build.py", "--no-test"]],
         "darwin": [["sh", "tools/build-mac.sh"]], "linux": [["sh", "tools/build-linux.sh"]]}
# --record, Windows only: a Release build of its own with a linker map, which tells what each case ran. nfsu_validate is
# no dependency of the test program, but test_validate_scenarios.cpp starts it from the folder of the test program.
RECORD_DIR = ".local/build-record"
RECORD_PROGRAM = f"{RECORD_DIR}/bin/Release/nfsu_test.exe"
RECORD_BUILD = [["cmake", "-S", ".", "-B", RECORD_DIR, "-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp",
                 "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=/INCREMENTAL:NO /MAP /OPT:REF /OPT:NOICF",
                 f"-DCMAKE_RUNTIME_OUTPUT_DIRECTORY={_ROOT.as_posix()}/{RECORD_DIR}/bin"],
                ["cmake", "--build", RECORD_DIR, "--config", "Release", "--target", "nfsu_test", "nfsu_validate", "--",
                 "/nologo", "/v:minimal", "/m:4", "/p:XPDeprecationWarning=false"]]
CACHE = {"win32": ".local/build/CMakeCache.txt", "darwin": ".local/build-mac/CMakeCache.txt",
         "linux": ".local/build-linux/CMakeCache.txt"}
GAME = ".local/game"  # in the main work tree, read only
GAME_FILE = "Global/GlobalB.lzc"  # tests/CMakeLists.txt re_test_main
ENV = {"NFSU_BACKGROUND": "1", "SDL_AUDIODRIVER": "dummy"}
CASE_TIMEOUT_S = 3600

_PICTURE = r"\.(?i:png|jpg|jpeg|bmp|gif|ico|icns|tga|dds|webp|svg|tif)$"  # is_picture() in tests/test_reports.cpp


def _ran(sources: list[str]):
    """The cases that the record says ran one of `sources`, and the test sources among them; all without a record."""
    engine = sys.modules.get("affected") or importlib.import_module("affected")
    record = engine.nearest_record()
    if record is None:
        return EVERYTHING
    wanted = set(sources)
    cases = sorted(case for case, ran in record.cases.items() if ran & wanted)
    return (*sorted(s for s in wanted if re.match(TESTS, s)), *(f"^{case}$" for case in cases))


def _shader_users(root: Path, match: re.Match):
    """A shader becomes the generated header shaders/<name>_<stage>.h (engine/CMakeLists.txt): the cases that ran a
    source including it. A .hlsli is included by the shaders, so it counts for all of them."""
    header = f"shaders/{match['name']}_{match['stage']}.h" if match["name"] else "shaders/"
    users = []
    for folder in ("engine", "app", "tests", "validate"):
        for path in (root / folder).rglob("*.cpp"):
            text = path.read_text(encoding="utf-8", errors="replace")
            if re.search(rf'^\s*#\s*include\s*"{re.escape(header)}', text, re.M):
                users.append(path.relative_to(root).as_posix())
    return _ran(users)


# (pattern at the start of the path, tests, reason); the first match wins. Tests: EVERYTHING, or a tuple of test
# sources and patterns of case names, or a function (root, match) giving one. A C++ source also selects by the record
# or the include graph. Not here on purpose: report_no_original_content reads every source of engine, app, launcher and
# setup as text, sim_math_used_by_the_simulation those of engine/game, physics and autopilot. Both need no game data,
# so every --run runs them, and a rule for C++ sources would also select by the include graph for the files this
# platform does not build.
RULES = (
    (r"(.*/)?CMakeLists\.txt$|cmake/|\.gitattributes$|tools/embed-shader\.cmake$", EVERYTHING, "build system"),
    (r"tools/(affected|affected_rules|build|machine|check_names)\.py$|tools/build-(mac|linux)\.sh$", EVERYTHING,
     "builds or runs the tests"),
    (r"shaders/(gl/)?(?P<name>\w+)\.(?P<stage>vs|ps)\.(hlsl|glsl)$|shaders/\w+\.hlsli$", _shader_users,
     "shader, compiled into a header that the renderer includes"),
    (r"app/options\.cpp$", ("^launcher_covers_every_switch_and_ini_key$",), "read as text by tests/test_launcher.cpp"),
    (r"tests/data/", ("tests/test_movie.cpp",), "reference sums read by the movie tests"),
    (r"validate/scenarios/", ("tests/test_validate_scenarios.cpp",), "scenario read by nfsu_validate in the test"),
    (r"launcher/art/|docs/images/icon[.]png$", ("tests/test_launcher.cpp", "^report_no_original_content$"),
     "picture built into the launcher (anvil_embed)"),
    (r"LICENSE$|NOTICE$|THIRD_PARTY\.md$", ("^installer_silent_install_and_uninstall$", "^report_no_original_content$"),
     "packed into the setup, NOTICE also lists the pictures"),
    (r"README\.md$", ("^report_readme$",), "read as text by tests/test_reports.cpp"),
    (r"(app|launcher|setup)/.*\.(rc|ico)$|winui/dialog\.manifest$", ("^installer_silent_install_and_uninstall$",
                                                                     "^report_no_original_content$"),
     "resources of the Windows programs, the setup carries them"),
    (r"(docs/images/|\.)", (), "documentation, gallery and settings of the checks"),
    (rf"[^.].*{_PICTURE}", ("^report_no_original_content$",), "a picture outside docs/images must be listed in NOTICE"),
    (r"(docs|progress)/|(.*/)?[^/]+\.md$|\.githooks/|\.github/|tests/\.clang-tidy$|tests/lsan\.supp$", (),
     "documentation and settings of the checks"),
    (r"tools/", (), "tool, its own tests are tools/test_*.py"),
    (r"lobby_server/", (), "the lobby server container, no case starts it (tests/test_lobby.cpp tests engine/net)"),
    (r"app/macos/", (), "the macOS bundle, no case reads it"),
)
