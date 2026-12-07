#!/usr/bin/env bash
# The web smoke test (`bazel test //tools/web:web_smoke --config=web`): the web
# demo in a headless browser, through run_smoke.py and smoke.js. Node and
# playwright-core come through Bazel; the browser is the machine's, and
# without one run_smoke.py prints a banner and passes rather than fail.
set -uo pipefail

# Co-shipped resources (run_smoke.py, serve.py, smoke.js, launcher.html) are `data`
# deps. Under Bazel they live in the runfiles tree (PWD is the runfiles root), not
# next to this script's binary; by hand they sit beside it. Resolve once.
RES="$(cd "$(dirname "$0")" && pwd)"
[ -f "$RES/run_smoke.py" ] || RES="$PWD/tools/web"
[ -f "$RES/run_smoke.py" ] || RES="${RUNFILES_DIR:-$PWD}/tools/web"

# The web build's output (web.js + web.wasm + companions), brought in as a data
# dependency. Under Bazel it lands in the runfiles tree; by hand it is the build
# output. Search both and hand run_smoke.py the directory that holds web.js.
find_web_dir() {
    for root in "${RUNFILES_DIR:-}" "${RUNFILES:-}" "$PWD" "$PWD/bazel-bin"; do
        [ -n "${root:-}" ] || continue
        cand="$(find -L "$root" -path '*web-wasm/web.js' 2>/dev/null | head -1 || true)"
        if [ -n "${cand:-}" ]; then dirname "$cand"; return 0; fi
    done
    return 1
}

if WEB_DIR="$(find_web_dir)"; then
    export SAKBOX_WEB_DIR="$WEB_DIR"
    echo "WEB SMOKE: using built web target at $WEB_DIR"
else
    echo "WEB SMOKE: web.js not found. Build it first:"
    echo "  ${SAKBOX_BAZEL:-bazelisk} build //projects/scratchpadd/demo:web-wasm --config=web"
    echo "  (or set SAKBOX_WEB_DIR=... to point run_smoke.py at an existing web.js)"
    exit 1
fi

# run_smoke.py finds the browser, stages the build into a temp dir, serves it
# over HTTP + COOP/COEP, and drives smoke.js, exiting with the smoke's code.
exec python3 -B "$RES/run_smoke.py"
