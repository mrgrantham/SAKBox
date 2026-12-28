"""windows_run's listing of the checkout, on a checkout like a git
worktree's (its .git a file naming a folder that isn't there), and its
clearing of the headers a build before left."""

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


class DropHeaderLinksTest(unittest.TestCase):
    def setUp(self):
        self.folder = pathlib.Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.folder)
        self.source = self.make("source/Sounds.hpp", "the source")
        self.out = self.folder / "bazel-out"

    def make(self, name, text=""):
        path = self.folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def link(self, name):
        path = self.folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.symlink_to(self.source)
        return path

    def test_drops_headers_of_the_repos_libraries_and_nothing_else(self):
        header = "_virtual_includes/lib/Lib/Sounds.hpp"
        dropped = [
            self.link(f"bazel-out/fastbuild/bin/projects/a/{header}"),
            self.link(f"bazel-out/opt-exec/bin/tools/b/{header}"),
            self.make(f"bazel-out/fastbuild/bin/projects/c/{header}"),  # a copy
        ]
        kept = [
            self.make("bazel-out/fastbuild/bin/projects/a/a.lib"),
            self.make("bazel-out/fastbuild/bin/projects/a/made/Made.hpp"),
            self.link(f"bazel-out/fastbuild/bin/external/d/{header}"),
            self.link(f"bazel-out/fastbuild/bin/projects/a/a_test.runfiles/{header}"),
            self.make("bazel-out/fastbuild/testlogs/projects/a/test.log"),
            self.make("bazel-out/stable-status.txt"),
        ]
        windows_run.drop_header_links(self.out)
        self.assertEqual([path for path in dropped if path.exists()], [])
        self.assertEqual([path for path in kept if not path.exists()], [])
        self.assertEqual(self.source.read_text(), "the source")

    def test_does_not_follow_a_link_to_a_folder(self):
        elsewhere = self.make("elsewhere/_virtual_includes/lib/Mine.hpp")
        projects = self.out / "fastbuild/bin/projects"
        projects.mkdir(parents=True)
        (projects / "linked").symlink_to(self.folder / "elsewhere")
        windows_run.drop_header_links(self.out)
        self.assertTrue(elsewhere.exists())

    def test_does_nothing_before_the_first_build(self):
        windows_run.drop_header_links(self.out)


if __name__ == "__main__":
    unittest.main()
