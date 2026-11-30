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
# Exit 0 only when every step passed.
#
# Settings by environment: JOBS (bazel jobs, default 4), GAMES (short games a
# pace, default 20), PACES (default "plain quick quick-bots buttons impatient
# people=3").
set -u
cd "$(dirname "$0")/../.."
OUT=${1:-/tmp/full_check}
JOBS=${JOBS:-4}
GAMES=${GAMES:-20}
PACES=${PACES:-"plain quick quick-bots buttons impatient people=3"}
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

# 3. Scripted play: one optimised build, then every pace at once
target=//projects/cosmic_hex/handheld:scripted_play
if bazel build -c opt --jobs="$JOBS" "$target" >"$OUT/play-build.log" 2>&1; then
  binary=$(bazel cquery -c opt --output=files "$target" 2>/dev/null | head -1)
  for pace in $PACES; do
    flag=""; [ "$pace" != plain ] && flag="--${pace/=/ }"
    "$binary" "$GAMES" 1 --short --quiet $flag >"$OUT/play-$pace.log" 2>&1 &
  done
  wait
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

note "took $(( $(date +%s) - started )) s; $([ $status = 0 ] && echo ALL PASSED || echo SOMETHING FAILED)"
exit $status
