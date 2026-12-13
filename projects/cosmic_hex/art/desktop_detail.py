"""Copies the tile faces' shared desktop detail (detail/rim_and_stars.svg: a
lit inner rim and faint stars) into every face's SVG, after its hex and its
border, as the group <g class="desktop-detail" id="rim-and-stars">. The
recipe format draws no <use> (it skips <defs>), so the group is written into
each file; this keeps them all the same. A console's recipe leaves the group
out (svg_to_recipe.py's --without-detail), so the consoles' faces don't
change.

Usage: desktop_detail.py           (writes the group into each face)
       desktop_detail.py --check   (fails if any face's group isn't the shared one)
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SHARED = os.path.join(HERE, "detail", "rim_and_stars.svg")
# The tile faces (the number chips and the icons aren't hexes)
FACES = sorted(f for f in os.listdir(HERE) if f.endswith(".svg") and f.startswith(("planet_", "home", "find_")))
GROUP = re.compile(r'<g class="desktop-detail" id="rim-and-stars">.*?</g>', re.S)
# Where it goes: after the hex's border, the second shape of every face
BORDER = 'stroke="#2c3b58" stroke-width="2"/>'


def shared_group():
    with open(SHARED) as f:
        match = GROUP.search(f.read())
    if not match:
        raise SystemExit(f"{SHARED}: no rim-and-stars group")
    return match.group(0)


def with_group(svg, group):
    """`svg` with the shared group in its place (replaced, or put after the border)"""
    if GROUP.search(svg):
        return GROUP.sub(lambda _: group, svg, count=1)
    at = svg.find(BORDER)
    if at < 0:
        raise ValueError("no hex border to put it after")
    at += len(BORDER)
    return svg[:at] + group + svg[at:]


def main(argv):
    check = "--check" in argv
    group = shared_group()
    stale = []
    for name in FACES:
        path = os.path.join(HERE, name)
        with open(path) as f:
            svg = f.read()
        updated = with_group(svg, group)
        if updated != svg:
            stale.append(name)
            if not check:
                with open(path, "w") as f:
                    f.write(updated)
    if check and stale:
        print("Not the shared rim and stars (run desktop_detail.py): " + ", ".join(stale), file=sys.stderr)
        return 1
    if not check:
        print(f"{len(stale)} of {len(FACES)} faces written")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
