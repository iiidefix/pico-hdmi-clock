#!/usr/bin/env python3
# Generates src/stroke_font.h, the "smooth" text font, from the glyph shapes
# below. Run it from the project folder after changing a shape:
#	python3 tools/make_stroke_font.py
#
# Each glyph is a list of strokes, and each stroke is a list of points in a
# 4 x 6 box: x to the right, y down. A round pen 1 unit wide draws them, so a
# glyph fills the same 5 x 7 cell as the "pixel" font. Descenders reach down
# to y 8, below the cell. A stroke with one point draws a dot.
import math

def arc(cx, cy, rx, ry, a0, a1, n=None):
	n = n or max(4, int(abs(a1 - a0) / 5))
	return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]

G = {
	'0': [arc(2, 3, 2, 3, 0, 360)],
	'1': [[(0.8, 1.3), (2, 0), (2, 6)]],
	'2': [arc(2, 1.8, 2, 1.8, 195, 390) + [(0, 6), (4, 6)]],
	'3': [arc(2, 1.4, 1.9, 1.4, 200, 450) + arc(2, 4.4, 2, 1.6, -90, 160)[1:], [(1.1, 2.8), (2, 2.8)]],
	'4': [[(3, 6), (3, 0), (0, 4.2), (4, 4.2)]],
	'5': [[(3.8, 0), (0.4, 0), (0.2, 2.8)] + arc(2, 4, 2, 2, 215, 500)],
	'6': [arc(2, 4, 2, 2, 180, 540), arc(4, 4, 4, 4, 180, 255)],
	'7': [[(0, 0), (4, 0), (1.5, 6)]],
	'8': [arc(2, 1.4, 1.7, 1.4, 0, 360), arc(2, 4.4, 2, 1.6, 0, 360)],
	'9': [arc(2, 2, 2, 2, 0, 360), arc(0, 2, 4, 4, 0, 75)],
	'A': [[(0, 6), (2, 0), (4, 6)], [(0.7, 4), (3.3, 4)]],
	'B': [[(0, 3), (0, 0), (2.5, 0)] + arc(2.5, 1.5, 1.3, 1.5, -90, 90) + [(0, 3), (2.6, 3)] + arc(2.6, 4.5, 1.4, 1.5, -90, 90) + [(0, 6), (0, 3)]],
	'C': [arc(2, 3, 2, 3, -40, -320)],
	'D': [[(1.5, 6), (0, 6), (0, 0), (1.5, 0)] + arc(1.5, 3, 2.5, 3, -90, 90)],
	'E': [[(4, 0), (0, 0), (0, 6), (4, 6)], [(0, 3), (3, 3)]],
	'F': [[(4, 0), (0, 0), (0, 6)], [(0, 3), (3, 3)]],
	'G': [arc(2, 3, 2, 3, -40, -360) + [(2.2, 3)]],
	'H': [[(0, 0), (0, 6)], [(4, 0), (4, 6)], [(0, 3), (4, 3)]],
	'I': [[(2, 0), (2, 6)], [(1, 0), (3, 0)], [(1, 6), (3, 6)]],
	'J': [[(1.5, 0), (4, 0)], [(3, 0), (3, 4.5)] + arc(1.5, 4.5, 1.5, 1.5, 0, 180)],
	'K': [[(0, 0), (0, 6)], [(4, 0), (0, 3.5)], [(1.3, 2.4), (4, 6)]],
	'L': [[(0, 0), (0, 6), (4, 6)]],
	'M': [[(0, 6), (0, 0), (2, 3.5), (4, 0), (4, 6)]],
	'N': [[(0, 6), (0, 0), (4, 6), (4, 0)]],
	'O': [arc(2, 3, 2, 3, 0, 360)],
	'P': [[(0, 6), (0, 0), (2.5, 0)] + arc(2.5, 1.6, 1.5, 1.6, -90, 90) + [(0, 3.2)]],
	'Q': [arc(2, 3, 2, 3, 0, 360), [(2.5, 4.5), (4.2, 6.2)]],
	'R': [[(0, 6), (0, 0), (2.5, 0)] + arc(2.5, 1.6, 1.5, 1.6, -90, 90) + [(0, 3.2)], [(2.2, 3.2), (4, 6)]],
	'S': [arc(2, 1.5, 2, 1.5, -30, -270) + arc(2, 4.5, 2, 1.5, -90, 150)[1:]],
	'T': [[(0, 0), (4, 0)], [(2, 0), (2, 6)]],
	'U': [[(0, 0), (0, 4)] + arc(2, 4, 2, 2, 180, 0) + [(4, 0)]],
	'V': [[(0, 0), (2, 6), (4, 0)]],
	'W': [[(0, 0), (1, 6), (2, 2.5), (3, 6), (4, 0)]],
	'X': [[(0, 0), (4, 6)], [(4, 0), (0, 6)]],
	'Y': [[(0, 0), (2, 3), (4, 0)], [(2, 3), (2, 6)]],
	'Z': [[(0, 0), (4, 0), (0, 6), (4, 6)]],
	# Lowercase letters: the x-height is 4 units (y 2 to 6). The descenders of
	# g, j, p, q and y reach 2 units below the baseline (y 8), into the gap
	# under the line.
	'a': [arc(2, 4, 1.9, 2, 0, 360), [(4, 2), (4, 6)]],
	'b': [[(0, 0), (0, 6)], arc(2, 4, 2, 2, 0, 360)],
	'c': [arc(2, 4, 2, 2, -40, -320)],
	'd': [arc(2, 4, 2, 2, 0, 360), [(4, 0), (4, 6)]],
	'e': [[(0, 4)] + arc(2, 4, 2, 2, 0, -320)],
	'f': [[(1.5, 6), (1.5, 1.5)] + arc(3, 1.5, 1.5, 1.5, 180, 300), [(0, 2.5), (3, 2.5)]],
	'g': [arc(2, 4, 2, 2, 0, 360), [(4, 2), (4, 6.5)] + arc(2, 6.5, 2, 1.5, 0, 150)],
	'h': [[(0, 0), (0, 6)], arc(2, 4, 2, 2, 180, 360) + [(4, 6)]],
	'i': [[(2, 2), (2, 6)], arc(2, 0.4, 0.4, 0.4, 0, 360, 8)],
	'j': [[(3, 2), (3, 6.5)] + arc(1.5, 6.5, 1.5, 1.5, 0, 150), arc(3, 0.4, 0.4, 0.4, 0, 360, 8)],
	'k': [[(0, 0), (0, 6)], [(3.5, 2), (0, 4.5)], [(1.3, 3.6), (4, 6)]],
	'l': [[(1, 0), (2, 0), (2, 6)], [(1, 6), (3, 6)]],
	'm': [[(0, 6), (0, 2)], arc(1, 3.2, 1, 1.2, 180, 360) + [(2, 6)], arc(3, 3.2, 1, 1.2, 180, 360) + [(4, 6)]],
	'n': [[(0, 2), (0, 6)], arc(2, 4, 2, 2, 180, 360) + [(4, 6)]],
	'o': [arc(2, 4, 2, 2, 0, 360)],
	'p': [[(0, 2), (0, 8)], arc(2, 4, 2, 2, 0, 360)],
	'q': [arc(2, 4, 2, 2, 0, 360), [(4, 2), (4, 8)]],
	'r': [[(0, 2), (0, 6)], arc(2.5, 4.5, 2.5, 2.5, 180, 285)],
	's': [arc(2, 3, 2, 1, -30, -270) + arc(2, 5, 2, 1, -90, 150)[1:]],
	't': [[(1.5, 0.5), (1.5, 5)] + arc(2.75, 5, 1.25, 1, 180, 60), [(0, 2), (3.5, 2)]],
	'u': [[(0, 2), (0, 4)] + arc(2, 4, 2, 2, 180, 0), [(4, 2), (4, 6)]],
	'v': [[(0, 2), (2, 6), (4, 2)]],
	'w': [[(0, 2), (1, 6), (2, 3.5), (3, 6), (4, 2)]],
	'x': [[(0, 2), (4, 6)], [(4, 2), (0, 6)]],
	'y': [[(0, 2), (0, 4)] + arc(2, 4, 2, 2, 180, 0), [(4, 2), (4, 6.5)] + arc(2, 6.5, 2, 1.5, 0, 150)],
	'z': [[(0, 2), (4, 2), (0, 6), (4, 6)]],
	'/': [[(3.6, 0), (0.4, 6)]],
	'_': [[(0, 6), (4, 6)]],
	'+': [[(2, 1.5), (2, 4.5)], [(0.5, 3), (3.5, 3)]],
	':': [arc(2, 1.5, 0.5, 0.5, 0, 360, 8), arc(2, 4.5, 0.5, 0.5, 0, 360, 8)],
	'-': [[(0.5, 3), (3.5, 3)]],
	'.': [[(2, 6)]],
	'\xb7': [[(2, 3)]],
}


def c_char(ch):
	if ch.isascii() and ch.isprintable() and ch not in "\\'":
		return "'%s'" % ch
	return "'\\x%02x'" % ord(ch)

def main():
	points = []
	index = []
	for ch, strokes in G.items():
		start = len(points)
		for i, stroke in enumerate(strokes):
			if i:
				points.append(None)
			points += [(round(x * 100), round(y * 100)) for x, y in stroke]
		index.append((ch, start, len(points) - start))
	out = ["// Generated by tools/make_stroke_font.py. Do not edit.",
		"// The \"smooth\" text font: strokes as points in hundredths of a unit, in a",
		"// 4 x 6 box (descenders to y 8). STROKE_BREAK ends one stroke and starts",
		"// the next.",
		"",
		"#define STROKE_BREAK INT16_MIN",
		"",
		"static const int16_t stroke_points[] = {"]
	for i in range(0, len(points), 8):
		out.append("\t" + " ".join("STROKE_BREAK, STROKE_BREAK," if p is None else "%d, %d," % p for p in points[i:i + 8]))
	out += ["};", "", "static const struct {", "\tchar ch;", "\tuint16_t start; // the first point in stroke_points", "\tuint16_t count; // points and breaks", "} stroke_glyphs[] = {"]
	for ch, start, count in index:
		out.append("\t{%s, %d, %d}," % (c_char(ch), start, count))
	out += ["};", ""]
	open("src/stroke_font.h", "w").write("\n".join(out))

main()
