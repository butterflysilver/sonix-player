#!/usr/bin/env python3
"""One read-along book, start to finish: time the pages, render them, make the MP3.

    python ra_book.py --name "Peter Pan" --pdf peterpan.pdf --audio story.aac
                      [--first 3 --last 26 --cover 1] [--kit Downloads/kids-build] [--work radl/peterpan]

Runs ra_align.py (pages.txt + report), readalong_book.py (480x480 pages, cover)
and ffmpeg (story.mp3, 44.1 kHz stereo 128 kbps). The book lands in
<kit>/ReadAlong/<name>/; the report is printed and kept beside the audio.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ALIGN = os.path.join(HERE, "ra_align.py")
BOOK = os.path.join(HERE, "readalong_book.py")

sys.path.insert(0, HERE)
from ra_align import FFMPEG  # noqa: E402


def run(cmd, **kw):
    print("+", " ".join(os.path.basename(c) if i == 0 else c for i, c in enumerate(cmd)), flush=True)
    return subprocess.run(cmd, check=True, **kw)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--name", required=True)
    ap.add_argument("--pdf", required=True)
    ap.add_argument("--audio", required=True)
    ap.add_argument("--first", type=int, default=3)
    ap.add_argument("--last", type=int, default=26)
    ap.add_argument("--cover", type=int, default=1)
    ap.add_argument("--kit", default=os.path.expanduser("~/Downloads/kids-build"))
    ap.add_argument("--work", help="folder for pages.txt, the report and the MP3 (default: beside the audio)")
    args = ap.parse_args()

    work = args.work or os.path.dirname(os.path.abspath(args.audio))
    os.makedirs(work, exist_ok=True)
    times = os.path.join(work, "pages.txt")
    report = os.path.join(work, "align.txt")
    mp3 = os.path.join(work, "story.mp3")
    env = dict(os.environ, PYTHONIOENCODING="utf-8")

    run([sys.executable, ALIGN, "--pdf", args.pdf, "--first", str(args.first), "--last", str(args.last),
         "--audio", args.audio, "--out", times, "--report", report], env=env)
    if not os.path.exists(mp3) or os.path.getmtime(mp3) < os.path.getmtime(args.audio):
        run([FFMPEG, "-v", "error", "-y", "-i", args.audio, "-ac", "2", "-ar", "44100", "-b:a", "128k", mp3])
    run([sys.executable, BOOK, "--name", args.name, "--pdf", args.pdf, "--first", str(args.first),
         "--last", str(args.last), "--cover", str(args.cover), "--audio", mp3, "--times", times,
         "--out", args.kit], env=env)
    book = os.path.join(args.kit, "ReadAlong", args.name)
    total = sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(book) for f in fs)
    print(f"{args.name}: {total / 1e6:.1f} MB in {book}")


if __name__ == "__main__":
    main()
