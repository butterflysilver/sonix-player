#!/usr/bin/env python3
"""
Draws the artwork for the "Artwork" tile style: a black cat on a pair of
coloured blobs for every tile of the main menu and the section pages.

The pictures are PNGs the player loads at runtime from
usr/resource/sonix/gui/tiles/<tile tag>.png, so building the player does not
need this script. Re-run it only to change the drawings:

    pip install cairosvg pillow
    python3 tools/tile_art.py            # writes both assets trees
    python3 tools/tile_art.py --preview  # also writes tiles-preview.png here

The tile captions are not in the pictures: the player draws them over the art
in the interface's language. Everything here is original artwork made of
plain shapes, so it can be changed freely.

Three shapes of picture, after the three layouts of the Artwork style
(gridpage.c):

  hero    the main menu's Music tile, across the screen
  banner  the Music page's tiles, one per row
  square  every other tile, two per row

They are drawn at about the size they are shown at on the 480 pixel wide
panels; the player only ever shrinks them to fit.
"""

import io
import math
import os
import random
import sys

try:
    import cairosvg
    from PIL import Image
except ImportError:
    sys.exit("needs cairosvg and pillow: pip install cairosvg pillow")

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACKER_ASSETS = os.path.join(os.path.dirname(REPO_ROOT), "sonix-packer", "assets")
MODELS = ["R1", "R3PII"]
OUT_SUBDIR = os.path.join("usr", "resource", "sonix", "gui", "tiles")

SIZES = {
    "hero": (450, 310),
    "banner": (450, 210),
    "square": (220, 210),
}

INK = "#1c1b22"  # the cats
WHITE = "#ffffff"

# (front blob, back blob)
PALETTE = {
    "orange": ("#f59a23", "#f9c47c"),
    "blue": ("#2d6ae6", "#8db0f4"),
    "purple": ("#7a4fe0", "#bca8f1"),
    "green": ("#55c444", "#a6e298"),
    "teal": ("#1fa3c6", "#8fd6e8"),
    "pink": ("#e64f8b", "#f3a8c5"),
    "red": ("#e2483c", "#f2a29b"),
    "yellow": ("#f0b928", "#f7dc8f"),
    "indigo": ("#4b55d6", "#a5abef"),
    "mint": ("#25b896", "#93e0cd"),
}

# tile tag -> (shape, colour, cats). Cats are drawn in the order given; see
# CATS below for the poses.
TILES = {
    # main menu
    "music": ("hero", "orange", ["headphones"]),
    "streaming": ("square", "pink", ["peek"]),
    "wireless": ("square", "teal", ["sit_right"]),
    "audiobooks": ("square", "purple", ["loaf"]),
    "more": ("square", "teal", ["box"]),
    "settings": ("square", "blue", ["yarn"]),
    # the Music page
    "artists": ("banner", "blue", ["loaf_left", "stretch_right"]),
    "albums": ("banner", "purple", ["sit_left", "peek_right"]),
    "music_all_tracks": ("banner", "green", ["hang_left", "crouch_right"]),
    "music_album_artists": ("banner", "teal", ["stretch_left", "sit_right"]),
    "music_genres": ("banner", "pink", ["peek_left", "loaf_right"]),
    "music_year": ("banner", "yellow", ["crouch_left", "hang_right"]),
    "favourites": ("banner", "red", ["sit_left", "sit_right_heart"]),
    "music_most_played": ("banner", "orange", ["headphones_left", "loaf_right"]),
    "playlists": ("banner", "indigo", ["loaf_left", "peek_right"]),
    "music_browse": ("banner", "mint", ["box_left", "stretch_right"]),
    # Streaming
    "tidal": ("square", "indigo", ["sit_right"]),
    "qobuz": ("square", "blue", ["peek"]),
    "radio": ("square", "orange", ["headphones_small"]),
    "podcasts": ("square", "purple", ["loaf"]),
    # Wireless
    "wi_fi": ("square", "teal", ["peek"]),
    "bluetooth": ("square", "blue", ["sit_right"]),
    "airplay": ("square", "indigo", ["loaf"]),
    "transfer": ("square", "green", ["box"]),
    "sonixlink": ("square", "pink", ["stretch"]),
    "dlna": ("square", "yellow", ["crouch"]),
    # More
    "dac": ("square", "orange", ["sit_right"]),
    "gearboy": ("square", "green", ["crouch"]),
    "books": ("square", "purple", ["loaf"]),
    "file_explorer": ("square", "mint", ["box"]),
    "flappy_bird": ("square", "yellow", ["peek"]),
    "metronome": ("square", "red", ["stretch"]),
    # Audiobooks
    "audiobook_library": ("square", "purple", ["loaf"]),
    "audiobook_series": ("square", "indigo", ["peek"]),
    "audiobook_authors": ("square", "blue", ["sit_right"]),
    "audiobook_continue": ("square", "orange", ["stretch"]),
}

# ---------------------------------------------------------------------------
# blobs
# ---------------------------------------------------------------------------


def blob_path(cx, cy, rx, ry, seed, points=10, wobble=0.16):
    """A smooth closed organic shape inside the rx x ry ellipse at cx, cy."""
    rnd = random.Random(seed)
    phases = [rnd.uniform(0, 2 * math.pi) for _ in range(4)]
    amps = [wobble * rnd.uniform(0.5, 1.0) / (k + 1) for k in range(4)]
    pts = []
    for i in range(points):
        t = 2 * math.pi * i / points
        r = 1.0 + sum(a * math.sin((k + 2) * t + p) for k, (a, p) in enumerate(zip(amps, phases)))
        r *= rnd.uniform(0.93, 1.03)
        pts.append((r * math.cos(t), r * math.sin(t)))
    # Fitted to the ellipse's box, a little inside it, so no blob runs off the
    # picture whatever its wobble (the curve bulges slightly past its points).
    x0, x1 = min(p[0] for p in pts), max(p[0] for p in pts)
    y0, y1 = min(p[1] for p in pts), max(p[1] for p in pts)
    pts = [
        (cx - rx * 0.94 + (x - x0) / (x1 - x0) * rx * 1.88, cy - ry * 0.94 + (y - y0) / (y1 - y0) * ry * 1.88)
        for x, y in pts
    ]
    # Catmull-Rom through the points, as cubic Beziers.
    d = f"M{pts[0][0]:.1f},{pts[0][1]:.1f}"
    n = len(pts)
    for i in range(n):
        p0, p1, p2, p3 = pts[i - 1], pts[i], pts[(i + 1) % n], pts[(i + 2) % n]
        c1 = (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6)
        d += f" C{c1[0]:.1f},{c1[1]:.1f} {c2[0]:.1f},{c2[1]:.1f} {p2[0]:.1f},{p2[1]:.1f}"
    return d + " Z"


def blobs(w, h, colour, seed):
    front, back = PALETTE[colour]
    out = []
    # The pale one behind, pushed up and to the right, then the full colour.
    out.append(
        f'<path d="{blob_path(w * 0.53, h * 0.47, w * 0.45, h * 0.44, seed + 1)}" fill="{back}" opacity="0.85"/>'
    )
    out.append(f'<path d="{blob_path(w * 0.47, h * 0.53, w * 0.45, h * 0.44, seed)}" fill="{front}"/>')
    return "\n".join(out)


# ---------------------------------------------------------------------------
# cats, each drawn in a 100 x 100 box with its feet on y = 96
# ---------------------------------------------------------------------------


def eyes(x1, x2, y, r=4.6, look=0.0):
    s = ""
    for x in (x1, x2):
        s += f'<circle cx="{x}" cy="{y}" r="{r}" fill="{WHITE}"/>'
        s += f'<circle cx="{x + look}" cy="{y + 0.4}" r="{r * 0.48}" fill="{INK}"/>'
    return s


def head(cx, cy, r=15, ear=1.0):
    """A round head with two pointed ears."""
    e = r * ear
    left = f"M{cx - r * 0.95},{cy - r * 0.15} L{cx - r * 0.85},{cy - r - e * 0.75} L{cx - r * 0.15},{cy - r * 0.8} Z"
    right = f"M{cx + r * 0.95},{cy - r * 0.15} L{cx + r * 0.85},{cy - r - e * 0.75} L{cx + r * 0.15},{cy - r * 0.8} Z"
    return (
        f'<path d="{left}" fill="{INK}" stroke="{INK}" stroke-width="2" stroke-linejoin="round"/>'
        f'<path d="{right}" fill="{INK}" stroke="{INK}" stroke-width="2" stroke-linejoin="round"/>'
        f'<ellipse cx="{cx}" cy="{cy}" rx="{r * 1.08}" ry="{r}" fill="{INK}"/>'
    )


def tail(d, width=7):
    return f'<path d="{d}" fill="none" stroke="{INK}" stroke-width="{width}" stroke-linecap="round"/>'


def whisker_lines(lines):
    return "".join(
        f'<path d="{d}" fill="none" stroke="{WHITE}" stroke-width="2" stroke-linecap="round"/>' for d in lines
    )


def cat_sit():
    """Sitting, three-quarters, tail curled round the side."""
    body = "M28,96 C18,96 17,72 27,57 C35,45 52,43 61,52 C72,63 78,82 72,96 Z"
    return (
        tail("M70,93 C92,94 96,72 86,62 C81,57 76,60 78,64")
        + f'<path d="{body}" fill="{INK}"/>'
        + head(44, 38, 17)
        + eyes(38, 51, 38)
        + whisker_lines(["M41,96 L43,84", "M49,96 L49,85"])
    )


def cat_loaf():
    """Lying down, paws tucked, head to the left."""
    body = "M20,96 C8,96 10,70 30,66 C48,62 80,62 90,74 C97,83 94,96 84,96 Z"
    return (
        tail("M86,94 C70,99 50,99 40,95", 6)
        + f'<path d="{body}" fill="{INK}"/>'
        + head(28, 66, 15)
        + eyes(22, 34, 66, 4.2)
        + f'<ellipse cx="24" cy="95" rx="7" ry="3.2" fill="{INK}"/>'
        + whisker_lines(["M18,95 L18,92", "M22,96 L22,93"])
    )


def cat_peek():
    """Head and front paws over an edge at y = 96."""
    return (
        head(50, 74, 20, 1.1)
        + eyes(42, 58, 73, 5.4)
        + f'<ellipse cx="32" cy="95" rx="9" ry="6" fill="{INK}"/>'
        + f'<ellipse cx="68" cy="95" rx="9" ry="6" fill="{INK}"/>'
        + whisker_lines(["M29,97 L29,93", "M33,97 L33,93", "M67,97 L67,93", "M71,97 L71,93"])
    )


def cat_stretch():
    """The play bow: chest down, back end up, tail high."""
    body = "M14,96 C10,88 18,80 30,80 C45,80 55,58 72,52 C84,48 92,58 90,72 L88,96 L80,96 L78,80 C64,86 46,92 34,96 Z"
    return (
        tail("M86,56 C92,40 86,26 94,18", 6)
        + f'<path d="{body}" fill="{INK}"/>'
        + head(20, 76, 13)
        + eyes(15, 25, 76, 3.8)
        + f'<path d="M2,96 L30,96" stroke="{INK}" stroke-width="7" stroke-linecap="round"/>'
    )


def cat_crouch():
    """Low and ready to pounce, seen from the side."""
    body = "M22,92 C20,74 36,66 56,66 C76,66 88,74 88,86 C88,93 84,96 78,96 L30,96 C25,96 22,95 22,92 Z"
    return (
        tail("M86,80 C98,72 97,58 90,54", 6)
        + f'<path d="{body}" fill="{INK}"/>'
        + head(24, 74, 14)
        + eyes(18, 29, 74, 4.2, -1.2)
        + whisker_lines(["M30,96 L32,90", "M70,96 L70,90"])
    )


def cat_hang():
    """Hanging by the front claws from the top edge, tail swinging below."""
    body = "M38,22 C30,30 30,58 38,72 C44,80 58,80 62,70 C68,56 68,32 60,22 Z"
    return (
        f'<path d="M36,8 L40,26 M62,8 L58,26" stroke="{INK}" stroke-width="8" stroke-linecap="round"/>'
        + whisker_lines(["M33,4 L35,10", "M37,3 L38,9", "M61,3 L60,9", "M65,4 L63,10"])
        + tail("M50,76 C50,90 36,92 30,86", 6)
        + f'<path d="{body}" fill="{INK}"/>'
        + head(50, 30, 15)
        + eyes(44, 56, 31, 4.2)
    )


def cat_box():
    """Peering out of a cardboard box."""
    return (
        head(50, 56, 17)
        + eyes(43, 57, 55, 4.8)
        + f'<path d="M22,66 L78,66 L74,96 L26,96 Z" fill="{INK}"/>'
        + f'<path d="M22,66 L8,56 L30,52 L40,66 Z" fill="{INK}" stroke="{WHITE}" stroke-width="2" stroke-linejoin="round"/>'
        + f'<path d="M78,66 L94,56 L72,52 L62,66 Z" fill="{INK}" stroke="{WHITE}" stroke-width="2" stroke-linejoin="round"/>'
        + f'<path d="M22,66 L78,66" stroke="{WHITE}" stroke-width="2"/>'
    )


def cat_yarn():
    """Lying with a ball of yarn."""
    return (
        cat_loaf()
        + f'<circle cx="8" cy="88" r="8" fill="{INK}"/>'
        + f'<path d="M3,84 C7,88 11,90 14,92 M3,90 C7,86 11,84 14,85" stroke="{WHITE}" stroke-width="1.5" fill="none"/>'
        + f'<path d="M14,92 C20,98 26,90 32,95" stroke="{INK}" stroke-width="2" fill="none"/>'
    )


def cat_headphones(notes=True):
    """The sitting cat with headphones on, and music notes about it."""
    s = cat_sit()
    s += f'<path d="M25,38 C25,12 63,12 63,38" fill="none" stroke="{WHITE}" stroke-width="4.5" stroke-linecap="round"/>'
    s += f'<rect x="20" y="31" width="9" height="16" rx="4.5" fill="{WHITE}"/>'
    s += f'<rect x="59" y="31" width="9" height="16" rx="4.5" fill="{WHITE}"/>'
    if notes:
        s += note(78, 22, 1.0) + note(90, 36, 0.8) + note(10, 18, 0.7)
    return s


def note(x, y, k):
    return (
        f'<g transform="translate({x},{y}) scale({k})">'
        f'<ellipse cx="0" cy="10" rx="5" ry="3.8" transform="rotate(-20 0 10)" fill="{INK}"/>'
        f'<path d="M4,9 L4,-8 L10,-5" fill="none" stroke="{INK}" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"/>'
        "</g>"
    )


def heart(x, y, k):
    return (
        f'<path transform="translate({x},{y}) scale({k})" d="M0,4 C-6,-4 -14,4 0,14 C14,4 6,-4 0,4 Z" fill="{WHITE}"/>'
    )


POSES = {
    "sit": cat_sit,
    "loaf": cat_loaf,
    "peek": cat_peek,
    "stretch": cat_stretch,
    "crouch": cat_crouch,
    "hang": cat_hang,
    "box": cat_box,
    "yarn": cat_yarn,
    "headphones": cat_headphones,
}


def place(svg, x, y, size, flip=False):
    """The 100-unit cat drawing at x, y (top left), size pixels square."""
    k = size / 100.0
    if flip:
        return f'<g transform="translate({x + size},{y}) scale({-k},{k})">{svg}</g>'
    return f'<g transform="translate({x},{y}) scale({k})">{svg}</g>'


def cats_for(shape, names, w, h):
    out = []
    for name in names:
        base, _, where = name.partition("_")
        extra = ""
        if name == "sit_right_heart":
            base, where, extra = "sit", "right", "heart"
        if name == "headphones_small":
            base, where = "headphones", ""
        art = POSES[base]()
        if extra == "heart":
            art += heart(80, 16, 1.0) + heart(92, 32, 0.6)

        if shape == "hero":
            out.append(place(art, w * 0.5 - h * 0.39, h * 0.0, h * 0.78))
        elif shape == "banner":
            size = h * 0.64
            # The cats sit on the blob's left and right flanks, low on the
            # left, high on the right, as on a sticker sheet.
            if where == "left":
                if base == "hang":
                    out.append(place(art, w * 0.07, h * 0.02, size))
                else:
                    out.append(place(art, w * 0.03, h * 0.36, size, flip=base in ("stretch",)))
            else:
                if base == "hang":
                    out.append(place(art, w * 0.70, h * 0.02, size))
                else:
                    out.append(place(art, w * 0.97 - size, h * 0.10, size, flip=base in ("loaf", "crouch")))
        else:  # square
            size = w * 0.62
            if base in ("peek",):
                out.append(place(art, w * 0.5 - size / 2, h * 0.02, size))
            else:
                out.append(place(art, w * 0.5 - size / 2, h * 0.04, size, flip=where == "right"))
    return "\n".join(out)


def svg_for(tag, shape, colour, names):
    w, h = SIZES[shape]
    seed = sum(ord(c) for c in tag)
    body = blobs(w, h, colour, seed) + "\n" + cats_for(shape, names, w, h)
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">{body}</svg>'


def render(tag):
    shape, colour, names = TILES[tag]
    w, h = SIZES[shape]
    # Drawn at twice the size and shrunk, for smoother edges than cairo's own.
    png = cairosvg.svg2png(bytestring=svg_for(tag, shape, colour, names).encode(), output_width=w * 2, output_height=h * 2)
    return Image.open(io.BytesIO(png)).convert("RGBA").resize((w, h), Image.LANCZOS)


def main():
    images = {tag: render(tag) for tag in TILES}
    for model in MODELS:
        out_dir = os.path.join(PACKER_ASSETS, model, OUT_SUBDIR)
        os.makedirs(out_dir, exist_ok=True)
        for tag, img in images.items():
            img.save(os.path.join(out_dir, tag + ".png"), optimize=True)
        print(f"{len(images)} tiles -> {out_dir}")

    if "--preview" in sys.argv:
        cols = 4
        cell = (460, 320)
        rows = (len(images) + cols - 1) // cols
        sheet = Image.new("RGBA", (cols * cell[0], rows * cell[1]), (245, 243, 240, 255))
        for i, (tag, img) in enumerate(images.items()):
            sheet.alpha_composite(img, ((i % cols) * cell[0] + 5, (i // cols) * cell[1] + 5))
        path = os.path.join(os.getcwd(), "tiles-preview.png")
        sheet.save(path)
        print("preview ->", path)


if __name__ == "__main__":
    main()
