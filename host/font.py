#!/usr/bin/env python3
"""Take the base's 5 by 7 font out of open-field's source (MIT) for the pictures made on the computer.

  python3 host/font.py <open-field>/module/build_r6b_paint.cpp <out>/font.inc

The font is open-field's own drawing, not the unit's. It is read when the tests and the simulator are built and is
not kept in this repository."""

import re
import sys


def main(source, out):
    with open(source, encoding="utf-8") as f:
        text = f.read()
    start = text.index("static const u8 FONT[GLYPHS][GLYPH_TALL] = {")
    end = text.index("};", start)
    rows = re.findall(r"\{\s*((?:0x[0-9a-fA-F]{2},?\s*){7})\}", text[start:end])
    if len(rows) != 95:
        raise SystemExit("expected 95 glyphs in %s, found %d" % (source, len(rows)))
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("// open-field's font (MIT), written by host/font.py from module/build_r6b_paint.cpp\n")
        for row in rows:
            f.write("{ %s },\n" % ", ".join(re.findall(r"0x[0-9a-fA-F]{2}", row)))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
