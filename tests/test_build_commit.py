"""Checks of the build identity rules (tools/build_commit.py).

Each check makes a small git repository in a temporary folder.
Run: python3 tests/test_build_commit.py
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import build_commit as bc  # noqa: E402


def git(folder, *args):
    """Run git in `folder` and fail the test when it fails."""
    subprocess.run(
        ["git", "-c", "user.name=test", "-c", "user.email=test@example.com",
         *args],
        cwd=folder, check=True, capture_output=True,
    )


def make_repo(folder):
    """A repository with one committed file and .pio/ ignored; its commit."""
    git(folder, "init", "-q")
    (Path(folder) / ".gitignore").write_text(".pio/\n")
    (Path(folder) / "main.cpp").write_text("int x;\n")
    git(folder, "add", "-A")
    git(folder, "commit", "-q", "-m", "first")
    return bc.run_git(folder, "rev-parse", "HEAD")


class BuildCommitTests(unittest.TestCase):
    """Every state of the source folder gets the right label."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.folder = self.tmp.name
        self.addCleanup(self.tmp.cleanup)

    def test_clean_gives_full_commit(self):
        commit = make_repo(self.folder)
        self.assertGreaterEqual(len(commit), 40)
        self.assertEqual(bc.build_commit(self.folder), commit)

    def test_edited_file_is_dirty(self):
        commit = make_repo(self.folder)
        (Path(self.folder) / "main.cpp").write_text("int y;\n")
        self.assertEqual(bc.build_commit(self.folder), commit + "-dirty")

    def test_new_file_is_dirty(self):
        # PlatformIO would compile a new file in src/ as well.
        commit = make_repo(self.folder)
        (Path(self.folder) / "extra.cpp").write_text("int z;\n")
        self.assertEqual(bc.build_commit(self.folder), commit + "-dirty")

    def test_ignored_output_stays_clean(self):
        commit = make_repo(self.folder)
        (Path(self.folder) / ".pio").mkdir()
        (Path(self.folder) / ".pio" / "firmware.bin").write_bytes(b"\0")
        self.assertEqual(bc.build_commit(self.folder), commit)

    def test_failed_status_is_unchecked(self):
        commit = make_repo(self.folder)

        def no_status(folder, *args):
            """Real git, except that `git status` fails."""
            if args[0] == "status":
                return None
            return bc.run_git(folder, *args)

        self.assertEqual(bc.build_commit(self.folder, git=no_status),
                         commit + "-unchecked")

    def test_no_repository_is_unknown(self):
        self.assertEqual(bc.build_commit(self.folder), bc.UNKNOWN)

    def test_no_git_program_is_unknown(self):
        self.assertEqual(
            bc.build_commit(self.folder, git=lambda folder, *args: None),
            bc.UNKNOWN)

    def test_folder_inside_other_repository_is_unknown(self):
        # A source archive unpacked inside some other repository.
        make_repo(self.folder)
        inner = Path(self.folder) / "unpacked"
        inner.mkdir()
        self.assertEqual(bc.build_commit(inner), bc.UNKNOWN)

    def test_new_commit_changes_identity(self):
        first = make_repo(self.folder)
        (Path(self.folder) / "main.cpp").write_text("int y;\n")
        git(self.folder, "commit", "-q", "-am", "second")
        second = bc.build_commit(self.folder)
        self.assertNotEqual(second, first)
        self.assertFalse(second.endswith("-dirty"))


if __name__ == "__main__":
    unittest.main()
