"""windows_run's listing of the checkout, on a checkout like a git
worktree's: its .git a file naming a folder that isn't there."""

import pathlib
import shutil
import tempfile
import unittest

import windows_run

GIT = shutil.which("git")


@unittest.skipUnless(GIT, "needs git on the PATH")
class CheckoutFilesTest(unittest.TestCase):
    def setUp(self):
        self.folder = pathlib.Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.folder)
        self.share = self.folder / "share"
        files = {
            ".git": "gitdir: /Users/someone/repo/.git/worktrees/elsewhere\n",
            ".gitignore": "/bazel-*\n*.log\n",
            "README.md": "",
            "projects/BUILD": "",
            "projects/a/.gitignore": "made/\n",
            "projects/a/src/a.cpp": "",
            "projects/a/made/out.o": "",
            "run.log": "",
            "bazel-bin/thing": "",
        }
        for name, text in files.items():
            path = self.share / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)

    def list_files(self):
        return windows_run.checkout_files(str(self.share), self.folder / "listing", GIT)

    def test_lists_what_git_does_not_ignore_and_not_git_itself(self):
        self.assertEqual(self.list_files(), [
            ".gitignore", "README.md", "projects/BUILD", "projects/a/.gitignore",
            "projects/a/src/a.cpp",
        ])

    def test_lists_again_with_the_listing_repository_made(self):
        first = self.list_files()
        (self.share / "projects/new.cpp").write_text("")
        self.assertEqual(self.list_files(), sorted([*first, "projects/new.cpp"]))


if __name__ == "__main__":
    unittest.main()
