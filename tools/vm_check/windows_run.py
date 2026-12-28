"""Builds and tests the checkout in the Windows VM (check.py starts it, as a
scheduled task run as the user at the desktop).

Copies the checkout from the VM's read-only share of it into
C:\\sakbox\\COMPILER: its files, leaving out what git ignores and .git.
Clears the headers the last build left, as they'd be found if they've moved.
Runs bazel test there, with Bazel's output in C:\\b (short paths: Windows'
limit is 260 characters), and keeps the log and Bazel's summary beside the
copy, and last its exit code (the sign it's finished).

Usage: windows_run.py SHARE COMPILER [BAZEL FLAGS AND TARGETS ...]
"""

import os
import pathlib
import shutil
import subprocess
import sys

GIT = r"C:\Program Files\Git\cmd\git.exe"
BASH = r"C:\Program Files\Git\bin\bash.exe"
BAZELISK = r"C:\tools\bazelisk.exe"
OUTPUT_ROOT = r"C:\b"
# An empty git repository in the VM that lists the share's files
# (checkout_files)
LISTING = r"C:\sakbox\listing"
# Visual Studio Build Tools: MSVC's libraries and the Windows SDK, and its
# Clang (clang-cl) for ARM64
VC = r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC"
LLVM = VC + r"\Tools\Llvm\ARM64"
# Which Vulkan devices Dozen (Vulkan on Direct3D 12, from Windows' OpenCL,
# OpenGL and Vulkan Compatibility Pack) offers the tests: WARP, Direct3D's
# software renderer, alone. Dozen crashes making a device on Parallels'
# Direct3D 12 driver.
DOZEN_DEVICES = "warp"
# What the VM has, so tests that need it fail instead of skipping without it
# (projects/expected_capabilities): a window, Vulkan (Dozen) and MIDI
# (Windows MIDI Services' loopback ports)
EXPECTED_CAPABILITIES = "display,vulkan,midi"
# Run by check.py with pythonw, at the user's desktop: no console windows
# for the programs it runs
NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)


def checkout_files(share, listing=LISTING, git=GIT):
    """The checkout's files, leaving out what its .gitignore files ignore
    and .git.

    Listed through LISTING, an empty repository of the VM's own, with the
    share as its working tree: with nothing in its index every file is new,
    and git leaves out the ignored ones as usual. The checkout's own
    repository can't be used: a git worktree's .git is a file naming a
    folder on the Mac, which the VM can't reach.
    """
    def run_git(*args):
        return subprocess.run([git, "-c", "safe.directory=*", *args], capture_output=True,
                              check=True, creationflags=NO_WINDOW).stdout

    git_dir = pathlib.Path(listing, ".git")
    if not git_dir.is_dir():
        run_git("init", "--quiet", str(listing))
    listed = run_git("--git-dir", str(git_dir), "--work-tree", share, "ls-files", "-z",
                     "--others", "--exclude-standard")
    return sorted({name for name in listed.decode().split("\0") if name})


def copy_checkout(share, work):
    """Makes WORK the checkout's files, copying only what changed."""
    files = checkout_files(share)
    wanted = {pathlib.PurePosixPath(name) for name in files}
    for name in files:
        source = pathlib.Path(share, name)
        target = pathlib.Path(work, name)
        if not source.is_file():
            continue  # deleted in the working tree
        if target.exists():
            same = source.stat()
            have = target.stat()
            if same.st_size == have.st_size and int(same.st_mtime) == int(have.st_mtime):
                continue
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)
    # What's gone from the checkout goes from the copy. Bazel's links
    # (bazel-bin and so on, junctions on Windows) are left, and not walked:
    # they lead into all of Bazel's output.
    for folder, subfolders, names in os.walk(work):
        if pathlib.Path(folder) == pathlib.Path(work):
            subfolders[:] = [name for name in subfolders if not name.startswith("bazel-")]
        for name in names:
            path = pathlib.Path(folder, name)
            if pathlib.PurePosixPath(path.relative_to(work).as_posix()) not in wanted:
                path.unlink()


def drop_header_links(bazel_out):
    """Removes the headers a build before put in _virtual_includes folders,
    for the repo's own libraries; Bazel puts back those still wanted.

    Bazel leaves a header's old copy where it was when the header moves to
    another library. On Linux and a Mac its sandbox hides it; Windows has
    none, so the old copy was found first and the build failed.
    """
    for bin_folder in pathlib.Path(bazel_out).glob("*/bin"):
        for folder, subfolders, names in os.walk(bin_folder):
            if pathlib.Path(folder) == bin_folder:
                subfolders[:] = [name for name in subfolders if name != "external"]
            subfolders[:] = [name for name in subfolders if not name.endswith(".runfiles")]
            if "_virtual_includes" in pathlib.Path(folder).parts:
                for name in names:
                    pathlib.Path(folder, name).unlink()


def main(argv):
    share, compiler, rest = argv[0], argv[1], argv[2:]
    work = pathlib.Path(r"C:\sakbox", compiler)
    log, summary, status_file = (work.with_suffix(suffix) for suffix in
                                 (".log", ".summary", ".status"))
    for stale in (summary, status_file):
        stale.unlink(missing_ok=True)
    status = 1
    try:
        copy_checkout(share, work)
        drop_header_links(work / "bazel-out")
        # (Bazelisk's downloads of Bazel beside Bazel's output, shared by
        # whoever runs it: SYSTEM for a quick check, the user for check.py)
        env = dict(os.environ, BAZEL_SH=BASH, BAZEL_VC=VC, BAZEL_LLVM=LLVM,
                   BAZELISK_HOME=OUTPUT_ROOT + r"\bazelisk")
        with open(log, "w") as out:
            status = subprocess.run(
                [BAZELISK, f"--output_user_root={OUTPUT_ROOT}", "test", "--keep_going",
                 "--curses=no", "--color=no", f"--test_env=DZN_DEBUG={DOZEN_DEVICES}",
                 f"--test_env=SAKBOX_EXPECT={EXPECTED_CAPABILITIES}", *rest],
                cwd=work, env=env, stdout=out,
                stderr=subprocess.STDOUT, creationflags=NO_WINDOW).returncode
        with open(summary, "w") as out:
            subprocess.run([sys.executable, pathlib.Path(share,
                            "tools/build_summary/print_build_summary.py"), log, work],
                           stdout=out, creationflags=NO_WINDOW)
    finally:
        status_file.write_text(str(status))


if __name__ == "__main__":
    main(sys.argv[1:])
