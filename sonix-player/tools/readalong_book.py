#!/usr/bin/env python3
"""Makes a Read Along book folder for the card from a scanned book and its recording.

    pip install pymupdf pillow
    python3 readalong_book.py --name "101 Dalmatians" --pdf 101dalmatians.pdf \
        --first 3 --last 26 --cover 1 --audio story.mp3 --times pages.txt --out kits/Miles

Writes  <out>/ReadAlong/<name>/cover.jpg, pages/01.jpg ..., story.<ext>, pages.txt.

--pdf with --first/--last picks the story pages of the scan (the page numbers
the PDF viewer shows); --cover is the PDF page for the shelf picture. Instead
of a PDF, --images takes the page pictures in order (files or globs).

--times is the page timing file, copied in as pages.txt: one line per page,
the page number and the second of the recording where that page begins,
e.g. "2 35.4". Pages without a line turn only by hand. To find the seconds,
play the recording and note the time at each bell, or run readalong_chimes.py
on a WAV of it. --audio is copied unchanged (MP3, M4A, AAC, OGG, FLAC, WAV).
"""
import argparse
import glob
import os
import shutil
import sys

from PIL import Image

SIZE = 480  # the R1 screen's width: the page is shown square at this size


def fit(im, out_path):
    im = im.convert("RGB")
    im.thumbnail((SIZE, SIZE), Image.LANCZOS)
    page = Image.new("RGB", (SIZE, SIZE), (20, 20, 24))
    page.paste(im, ((SIZE - im.width) // 2, (SIZE - im.height) // 2))
    # Baseline JPEG: the player does not decode progressive ones.
    page.save(out_path, "JPEG", quality=88, optimize=True, progressive=False)


def pdf_page(doc, number):
    import fitz  # PyMuPDF

    page = doc[number - 1]
    zoom = SIZE * 2 / max(page.rect.width, page.rect.height)
    pix = page.get_pixmap(matrix=fitz.Matrix(zoom, zoom), alpha=False)
    return Image.frombytes("RGB", (pix.width, pix.height), pix.samples)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--name", required=True, help="the book's name, as the shelf shows it")
    ap.add_argument("--pdf", help="the scanned book")
    ap.add_argument("--first", type=int, help="PDF page of story page 1")
    ap.add_argument("--last", type=int, help="PDF page of the last story page")
    ap.add_argument("--cover", type=int, help="PDF page of the cover (default: none, page 1 stands in)")
    ap.add_argument("--images", nargs="*", default=[], help="page pictures in order, instead of --pdf")
    ap.add_argument("--audio", required=True, help="the recording")
    ap.add_argument("--times", help="page timing file (pages.txt)")
    ap.add_argument("--out", required=True, help="the kit folder; the book goes under ReadAlong/<name>")
    args = ap.parse_args()

    book = os.path.join(args.out, "ReadAlong", args.name)
    pages_dir = os.path.join(book, "pages")
    os.makedirs(pages_dir, exist_ok=True)

    count = 0
    if args.pdf:
        if not (args.first and args.last):
            sys.exit("--pdf needs --first and --last")
        import fitz

        doc = fitz.open(args.pdf)
        for n in range(args.first, args.last + 1):
            count += 1
            fit(pdf_page(doc, n), os.path.join(pages_dir, f"{count:02d}.jpg"))
        if args.cover:
            fit(pdf_page(doc, args.cover), os.path.join(book, "cover.jpg"))
    else:
        files = []
        for pattern in args.images:
            hits = sorted(glob.glob(pattern))
            files.extend(hits if hits else [pattern])
        if not files:
            sys.exit("give --pdf or --images")
        for path in files:
            count += 1
            fit(Image.open(path), os.path.join(pages_dir, f"{count:02d}.jpg"))

    ext = os.path.splitext(args.audio)[1].lower() or ".mp3"
    shutil.copyfile(args.audio, os.path.join(book, "story" + ext))
    if args.times:
        shutil.copyfile(args.times, os.path.join(book, "pages.txt"))
    print(f"{book}: {count} pages, story{ext}{', pages.txt' if args.times else ' (no timings: pages turn by hand)'}")


if __name__ == "__main__":
    main()
