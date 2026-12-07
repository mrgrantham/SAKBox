#!/bin/bash
# full_check.sh - every check a Cosmic Hex change needs, in one go, with a
# short summary at the end, so an agent (or a person) runs one command and
# reads one file instead of watching each step.
#
#   tools/checks/full_check.sh [OUT_DIR]      (default: /tmp/full_check)
#
# Steps, their logs in OUT_DIR, the summary in OUT_DIR/summary.txt:
#   1. bazel test //...                                   tests.log
#   2. the DS and 3DS apps built                          consoles.log
#   3. scripted play, optimised, the paces in parallel    play-<pace>.log
#      (each pace: no show cut short unasked, no stalls, no choice opened
#      before the show it follows, every sound in line with its show, and
#      no one's cards shown to another; people=N: N people passing the
#      console round)
#   4. everything built with GCC on Linux, in Docker      linux-gcc.log
#      (tools/linux_check, --build-only: what only GCC's warnings or
#      Linux's linker reject), beside step 3
#   5. the web demo built and smoke-tested, single-threaded   web-web.log
#      and threaded (--config=web, --config=proxy)            web-proxy.log
#      (it builds either way; without node, Playwright and a browser the
#      test itself skips: see tools/web/README.md)
# Exit 0 only when every step passed.
#
# Settings by environment: JOBS (bazel jobs, default 4), GAMES (short games a
# pace, default 20), PACES (default "plain quick quick-bots buttons impatient
# people=3"), LINUX (0 leaves out step 4, default 1), WEB (0 leaves out step
# 5, default 1). The web smoke test reads SAKBOX_NODE (default: node on the
# PATH), NODE_PATH and SAKBOX_BROWSER from the environment.
set -u
cd "$(dirname "$0")/../.."
OUT=${1:-/tmp/full_check}
JOBS=${JOBS:-4}
GAMES=${GAMES:-20}
PACES=${PACES:-"plain quick quick-bots buttons impatient people=3"}
LINUX=${LINUX:-1}
WEB=${WEB:-1}
mkdir -p "$OUT"
rm -f "$OUT"/*.log "$OUT/summary.txt"
status=0
note() { echo "$*" | tee -a "$OUT/summary.txt"; }
started=$(date +%s)

# 1. Tests
if bazel test --jobs="$JOBS" //... >"$OUT/tests.log" 2>&1; then
  note "tests: $(grep -Eo '[0-9]+ tests pass' "$OUT/tests.log" | tail -1)"
else
  status=1
  note "tests: FAILED"
  grep -E 'FAILED|TIMEOUT|NO STATUS' "$OUT/tests.log" | grep '//' | sed 's/^/  /' | tee -a "$OUT/summary.txt"
fi

# 2. The consoles' apps
if bazel build --jobs="$JOBS" //projects/cosmic_hex/ds:all //projects/cosmic_hex/3ds:all >"$OUT/consoles.log" 2>&1; then
  note "consoles: built"
else
  status=1
  note "consoles: FAILED (see consoles.log)"
  grep -E 'error' "$OUT/consoles.log" | head -5 | sed 's/^/  /' | tee -a "$OUT/summary.txt"
fi

# 4. The Linux build with GCC, started now and run beside step 3: it's in
# Docker's own VM, and step 3 is mostly one build and short games
if [ "$LINUX" != 0 ]; then
  (
    begun=$(date +%s)
    python3 tools/linux_check/check.py gcc --build-only
    built=$?
    echo "took $(( $(date +%s) - begun )) s"
    exit $built
  ) >"$OUT/linux-gcc.log" 2>&1 &
  linux=$!
fi

# 3. Scripted play: one optimised build, then every pace at once
target=//projects/cosmic_hex/handheld:scripted_play
if bazel build -c opt --jobs="$JOBS" "$target" >"$OUT/play-build.log" 2>&1; then
  binary=$(bazel cquery -c opt --output=files "$target" 2>/dev/null | head -1)
  plays=()
  for pace in $PACES; do
    flag=""; [ "$pace" != plain ] && flag="--${pace/=/ }"
    "$binary" "$GAMES" 1 --short --quiet $flag >"$OUT/play-$pace.log" 2>&1 &
    plays+=($!)
  done
  wait "${plays[@]}"
  for pace in $PACES; do
    line=$(grep -m1 'cut short' "$OUT/play-$pace.log")
    stalls=$(grep -m1 'stalls' "$OUT/play-$pace.log")
    sounds=$(grep -m1 '^sounds:' "$OUT/play-$pace.log")
    early=$(grep -m1 'choices before their shows' "$OUT/play-$pace.log")
    secrets=$(grep -m1 '^pass-and-play:' "$OUT/play-$pace.log")
    note "play $pace: $line${stalls:+; $stalls}${early:+; $early}${sounds:+; $sounds}${secrets:+; $secrets}"
    echo "$secrets" | grep -q ' 0 secrets shown' || status=1
    echo "$line" | grep -q ', 0 cut short' || status=1
    [ -n "$stalls" ] && ! echo "$stalls" | grep -q ' 0 stalls' && status=1
    echo "$early" | grep -q ' 0 choices before their shows' || status=1
    echo "$sounds" | grep -q ' 0 out of line' || status=1
  done
else
  status=1
  note "play: the optimised build FAILED (see play-build.log)"
fi

# 5. The web: single-threaded and threaded
if [ "$WEB" = 0 ]; then
  note "web: left out (WEB=0)"
else
  web_env=(--test_env=SAKBOX_NODE="${SAKBOX_NODE:-$(command -v node)}")
  [ -n "${NODE_PATH:-}" ] && web_env+=(--test_env=NODE_PATH="$NODE_PATH")
  [ -n "${SAKBOX_BROWSER:-}" ] && web_env+=(--test_env=SAKBOX_BROWSER="$SAKBOX_BROWSER")
  for config in web proxy; do
    if bazel test --jobs="$JOBS" --config="$config" --test_output=all "${web_env[@]}" \
        //tools/web:web_smoke >"$OUT/web-$config.log" 2>&1; then
      if grep -q 'WEB SMOKE: SKIPPED' "$OUT/web-$config.log"; then
        note "web $config: built; smoke test skipped ($(grep -m1 -o 'SKIPPED.*' "$OUT/web-$config.log"))"
      else
        note "web $config: built and smoke test passed"
      fi
    else
      status=1
      note "web $config: FAILED (see web-$config.log)"
      grep -E "error|WEB SMOKE" "$OUT/web-$config.log" | head -5 | sed 's/^/  /' | tee -a "$OUT/summary.txt"
    fi
  done
fi

# 4. (its result)
if [ "$LINUX" = 0 ]; then
  note "linux gcc: left out (LINUX=0)"
elif wait "$linux"; then
  note "linux gcc: built ($(tail -1 "$OUT/linux-gcc.log"))"
else
  status=1
  note "linux gcc: FAILED (see linux-gcc.log)"
  grep -E "^(ERROR|.*error:)|Docker isn't running" "$OUT/linux-gcc.log" | head -5 | sed 's/^/  /' | tee -a "$OUT/summary.txt"
fi

note "took $(( $(date +%s) - started )) s; $([ $status = 0 ] && echo ALL PASSED || echo SOMETHING FAILED)"
exit $status
