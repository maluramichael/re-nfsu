"""uv run --no-project python -I tools/test_check.py"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check
import machine
import sauber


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


class Changed(unittest.TestCase):
    def test_a_rebased_card_branch_has_only_its_own_file_changed(self):
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)

            def git(*arguments):
                subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *arguments], cwd=repo, check=True,
                               capture_output=True)

            def commit(file):
                (repo / file).write_text(file, encoding="utf-8")
                git("add", ".")
                git("commit", "-qm", file)

            git("init", "-q", "-b", "karte/1")
            commit("start.cpp")
            git("update-ref", "refs/remotes/origin/karte/1", "HEAD")  # pushed, then master moves on
            git("config", "remote.origin.url", "unused")
            git("config", "remote.origin.fetch", "+refs/heads/*:refs/remotes/origin/*")
            git("config", "branch.karte/1.remote", "origin")
            git("config", "branch.karte/1.merge", "refs/heads/karte/1")
            commit("from_master.cpp")
            git("update-ref", "refs/remotes/origin/master", "HEAD")
            commit("own.cpp")
            git("rev-parse", "@{push}")
            checker = check.Check.__new__(check.Check)  # without Visual Studio
            checker.o = check.options([])
            checker.sources = ["start.cpp", "from_master.cpp", "own.cpp"]
            with mock.patch.object(machine, "REPO", repo), mock.patch.object(check, "REPO", repo):
                self.assertEqual(["own.cpp"], checker.changed())
            self.assertEqual({"own.cpp"}, sauber.changed_files(repo, ""))


if __name__ == "__main__":
    unittest.main()
