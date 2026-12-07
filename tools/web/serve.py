#!/usr/bin/env python3
"""A tiny static server that sets COOP/COEP headers on every response.

Emscripten pthreads (the --config=proxy build's workers) need SharedArrayBuffer,
which the web only exposes behind Cross-Origin-Isolation -- i.e. with
Cross-Origin-Embedder-Policy: require-corp and
Cross-Origin-Opener-Policy: same-origin. The browser refuses file:// for these,
so the web target must be served over HTTP with both headers present.

Usage:
    serve.py [port] [dir]
"""

import http.server
import os
import socketserver
import sys

# The web target's build output (web.js + companions) staged next to this script,
# or passed as the 2nd argument.
if len(sys.argv) > 2:
    DIR = os.path.abspath(sys.argv[2])
else:
    DIR = os.path.dirname(os.path.abspath(__file__))

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8000


class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **k):
        super().__init__(*a, directory=DIR, **k)

    def end_headers(self):
        # COOP/COEP -> the page is cross-origin-isolated, so SharedArrayBuffer
        # is available for the proxy worker's pthreads.
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        super().end_headers()

    def log_message(self, fmt, *args):
        # Keep the console quiet except for requests; the "serving on" line is
        # printed once by main().
        if "GET" in (fmt % args):
            sys.stderr.write("%s - %s\n" % (self.address_string(), fmt % args))


def main():
    # Serve a single client at a time but don't let a stuck request hang the
    # server (the smoke's headless browser is well-behaved; this is just safety).
    httpd = socketserver.TCPServer(("", PORT), Handler)
    httpd.daemon_threads = True

    # Run the serve loop in a thread so an interrupt/term signal can stop it
    # cleanly. serve_forever() blocks in a C-level select, so a bare
    # except KeyboardInterrupt is unreliable when the process is backgrounded or
    # interrupted by `bazel run`; explicit SIGINT/SIGTERM handlers that call
    # shutdown() (from a different thread, as required) are the robust pattern.
    import signal
    import threading

    loop = threading.Thread(target=httpd.serve_forever, daemon=True)
    loop.start()
    # flush: when stdout is a pipe/redirect Python block-buffers, so without this
    # the "serving on" line would not appear until the buffer filled (or never,
    # since serve_forever blocks).
    print(f"serving on http://127.0.0.1:{PORT}  (COOP/COEP set; press Ctrl-C to stop)",
          flush=True)

    def _stop(_signum, _frame):
        print("\nSERVE: stopping...", flush=True)
        httpd.shutdown()
        httpd.server_close()
        sys.exit(0)

    signal.signal(signal.SIGINT, _stop)
    signal.signal(signal.SIGTERM, _stop)
    loop.join()
    print("SERVE: stopped.", flush=True)


if __name__ == "__main__":
    try:
        main()
    except OSError as e:
        # "Address already in use" -> a previous serve is still running on this
        # port. Say so and tell the user how to free it, instead of a traceback.
        if e.errno in (98, 48):  # EADDRINUSE on Linux / macOS
            sys.stderr.write(
                f"SERVE: port {PORT} is busy -- a previous serve is probably still "
                "running.\n"
                f"  stop it with:  pkill -f serve.py    (or:  lsof -ti:{PORT} | xargs kill)\n"
                f"  or pick another port:  SAKBOX_SERVE_PORT={PORT+1} bazel run //tools/web:serve\n"
            )
            sys.exit(1)
        raise
