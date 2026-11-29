#!/usr/bin/env python3
"""The web smoke test: load a built web target in a headless browser over HTTP
+ COOP/COEP and assert a frame actually drew (the main loop advanced and a
non-zero pixel landed on the WebGL 2 canvas).

This is the repo's web equivalent of tools/vm_check/check.py: a harness that
drives an external tool (here, a headless Chromium) and asserts on its result.
It is the `bazel test` target that proves a web build runs -- first the minimal
WebGL proof (a clear lands each frame), later the full renderer port.

What it does
  1. Copies the built target's web.js + web.wasm (+ .data/.symbols if present)
     and the HTML launcher into a throwaway folder.
  2. Serves that folder over HTTP with the cross-origin-isolation headers
     (serve.py): COOP/COEP give the page a SharedArrayBuffer, which the full
     build's proxy worker needs. file:// is never used (no SharedArrayBuffer,
     and a cross-origin .wasm fetch would be blocked).
  3. Drives tools/web/smoke.js with Playwright's bundled headless Chromium and
     exits with its code: 0 = a frame drew, non-zero = fail / driver error.

The browser and the node that runs Playwright live outside Bazel's sandbox, so
they are located from the environment and overridable by a `bazel test`
--test_env (the Bazel action that runs this sets them to the machine's
install):
  SAKBOX_NODE      the node that runs smoke.js   (default: `node` on PATH)
  SAKBOX_BROWSER   the headless Chromium binary  (default: Playwright's bundled one)

Usage: python3 run_smoke.py <page-url>
   With no URL it serves the build output itself (the Bazel test case).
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

# The node that runs Playwright, and the headless Chromium it launches, both
# live outside Bazel's sandbox, so locate them from the environment (the Bazel
# action that runs this test sets them to the machine's install).
NODE = os.environ.get("SAKBOX_NODE") or "node"
BROWSER = os.environ.get("SAKBOX_BROWSER")  # None -> Playwright's bundled Chromium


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
    print(f"staged {', '.join(copied)} in {workdir}")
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
        env = dict(os.environ)
        if BROWSER:
            # Launch this Chromium directly, rather than Playwright's auto-discovery.
            env["SAKBOX_CHROME"] = BROWSER
        proc = subprocess.run(
            [NODE, str(HERE / "smoke.js"), url],
            env=env,
        )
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
