#!/usr/bin/env python3
# Renders the README images in docs/ with the firmware's drawing code. Run it
# from the project folder after changing how the clock looks:
#	python3 tools/make_docs.py
#
# It builds tools/render_frame.c with src/draw.c for this computer (needs gcc),
# renders 720p frames and writes them as PNG files in the captured colours.
# It also writes the colour palette as an SVG file.
import os
import struct
import subprocess
import tempfile
import zlib

# The colours of the settings "Colour" and "Background", in the order of
# "Colour". The firmware sends them at half brightness. These are the RGB
# values an MS2109 USB capture device shows: the same in all three video
# modes. Capture them again after changing the video output.
COLOURS = {
	"grey": (0x8b, 0x8b, 0x8b),
	"red": (0x9f, 0x00, 0x00),
	"green": (0x00, 0x99, 0x00),
	"blue": (0x00, 0x00, 0xa5),
	"yellow": (0x8b, 0x90, 0x00),
	"cyan": (0x00, 0x94, 0x90),
	"magenta": (0x99, 0x00, 0x9a),
	"black": (0x00, 0x00, 0x00),
}

# The grey level of lit pixels in the grey on black images.
GREY = COLOURS["grey"][0]

# Layouts, as in draw_layout_t.
DIGITAL, FACE, FACE_DIGITS, FACE_DIGITS_MIRRORED = 0, 1, 2, 4


def build(folder):
	exe = os.path.join(folder, "render_frame")
	subprocess.run(["gcc", "-O1", "-DVIDEO_720P=1", "-Isrc", "-o", exe, "tools/render_frame.c", "src/draw.c", "-lm"], check=True)
	return exe


def render(exe, layout=DIGITAL, digits=0, font=0, face=0, title="", time="21:33:27", date="2026-12-04", zone="Europe/Berlin=60", label=""):
	"""Returns a frame: width, height and one bytes object per row, 1 bit per pixel."""
	pbm = subprocess.run([exe, str(layout), str(digits), str(font), str(face), title, time, date, zone, label], check=True, capture_output=True).stdout
	header, size, pixels = pbm.split(b"\n", 2)
	w, h = map(int, size.split())
	return w, h, [pixels[y * w // 8:(y + 1) * w // 8] for y in range(h)]


def lit(row, x):
	return row[x // 8] & (0x80 >> (x % 8))


def content_rows(*frames):
	"""The first and last row with a lit pixel in any of the frames."""
	rows = [y for y in range(frames[0][1]) if any(any(f[2][y]) for f in frames)]
	return rows[0], rows[-1]


def write_png(path, rows, w=None):
	"""Writes rows of 1-bit pixels as an 8-bit grey PNG file, w pixels wide
	(default: all pixels of the rows)."""
	w = w or len(rows[0]) * 8
	raw = bytearray()
	for row in rows:
		raw.append(0)  # filter type: none
		raw += bytes(GREY if lit(row, x) else 0 for x in range(w))

	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

	with open(path, "wb") as f:
		f.write(b"\x89PNG\r\n\x1a\n")
		f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, len(rows), 8, 0, 0, 0, 0)))
		f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
		f.write(chunk(b"IEND", b""))


def write_rgb_png(path, w, h, pixels):
	"""Writes an RGB PNG file from a bytes object with 3 bytes per pixel."""
	raw = bytearray()
	for y in range(h):
		raw.append(0)  # filter type: none
		raw += pixels[y * w * 3:(y + 1) * w * 3]

	def chunk(kind, data):
		return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)

	with open(path, "wb") as f:
		f.write(b"\x89PNG\r\n\x1a\n")
		f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
		f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
		f.write(chunk(b"IEND", b""))


def colour_grid(tiles, columns):
	"""Frames in colour, each at half size, in a grid. A tile is a frame, a
	foreground and a background colour. Each output pixel mixes 2 x 2 frame
	pixels, so the half size keeps the edges smooth."""
	fw, fh = tiles[0][0][0] // 2, tiles[0][0][1] // 2
	rows_n = (len(tiles) + columns - 1) // columns
	w, h = fw * columns, fh * rows_n
	out = bytearray(w * h * 3)
	for n, (frame, fg, bg) in enumerate(tiles):
		ox, oy = (n % columns) * fw, (n // columns) * fh
		fg_rgb, bg_rgb = COLOURS[fg], COLOURS[bg]
		rows = frame[2]
		for y in range(fh):
			r0, r1 = rows[2 * y], rows[2 * y + 1]
			for x in range(fw):
				on = sum(1 for r in (r0, r1) for xx in (2 * x, 2 * x + 1) if lit(r, xx))
				i = ((oy + y) * w + ox + x) * 3
				for c in range(3):
					out[i + c] = (fg_rgb[c] * on + bg_rgb[c] * (4 - on)) // 4
	return w, h, out


def write_palette_svg(path, columns=4):
	"""Writes a swatch for each colour, with its name and RGB value."""
	sw, sh, gap, label_h = 160, 90, 20, 44
	rows_n = (len(COLOURS) + columns - 1) // columns
	w = columns * sw + (columns + 1) * gap
	h = rows_n * (sh + label_h) + (rows_n + 1) * gap
	out = [
		'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d" font-family="DejaVu Sans, Arial, sans-serif" font-size="14">' % (w, h, w, h),
		'<style>@media (prefers-color-scheme: dark) { .bg { fill: #0d1117; } .name { fill: #e6edf3; } .rgb { fill: #9da7b3; } }</style>',
		'<rect width="%d" height="%d" fill="#fff" class="bg"/>' % (w, h),
	]
	for n, (name, rgb) in enumerate(COLOURS.items()):
		x = gap + (n % columns) * (sw + gap)
		y = gap + (n // columns) * (sh + label_h + gap)
		cx = x + sw // 2
		hex_rgb = "#%02x%02x%02x" % rgb
		out.append('<rect x="%d" y="%d" width="%d" height="%d" fill="%s" stroke="#888" stroke-width="1"/>' % (x, y, sw, sh, hex_rgb))
		out.append('<text x="%d" y="%d" text-anchor="middle" font-weight="bold" fill="#222" class="name">%s</text>' % (cx, y + sh + 19, name))
		out.append('<text x="%d" y="%d" text-anchor="middle" fill="#444" class="rgb">%s</text>' % (cx, y + sh + 37, hex_rgb))
	out.append("</svg>")
	with open(path, "w") as f:
		f.write("\n".join(out) + "\n")


def crop(rows, x0, x1):
	"""Cuts columns x0 to x1 (exclusive) out of 1-bit rows."""
	out = []
	for row in rows:
		packed = bytearray((x1 - x0 + 7) // 8)
		for x in range(x0, x1):
			if lit(row, x):
				packed[(x - x0) // 8] |= 0x80 >> ((x - x0) % 8)
		out.append(bytes(packed))
	return out


def stacked(frames, margin):
	"""The frames one above the other, each cut to the rows with content plus a margin."""
	first, last = content_rows(*frames)
	h = frames[0][1]
	top, bottom = max(0, first - margin), min(h, last + 1 + margin)
	return [row for f in frames for row in f[2][top:bottom]]


def centered(frame, margin):
	"""The frame cut to its content plus a margin: centered on the screen from
	left to right, so the lines sit as on the display, with the same margin
	above and below. Returns the rows and the width in pixels."""
	w, h, rows = frame
	first, last = content_rows(frame)
	cols = [x for x in range(w) if any(lit(rows[y], x) for y in range(first, last + 1, 2))]
	half = max(w // 2 - cols[0], cols[-1] + 1 - w // 2) + margin
	return crop(rows[max(0, first - margin):min(h, last + 1 + margin)], w // 2 - half, w // 2 + half), 2 * half


def main():
	with tempfile.TemporaryDirectory() as folder:
		exe = build(folder)
		write_png("docs/screenshot.png", *centered(render(exe, time="15:57:47", date="2026-12-03"), 60))
		for name, layout in (("digital", DIGITAL), ("analogue", FACE), ("both", FACE_DIGITS_MIRRORED)):
			write_png("docs/screenshot-%s.png" % name, render(exe, layout, title="Test Room 1")[2])
		write_png("docs/digit-styles.png", stacked([render(exe, digits=d, title=t, time="12:47:38", date="-") for d, t in ((0, "SQUARE"), (1, "POINTED"))], 40))
		tiles = [(render(exe, FACE_DIGITS, title="%s on %s" % (fg, bg)), fg, bg) for fg, bg in (("yellow", "blue"), ("green", "black"), ("black", "cyan"), ("magenta", "black"))]
		write_rgb_png("docs/colours.png", *colour_grid(tiles, 2))
		write_palette_svg("docs/colour-palette.svg")
		tiles = [(render(exe, FACE, face=n, title=name), "grey", "black") for n, name in enumerate(("classic", "numbers", "station", "minimal"))]
		write_rgb_png("docs/face-styles.png", *colour_grid(tiles, 2))
		tiles = [(render(exe, font=f, title=t, time="12:47:38", date="2026-12-06", label="WAITING FOR GPS FIX"), "grey", "black") for f, t in ((0, "Typography: pixel"), (1, "Typography: dots"), (2, "Typography: smooth"), (3, "Typography: italic"))]
		write_rgb_png("docs/text-fonts.png", *colour_grid(tiles, 2))


main()
