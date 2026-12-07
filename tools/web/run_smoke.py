#!/usr/bin/env python3
"""The web smoke test: load a built web target in a headless browser over HTTP
+ COOP/COEP and assert a frame actually drew (the main loop advanced and a
non-zero pixel landed on the WebGL 2 canvas).

This is the repo's web equivalent of tools/vm_check/check.py: a harness that
drives an external tool (here, a headless Chromium) and asserts on its result.
It is what the `bazel test` target runs to check the web demo in a browser.

What it does
  1. Copies the built target's web.js + web.wasm (+ .data/.symbols if present)
     and the HTML launcher into a throwaway folder.
  2. Serves that folder over HTTP with the cross-origin-isolation headers
     (serve.py): COOP/COEP give the page a SharedArrayBuffer, which the
     proxy build's (--config=proxy) workers need. file:// is never used (no SharedArrayBuffer,
     and a cross-origin .wasm fetch would be blocked).
  3. Drives tools/web/smoke.js (the :smoke target, on Bazel's Node with
     playwright-core) in the machine's Chrome or Chromium, headless, and
     exits with its code: 0 = a frame drew, non-zero = fail / driver error.

The browser is found in the usual places on macOS, Linux and Windows
(BROWSERS below); SAKBOX_BROWSER names another (`bazel test`
--test_env=SAKBOX_BROWSER=...). With none, the test prints a banner and
passes rather than fail.

Usage: python3 run_smoke.py [WEB_DIR]
   With no WEB_DIR it serves the build output (the Bazel test sets
   SAKBOX_WEB_DIR and SAKBOX_SMOKE).
"""

import os
import pathlib
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent.parent
# The HTML launcher that loads web.js and reports a frame's count + pixel in the
# page title. The built target's auto-generated web.html is an empty runfiles
# placeholder, so the page is hand-written here.
LAUNCHER = HERE / "launcher.html"

# A web build's JS + its companions. .data / .symbols may be absent, so only the
# ones that exist are copied.
WEB_ARTIFACTS = ("web.js", "web.wasm", "web.data", "web.symbols")

# Where Chrome, Chromium or Edge (Chromium too) is usually installed: on macOS
# and Windows its program's path, on Linux its command's name, looked for on
# the PATH and in /usr/bin and /usr/local/bin (a test's PATH can be short).
# The first found is used. chrome-headless-shell is Chrome for Testing's
# headless browser, which tools/vm_check's Ubuntu setup installs (Google
# Chrome has no Linux ARM64 build).
BROWSERS = {
    "darwin": [
        "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
        "/Applications/Chromium.app/Contents/MacOS/Chromium",
        "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge",
    ],
    "linux": [
        "google-chrome",
        "google-chrome-stable",
        "chromium",
        "chromium-browser",
        "chrome-headless-shell",
        "microsoft-edge",
    ],
    "win32": [
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
        r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
    ],
}


def find_browser():
    """The browser to run: SAKBOX_BROWSER, or the first of BROWSERS that's
    installed. None when there's none, or SAKBOX_BROWSER names nothing."""
    named = os.environ.get("SAKBOX_BROWSER")
    if named:
        return named if os.path.isfile(named) else None
    search = os.pathsep.join([os.environ.get("PATH", ""), "/usr/local/bin", "/usr/bin"])
    for browser in BROWSERS.get(sys.platform, []):
        found = shutil.which(browser, path=search) if sys.platform == "linux" else browser
        if found and os.path.isfile(found):
            return found
    return None


def free_port():
    """An ephemeral TCP port on the loopback, so runs don't collide."""
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def stage(web_dir, dest):
    """Copy the built web.js + companions and the launcher into `dest`."""
    web_dir, dest = pathlib.Path(web_dir), pathlib.Path(dest)
    copied = []
    for name in WEB_ARTIFACTS:
        src = web_dir / name
        if src.is_file():
            shutil.copy2(src, dest / name)
            copied.append(name)
    shutil.copy2(LAUNCHER, dest / LAUNCHER.name)
    return copied


def main():
    browser = find_browser()
    if browser is None:
        named = os.environ.get("SAKBOX_BROWSER")
        print(f"WEB SMOKE: SKIPPED -- SAKBOX_BROWSER={named} not found." if named else
              "WEB SMOKE: SKIPPED -- no Chrome or Chromium found.\n"
              "  (install one, or name it with --test_env=SAKBOX_BROWSER=...: see tools/web/README.md)")
        return 0
    print(f"WEB SMOKE: browser {browser}", flush=True)

    # Where the built web target's web.js lives, in priority order:
    #   1. SAKBOX_WEB_DIR -- the Bazel test sets this to the target's output in
    #      its runfiles (run_smoke.py's REPO default is the *source* repo, which
    #      is wrong once the script itself is copied into runfiles).
    #   2. a positional arg -- the manual case.
    #   3. the build output at its default location -- the manual default.
    web_dir = os.environ.get("SAKBOX_WEB_DIR")
    if web_dir is None and len(sys.argv) > 1:
        web_dir = sys.argv[1]
    if web_dir is None:
        web_dir = REPO / "bazel-bin/projects/scratchpadd/demo/web-wasm"
    web_dir = pathlib.Path(web_dir)

    port = free_port()
    # A server the browser can reach: the page's web.js fetches web.wasm from the
    # same origin, so it must be served, not read from disk.
    workdir = tempfile.mkdtemp(prefix="sakbox-web-smoke-")
    copied = stage(web_dir, workdir)
    print(f"staged {', '.join(copied)} in {workdir}", flush=True)
    if "web.js" not in copied:
        print(f"web.js not found under {web_dir}; is the target built?", file=sys.stderr)
        return 1

    server = subprocess.Popen(
        [sys.executable, str(HERE / "serve.py"), str(port), workdir],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    try:
        # Wait for the server to accept connections before the browser arrives.
        for _ in range(50):
            try:
                with socket.create_connection(("127.0.0.1", port), timeout=0.5):
                    break
            except OSError:
                time.sleep(0.1)
        else:
            print("web server did not come up", file=sys.stderr)
            return 1

        url = f"http://127.0.0.1:{port}/{LAUNCHER.name}"
        # (the :smoke target's launcher, by its path in the test's runfiles)
        proc = subprocess.run([os.path.abspath(os.environ["SAKBOX_SMOKE"]), url, browser])
        return proc.returncode
    finally:
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
        shutil.rmtree(workdir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
