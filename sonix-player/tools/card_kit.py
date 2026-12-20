#!/usr/bin/env python3
"""
Makes the personal folders for one player's microSD card: a picture of its
owner on the Music tile, a boot logo that greets them by name, and a
slideshow of photos for the screensaver.

    pip install pillow
    python3 tools/card_kit.py --name Momo --photo momo.jpg \\
        --slideshow family/*.jpg --out kits/Momo [--model R1]

What lands in --out, to copy onto the root of the card:

  Tiles/music.png       the owner's photo in a circle on the Music tile's blob
  Bootlogo/<name>.png   "Hi <name>!" under the photo; pick it in Settings >
                        Appearance > Boot logo
  Screensaver/NN.jpg    each --slideshow photo, fitted to the panel portrait
                        and saved as a baseline JPEG, the only kind the
                        screensaver reads
  Bootlogo/<name> Library.png
                        with --card: a finished portrait picture (a Canva
                        card saved as PNG, say) shown whole as a second boot
                        logo to pick from
  Tiles/<tile>.png      with --cute: an animal on each of the other tiles, so
                        a child tells them apart before reading (owl =
                        audiobooks, bunny = books, bear = read along, chick =
                        the flying game, fox = Game Boy games)
  Tiles/menu.txt        with --menu: the tiles of the main menu, fewer than
                        the usual six, e.g. --menu music,audiobooks,books,
                        flappy_bird (Settings is always added)

Without --photo the boot logo carries the built-in cat instead and the Music
tile keeps its built-in picture, so a kit can be made from a name alone and
the photo added later by running this again.

Then on the player: Settings > Appearance > Tiles > Artwork, the boot logo,
and Settings > Screen > Screensaver > pictures. Music and audiobooks are
copied onto the card as usual.
"""

import argparse
import glob
import os
import sys

try:
    from PIL import Image, ImageDraw, ImageFont, ImageOps
except ImportError:
    sys.exit("needs pillow: pip install pillow")

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BOLD_FONT = os.path.join(REPO_ROOT, "assets", "fonts", "bold.otf")

BUILTIN_CAT = os.path.join(
    os.path.dirname(REPO_ROOT), "sonix-packer", "assets", "R1", "usr", "resource", "sonix", "gui", "tiles", "music.png"
)

PANELS = {"R1": (480, 800), "R3PII": (480, 720)}

ORANGE = (245, 154, 35)
ORANGE_PALE = (249, 196, 124)
INK = (28, 27, 34)
CREAM = (246, 243, 238)


def blob(draw, box, fill):
    """A soft lumpy shape: overlapping ellipses inside `box`."""
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    parts = [
        (0.00, 0.10, 0.70, 0.90),
        (0.25, 0.00, 1.00, 0.75),
        (0.15, 0.30, 0.95, 1.00),
    ]
    for a, b, c, d in parts:
        draw.ellipse((x0 + a * w, y0 + b * h, x0 + c * w, y0 + d * h), fill=fill)


def round_photo(path, diameter):
    """The photo cropped square on its centre, in a circle with a white rim."""
    img = ImageOps.exif_transpose(Image.open(path)).convert("RGB")
    img = ImageOps.fit(img, (diameter, diameter), Image.LANCZOS, centering=(0.5, 0.4))
    mask = Image.new("L", (diameter, diameter), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, diameter - 1, diameter - 1), fill=255)
    rim = 8
    out = Image.new("RGBA", (diameter + 2 * rim, diameter + 2 * rim), (0, 0, 0, 0))
    ImageDraw.Draw(out).ellipse((0, 0, out.width - 1, out.height - 1), fill=(255, 255, 255, 255))
    out.paste(img, (rim, rim), mask)
    return out


def font(size):
    try:
        return ImageFont.truetype(BOLD_FONT, size)
    except OSError:
        return ImageFont.load_default()


def music_tile(photo, out_path):
    """Sized like the built-in hero tile (450 x 310): the player fits it."""
    w, h = 450, 310
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    blob(d, (40, 6, w - 6, h - 20), ORANGE_PALE)
    blob(d, (6, 24, w - 40, h - 4), ORANGE)
    # The photo sits high: the player writes "Music" across the bottom.
    pic = round_photo(photo, 190)
    img.alpha_composite(pic, ((w - pic.width) // 2, 14))
    img.save(out_path)


def boot_logo(photo, name, panel, out_path):
    w, h = panel
    img = Image.new("RGB", (w, h), CREAM)
    d = ImageDraw.Draw(img, "RGBA")
    if photo:
        blob(d, (30, h * 0.16, w - 30, h * 0.16 + 360), ORANGE_PALE + (255,))
        blob(d, (10, h * 0.16 + 30, w - 50, h * 0.16 + 380), ORANGE + (255,))
    if photo:
        pic = round_photo(photo, 280)
        img.paste(pic, ((w - pic.width) // 2, int(h * 0.16) + 50), pic)
    else:
        # No photo yet: the built-in Music cat, which already sits on blobs.
        cat = Image.open(BUILTIN_CAT).convert("RGBA")
        cat = ImageOps.contain(cat, (w - 60, 330), Image.LANCZOS)
        img.paste(cat, ((w - cat.width) // 2, int(h * 0.16) + 30), cat)

    text = f"Hi {name}!"
    size = 72
    while size > 28 and d.textlength(text, font=font(size)) > w - 40:
        size -= 4
    f = font(size)
    tw = d.textlength(text, font=f)
    y = int(h * 0.16) + 430
    d.text(((w - tw) / 2 + 3, y + 3), text, font=f, fill=INK + (170,))
    d.text(((w - tw) / 2, y), text, font=f, fill=INK)
    img.save(out_path)


def card_logo(card, panel, out_path):
    """A finished portrait picture shown whole: the gap above and below it
    takes the colour of the picture's own top and bottom edge."""
    w, h = panel
    img = ImageOps.exif_transpose(Image.open(card)).convert("RGB")
    img = ImageOps.contain(img, (w, h), Image.LANCZOS)
    top = img.getpixel((img.width // 2, 0))
    bottom = img.getpixel((img.width // 2, img.height - 1))
    out = Image.new("RGB", (w, h), top)
    y = (h - img.height) // 2
    ImageDraw.Draw(out).rectangle((0, y + img.height, w, h), fill=bottom)
    out.paste(img, ((w - img.width) // 2, y))
    out.save(out_path)


def slideshow(paths, panel, out_dir):
    """Portrait, panel-sized, baseline JPEG: what the screensaver reads."""
    w, h = panel
    n = 0
    for path in paths:
        try:
            img = ImageOps.exif_transpose(Image.open(path)).convert("RGB")
        except OSError:
            print("skipped, not a picture:", path)
            continue
        # A landscape photo is shown whole on a blurred copy of itself rather
        # than cropped to a sliver.
        if img.width > img.height:
            back = ImageOps.fit(img, (w, h), Image.LANCZOS).resize((w // 8, h // 8)).resize((w, h), Image.LANCZOS)
            front = ImageOps.contain(img, (w, h), Image.LANCZOS)
            back.paste(front, (0, (h - front.height) // 2))
            img = back
        else:
            img = ImageOps.fit(img, (w, h), Image.LANCZOS)
        n += 1
        img.save(os.path.join(out_dir, f"{n:02d}.jpg"), "JPEG", quality=90, progressive=False, optimize=True)
    return n


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--name", required=True)
    ap.add_argument("--photo", help="the owner's photo, for the tile and the boot logo")
    ap.add_argument("--card", help="a finished portrait picture to offer as a second boot logo")
    ap.add_argument("--menu", help="main menu tiles, comma separated, written to Tiles/menu.txt")
    ap.add_argument("--cute", action="store_true",
                    help="an animal picture for each of the other tiles (owl, bunny, bear, chick, fox)")
    ap.add_argument("--slideshow", nargs="*", default=[], help="photos (or globs) for the screensaver")
    ap.add_argument("--out", required=True)
    ap.add_argument("--model", choices=sorted(PANELS), default="R1")
    args = ap.parse_args()

    panel = PANELS[args.model]
    for sub in ("Tiles", "Bootlogo", "Screensaver"):
        os.makedirs(os.path.join(args.out, sub), exist_ok=True)

    if args.photo:
        music_tile(args.photo, os.path.join(args.out, "Tiles", "music.png"))
    if args.cute:
        import cute_tiles  # beside this file
        cute_tiles.write_all(os.path.join(args.out, "Tiles"))
    if args.menu:
        tags = [t.strip() for t in args.menu.split(",") if t.strip()]
        with open(os.path.join(args.out, "Tiles", "menu.txt"), "w") as f:
            f.write("\n".join(tags) + "\n")
    safe = "".join(c for c in args.name if c.isalnum() or c in " -_").strip() or "logo"
    boot_logo(args.photo, args.name, panel, os.path.join(args.out, "Bootlogo", f"{safe}.png"))
    if args.card:
        card_logo(args.card, panel, os.path.join(args.out, "Bootlogo", f"{safe} Library.png"))

    paths = []
    for pattern in args.slideshow:
        paths.extend(sorted(glob.glob(pattern)) or [pattern])
    count = slideshow(paths, panel, os.path.join(args.out, "Screensaver"))
    print(f"{args.name}: tile, boot logo and {count} screensaver pictures in {args.out}")


if __name__ == "__main__":
    main()
