#!/usr/bin/env bash
# The web smoke test, driven as a Bazel target (`bazel test //tools/web:web_smoke
# --config=web`). It is the web equivalent of tools/vm_check/check.py: a harness
# that drives an external tool -- here a headless Chromium -- and asserts on its
# result (a frame actually drew on the WebGL 2 canvas; see run_smoke.py).
#
# It is NOT hermetic: node, the headless Chromium and the Playwright module all
# live outside Bazel's sandbox, so they are located from the environment (the
# --config=web test_env pins them to this machine's install). To keep that from
# breaking a CI or a machine with no browser toolchain, this target is tagged
# `manual` (excluded from //... sweeps) and SKIPS -- a banner + exit 0, never a
# failure -- when that infra is absent.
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

NODE="${SAKBOX_NODE:-node}"

# Skip (not fail) when the web toolchain is absent. The harness itself reports a
# clean pass, so a skip is the only outcome we manufacture here.
if ! "$NODE" -e 'require.resolve("playwright")' >/dev/null 2>&1; then
    echo "WEB SMOKE: SKIPPED -- node/Playwright unavailable."
    echo "  (set SAKBOX_NODE + NODE_PATH, e.g. the playwright-mcp module dir, to run it)"
    exit 0
fi
if [ -n "${SAKBOX_BROWSER:-}" ] && [ ! -x "${SAKBOX_BROWSER}" ]; then
    echo "WEB SMOKE: SKIPPED -- SAKBOX_BROWSER=${SAKBOX_BROWSER} not found."
    exit 0
fi

if WEB_DIR="$(find_web_dir)"; then
    export SAKBOX_WEB_DIR="$WEB_DIR"
    echo "WEB SMOKE: using built web target at $WEB_DIR"
else
    echo "WEB SMOKE: web.js not found. Build it first:"
    echo "  ${SAKBOX_BAZEL:-bazelisk} build //projects/scratchpadd/demo:web-wasm --config=web"
    echo "  (or set SAKBOX_WEB_DIR=... to point run_smoke.py at an existing web.js)"
    exit 1
fi

# run_smoke.py stages the build into a temp dir, serves it over HTTP + COOP/COEP,
# and drives smoke.js, exiting with the smoke's code.
exec python3 -B "$RES/run_smoke.py"
