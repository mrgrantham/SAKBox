#!/usr/bin/env bash
# `bazel run //tools/web:serve` (or by hand: `bash tools/web/serve.sh`): the
# human-facing way to *see* the web demo. Unlike web_smoke (which drives a
# headless browser and asserts), this stages the built web target next to the
# launcher and starts the COOP/COEP HTTP server, printing the URL to open in a
# browser. It is tagged `manual` for the same reason as web_smoke (the build
# output is a data dep; the server runs outside the sandbox).
set -uo pipefail

# Co-shipped resources (launcher.html, serve.py) are `data` deps. Under Bazel they
# live in the runfiles tree (PWD is the runfiles root), not next to this script's
# binary; by hand they sit beside it. Resolve the resource dir once.
RES="$(cd "$(dirname "$0")" && pwd)"
[ -f "$RES/launcher.html" ] || RES="$PWD/tools/web"
[ -f "$RES/launcher.html" ] || RES="${RUNFILES_DIR:-$PWD}/tools/web"

find_web_dir() {
    # Where web.js lives, in priority order:
    #   - under `bazel run`/`bazel test`, PWD *is* the runfiles dir, and the data
    #     dep sits at $PWD/projects/scratchpadd/demo/web-wasm/ (RUNFILES_DIR is
    #     unset for a sh_binary, so $PWD is the root to search);
    #   - by hand from the repo root, it is the build output at $PWD/bazel-bin.
    #   -L: bazel-bin is a symlink into the output base, so find must follow it.
    for root in "${RUNFILES_DIR:-}" "${RUNFILES:-}" "$PWD" "$PWD/bazel-bin"; do
        [ -n "${root:-}" ] || continue
        cand="$(find -L "$root" -path '*web-wasm/web.js' 2>/dev/null | head -1 || true)"
        if [ -n "${cand:-}" ]; then dirname "$cand"; return 0; fi
    done
    return 1
}

# A bare `bazel run //tools/web:serve` may not have built the web target yet (or
# not under --config=web). Self-heal: build it, then look again. This is a
# launcher, not a test, so shelling out to the build is fine here.
BAZEL="${SAKBOX_BAZEL:-bazelisk}"
if ! WEB_DIR="$(find_web_dir)"; then
    echo "SERVE: web.js not built yet -- building //projects/scratchpadd/demo:web-wasm --config=web ..."
    if ! "$BAZEL" build //projects/scratchpadd/demo:web-wasm --config=web 2>&1 | tail -8; then
        echo "SERVE: build failed; aborting."
        exit 1
    fi
    if ! WEB_DIR="$(find_web_dir)"; then
        echo "SERVE: web.js still not found after build (looked in runfiles + \$PWD/bazel-bin)."
        exit 1
    fi
fi

# Stage the build (web.js + companions) next to the hand-written launcher in a
# throwaway folder and serve that. COOP/COEP are mandatory for the proxy build's
# (--config=proxy) workers' SharedArrayBuffer; serve.py sets them for both builds.
STAGE="$(mktemp -d "${TMPDIR:-/tmp}/sakbox-serve.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT
for f in web.js web.wasm web.data web.symbols; do
    [ -f "$WEB_DIR/$f" ] && cp "$WEB_DIR/$f" "$STAGE/"
done
cp "$RES/launcher.html" "$STAGE/"

PORT="${SAKBOX_SERVE_PORT:-8000}"
echo "opening http://127.0.0.1:$PORT/launcher.html in a browser to see the demo"
exec python3 "$RES/serve.py" "$PORT" "$STAGE"
