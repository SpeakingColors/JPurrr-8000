#!/usr/bin/env python3
"""Regenerate every app icon of JPurrr-8000 from assets/icon/jpurrr-8000.svg. Needs Python 3, Pillow and rsvg-convert.

    python3 tools/make_icons.py            write all files
    python3 tools/make_icons.py --check    only report whether the committed files are up to date

The drawing is the Studio 87 cat head with its detuned copies on a rounded dark tile. assets/icon/cat-mark.svg is the same
head without the tile (the one in the window). The scaling is written into the numbers of both files, because JUCE does not
move gradients along with a <g transform>.

Files written (all committed, CI does not run this script):
  assets/icon/jpurrr-8000-1024.png            master for Linux, Windows and the web
  assets/icon/jpurrr-8000-macos-1024.png      same artwork on Apple's icon grid (transparent margin, soft shadow)
  assets/icon/jpurrr-8000-256.png             window icon (embedded into the Linux standalone)
  installer/windows/jpurrr-8000.ico           16 24 32 48 64 128 256 (BMP up to 128, PNG at 256)
  installer/macos/jpurrr-8000.icns            16 to 1024 with @2x (PNG entries, written by hand, no iconutil needed)
  installer/linux/icons/hicolor/...           16 22 24 32 48 64 128 256 512 PNG plus scalable svg
  docs/favicon.png, docs/apple-touch-icon.png web page icons
"""
import io
import os
import struct
import subprocess
import sys

from PIL import Image, ImageChops, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SVG = os.path.join(ROOT, "assets/icon/jpurrr-8000.svg")


def render(size, apple=False):
    m = 0 if not apple else round(size * (100 / 1024 if size >= 128 else 0.04))
    n = size - 2 * m
    big = Image.open(io.BytesIO(subprocess.run(["rsvg-convert", "-w", str(n * 2), "-h", str(n * 2), SVG], check=True, capture_output=True).stdout)).convert("RGBA")
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    tile = big.resize((n, n), Image.LANCZOS)
    if apple and size >= 256:                       # soft drop shadow like Apple's own icons
        a = Image.new("L", (size, size), 0)
        a.paste(tile.getchannel("A"), (m, m + int(0.011 * size)))
        a = a.filter(ImageFilter.GaussianBlur(0.012 * size)).point(lambda v: int(v * 0.38))
        out.putalpha(a)
    layer = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    layer.paste(tile, (m, m))
    return Image.alpha_composite(out, layer)


# ---- container formats -----------------------------------------------------------------------------
def png_bytes(im):
    b = io.BytesIO()
    im.save(b, "PNG", optimize=True)
    return b.getvalue()


def ico_bytes(images):
    """Classic ICO: 32 bit BMP entries up to 128 px (works with every Windows resource compiler), PNG at 256."""
    blobs = []
    for im in images:
        w, h = im.size
        if w >= 256:
            blobs.append(png_bytes(im))
            continue
        px = im.convert("RGBA").load()
        xor = bytearray()
        for y in range(h - 1, -1, -1):
            for x in range(w):
                r, g, b, a = px[x, y]
                xor += bytes((b, g, r, a))
        stride = ((w + 31) // 32) * 4
        andm = bytearray()
        for y in range(h - 1, -1, -1):
            row = bytearray(stride)
            for x in range(w):
                if px[x, y][3] <= 5:
                    row[x // 8] |= 0x80 >> (x % 8)
            andm += row
        hdr = struct.pack("<IiiHHIIiiII", 40, w, h * 2, 1, 32, 0, len(xor) + len(andm), 0, 0, 0, 0)
        blobs.append(hdr + bytes(xor) + bytes(andm))
    out = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    for im, blob in zip(images, blobs):
        w, h = im.size
        out += struct.pack("<BBBBHHII", w % 256, h % 256, 0, 0, 1, 32, len(blob), offset)
        offset += len(blob)
    return out + b"".join(blobs)


ICNS_TYPES = [  # (type, pixel size)  names follow what iconutil writes
    ("icp4", 16), ("icp5", 32), ("icp6", 64), ("ic07", 128), ("ic08", 256), ("ic09", 512), ("ic10", 1024),
    ("ic11", 32), ("ic12", 64), ("ic13", 256), ("ic14", 512),
]


def icns_bytes(images_by_size):
    body = b""
    for t, px in ICNS_TYPES:
        data = png_bytes(images_by_size[px])
        body += t.encode("ascii") + struct.pack(">I", 8 + len(data)) + data
    return b"icns" + struct.pack(">I", 8 + len(body)) + body


# ---- comparing (for --check) -------------------------------------------------------------------------
# PNG compression differs between Pillow / zlib versions, so files are compared by their pixels, not their bytes.
def decoded(rel, data):
    """List of Pillow images inside a generated file (None for text files)."""
    if rel.endswith(".png"):
        return [Image.open(io.BytesIO(data)).convert("RGBA")]
    if rel.endswith(".icns"):
        out, i = [], 8
        while i < len(data):
            n = struct.unpack(">I", data[i + 4:i + 8])[0]
            out.append(Image.open(io.BytesIO(data[i + 8:i + n])).convert("RGBA"))
            i += n
        return out
    if rel.endswith(".ico"):
        ico = Image.open(io.BytesIO(data))
        return [ico.ico.getimage(sz).convert("RGBA") for sz in sorted(ico.info["sizes"])]
    return None


def same(rel, old, new):
    if old is None:
        return False
    if old == new:
        return True
    a, b = decoded(rel, old), decoded(rel, new)
    if a is None or b is None or len(a) != len(b):
        return False
    for x, y in zip(a, b):
        if x.size != y.size or max(hi for _, hi in ImageChops.difference(x, y).getextrema()) > 3:
            return False
    return True


# ---- writing -------------------------------------------------------------------------------------
def main():
    check = "--check" in sys.argv
    files = {}

    def put(rel, data):
        files[rel] = data

    full = {s: render(s) for s in (16, 22, 24, 32, 48, 64, 128, 256, 512, 1024)}
    mac = {s: render(s, apple=True) for s in (16, 32, 64, 128, 256, 512, 1024)}
    svg = open(SVG, "rb").read()

    put("assets/icon/jpurrr-8000-1024.png", png_bytes(full[1024]))
    put("assets/icon/jpurrr-8000-macos-1024.png", png_bytes(mac[1024]))
    put("assets/icon/jpurrr-8000-256.png", png_bytes(full[256]))
    put("installer/windows/jpurrr-8000.ico", ico_bytes([full[s] if s in full else render(s) for s in (16, 24, 32, 48, 64, 128, 256)]))
    put("installer/macos/jpurrr-8000.icns", icns_bytes(mac))
    for s in (16, 22, 24, 32, 48, 64, 128, 256, 512):
        put("installer/linux/icons/hicolor/%dx%d/apps/jpurrr-8000.png" % (s, s), png_bytes(full[s]))
    put("installer/linux/icons/hicolor/scalable/apps/jpurrr-8000.svg", svg)
    put("docs/favicon.png", png_bytes(render(64)))
    put("docs/apple-touch-icon.png", png_bytes(render(180).convert("RGB")))

    stale = 0
    for rel, data in sorted(files.items()):
        path = os.path.join(ROOT, rel)
        old = open(path, "rb").read() if os.path.exists(path) else None
        if check:
            if not same(rel, old, data):
                print("out of date:", rel)
                stale += 1
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if old != data:
            with open(path, "wb") as fh:
                fh.write(data)
            print("wrote", rel)
    if check:
        print("icons are up to date" if not stale else "%d file(s) out of date, run tools/make_icons.py" % stale)
        return 1 if stale else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
