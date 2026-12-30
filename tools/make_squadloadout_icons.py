# travnik: build the Squad Loadout panel-button STI icons from the source PNGs.
#
# The engine loads button images as indexed, ETRLE-compressed STCI ("STI")
# files with one sub-image per button state. This script packs a set of
# fully-opaque PNGs into a single STI whose sub-images are, in order:
#   [0] raised (the *_off PNG)   [1] sunken (the *_on PNG)   [2] disabled
# The panel maps the resting image to the sunken sub-image, the held image to
# the raised one and the disabled image to the grayed sub-image, so the buttons
# rest sunken, flip raised while pressed and dim out when unavailable.
#
# The output palette is taken verbatim from the standard interface button
# sheet (INTERFACE\Sector_Inventory_Buttons.sti), so the panel buttons use the
# exact same 256-colour palette as the sector-inventory buttons. Every source
# PNG colour already exists in that palette and is mapped to its exact index.
#
# The ETRLE run format and the STCI header layout are taken from the engine
# itself (Standard Gaming Platform/imgfmt.h and Utils/STIConvert.cpp):
#   * transparent run byte = 0x80 | length (index 0 is the transparent index)
#   * non-transparent run byte = length, followed by that many palette indices
#   * each scan line ends with a 0 length byte
#   * 64-byte header, 256*3 palette (R,G,B), 16-byte sub-image table, image data
#
# Usage:
#   python tools/make_squadloadout_icons.py --src <dir with the source PNGs>
#
# Requires Pillow (PIL). The source PNGs (reload_on/off.png, all_reload_on/off.png)
# are NOT tracked in the repository; pass their directory via --src. Output STIs
# go to GameDirectory/Data/Interface.

import argparse
import os
import struct
import sys

try:
    from PIL import Image
except ImportError:  # pragma: no cover
    print("Pillow (PIL) is required to run this tool.", file=sys.stderr)
    sys.exit(1)

STCI_HEADER_SIZE = 64
STCI_SUBIMAGE_SIZE = 16
COMPRESS_TRANSPARENT = 0x80
COMPRESS_RUN_LIMIT = 0x7F
TCI = 0x00  # transparent palette index

# travnik: STCI_ETRLE_COMPRESSED | STCI_INDEXED | STCI_TRANSPARENT
STCI_FLAGS = 0x0020 | 0x0008 | 0x0001


def read_sti_palette(path):
    """Read the 256-colour palette (list of (r,g,b)) from an STI file."""
    with open(path, "rb") as f:
        b = f.read()
    if b[:4] != b"STCI":
        raise RuntimeError("%s is not an STI file" % path)
    cols = struct.unpack_from("<I", b, 24)[0]
    return [(b[64 + i * 3], b[64 + i * 3 + 1], b[64 + i * 3 + 2]) for i in range(cols)]


def etrle_row(row):
    """ETRLE-compress one scan line of palette indices (engine-compatible)."""
    out = bytearray()
    i = 0
    n = len(row)
    while i < n:
        value = row[i]
        j = i + 1
        while j < n and row[j] == value and (j - i) < COMPRESS_RUN_LIMIT:
            j += 1
        run = j - i
        if value == TCI:
            out.append(COMPRESS_TRANSPARENT | run)
        else:
            out.append(run)
            out.extend(row[i:j])
        i = j
    out.append(0)  # close the scan line
    return bytes(out)


def etrle_image(indices, width, height):
    data = bytearray()
    for y in range(height):
        data.extend(etrle_row(indices[y * width:(y + 1) * width]))
    return bytes(data)


def build_sti(out_path, palette, states):
    """states: list of (width, height, [(r,g,b), ...]) in sub-image order."""
    color_to_index = {c: i for i, c in enumerate(palette)}

    width, height = states[0][0], states[0][1]

    sub_data = []
    for w, h, pixels in states:
        indices = []
        for c in pixels:
            idx = color_to_index.get(c)
            if idx is None:
                raise RuntimeError("colour %s is not in the reference palette" % (c,))
            indices.append(idx)
        sub_data.append(etrle_image(indices, w, h))

    total_data = sum(len(d) for d in sub_data)

    header = bytearray()
    header += b"STCI"
    header += struct.pack("<I", width * height * len(states))  # uiOriginalSize
    header += struct.pack("<I", total_data)                    # uiStoredSize
    header += struct.pack("<I", 0)                             # uiTransparentValue
    header += struct.pack("<I", STCI_FLAGS)                    # fFlags
    header += struct.pack("<H", height)                        # usHeight
    header += struct.pack("<H", width)                         # usWidth
    header += struct.pack("<I", 256)                           # uiNumberOfColours
    header += struct.pack("<H", len(states))                   # usNumberOfSubImages
    header += struct.pack("<BBB", 8, 8, 8)                     # red/green/blue depth
    header += b"\x00" * 11                                     # cIndexedUnused
    header += struct.pack("<B", 8)                             # ubDepth
    header += struct.pack("<I", 0)                             # uiAppDataSize
    header += b"\x00" * 15                                     # cUnused
    assert len(header) == STCI_HEADER_SIZE, len(header)

    # travnik: STCIPaletteElement stores R,G,B in that order.
    pal_bytes = bytearray()
    for color in palette:
        pal_bytes += bytes((color[0], color[1], color[2]))
    assert len(pal_bytes) == 256 * 3

    sub_table = bytearray()
    offset = 0
    for d in sub_data:
        sub_table += struct.pack("<IIhhHH", offset, len(d), 0, 0, height, width)
        offset += len(d)

    with open(out_path, "wb") as f:
        f.write(header)
        f.write(pal_bytes)
        f.write(sub_table)
        for d in sub_data:
            f.write(d)

    print("wrote %s (%d subimages, %d bytes)" % (out_path, len(states), os.path.getsize(out_path)))


def load_rgb(path, size):
    im = Image.open(path).convert("RGB")
    if im.size != (size, size):
        raise RuntimeError("%s is %dx%d, expected %dx%d" % (path, im.size[0], im.size[1], size, size))
    px = im.load()
    return [px[x, y] for y in range(size) for x in range(size)]


def dim_gray(pixels, palette):
    """Desaturated, darkened copy of the sunken frame (the disabled state),
    snapped to the nearest colours of the shared interface palette so the
    grayed sub-image stays inside that palette."""
    cache = {}

    def nearest(c):
        hit = cache.get(c)
        if hit is not None:
            return hit
        best = None
        best_d = None
        for p in palette:
            d = (c[0] - p[0]) ** 2 + (c[1] - p[1]) ** 2 + (c[2] - p[2]) ** 2
            if best_d is None or d < best_d:
                best_d = d
                best = p
        cache[c] = best
        return best

    out = []
    for (r, g, b) in pixels:
        lum = (r * 299 + g * 587 + b * 114) // 1000
        v = int(lum * 0.5)
        out.append(nearest((v, v, v)))
    return out


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--src", required=True,
                        help="directory containing the source PNGs (reload_on/off.png, all_reload_on/off.png)")
    parser.add_argument("--size", type=int, default=28)
    parser.add_argument("--out", default=None)
    args = parser.parse_args()

    here = os.path.dirname(os.path.abspath(__file__))
    data_interface = os.path.abspath(os.path.join(here, "..", "GameDirectory", "Data", "Interface"))
    out_dir = os.path.abspath(args.out) if args.out else data_interface

    src_dir = os.path.abspath(args.src)
    if not os.path.isdir(src_dir):
        print("source directory does not exist: %s" % src_dir, file=sys.stderr)
        sys.exit(1)

    size = args.size

    # travnik: reuse the exact interface button palette so the panel buttons
    # match the sector-inventory buttons.
    palette = read_sti_palette(os.path.join(data_interface, "Sector_Inventory_Buttons.sti"))
    if len(palette) != 256:
        raise RuntimeError("reference palette has %d colours, expected 256" % len(palette))

    jobs = [
        ("SquadLoadout_Reload.sti", "reload_off.png", "reload_on.png"),
        ("SquadLoadout_ReloadAll.sti", "all_reload_off.png", "all_reload_on.png"),
    ]

    for out_name, off_name, on_name in jobs:
        # travnik: sub-image 0 = raised (the *_off PNG), sub-image 1 = sunken
        # (the *_on PNG), sub-image 2 = disabled (dimmed sunken). The panel shows
        # the sunken one at rest, the raised one while held and the grayed one
        # when the action is unavailable.
        raised_px = load_rgb(os.path.join(src_dir, off_name), size)
        sunken_px = load_rgb(os.path.join(src_dir, on_name), size)
        gray_px = dim_gray(sunken_px, palette)
        build_sti(os.path.join(out_dir, out_name), palette,
                  [(size, size, raised_px), (size, size, sunken_px), (size, size, gray_px)])


if __name__ == "__main__":
    main()
