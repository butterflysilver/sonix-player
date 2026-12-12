#!/usr/bin/env python3
"""Downloads a batch of Yoto recordings and builds each Read Along book.

    python3 ra_batch.py urls.txt --pdfs ~/scans --kit ~/kits/Miles

Each line of urls.txt: <pdf stem> <tab> <card id> <tab> <signed audio url>.
The recording lands in <downloads>/<stem>/<card>.aac (kept, so a rerun only
re-times), then ra_book.py runs with the stem's entry from the catalogue
(title, first/last PDF page, cover page). One summary line per book goes to
<downloads>/batch.log: bells found, pages matched, pages timed, and the notes
the aligner printed, so a book that needs a look stands out.

The catalogue is JSON: {"peterpan": {"title": "Peter Pan", "first": 3,
"last": 26, "cover": 1}, ...}; tools/rabooks/catalogue.json lists the kids'
Disney and American Greetings scans.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("urls", help="text file: stem, card id, url (tab separated)")
    ap.add_argument("--catalogue", default=os.path.join(HERE, "rabooks", "catalogue.json"))
    ap.add_argument("--pdfs", default=".", help="folder holding <stem>.pdf")
    ap.add_argument("--downloads", default="radl", help="where the recordings, transcripts and reports go")
    ap.add_argument("--kit", default=os.path.expanduser("~/Downloads/kids-build"),
                    help="the card kit; books land in <kit>/ReadAlong/<title>")
    args = ap.parse_args()

    cat = json.load(open(args.catalogue, encoding="utf-8"))
    os.makedirs(args.downloads, exist_ok=True)
    log_path = os.path.join(args.downloads, "batch.log")

    def log(line):
        print(line, flush=True)
        with open(log_path, "a", encoding="utf-8") as f:
            f.write(line + "\n")

    for raw in open(args.urls, encoding="utf-8"):
        raw = raw.strip()
        if not raw or raw.startswith("#"):
            continue
        stem, card, url = raw.split("\t")
        if stem not in cat:
            log(f"{stem:28s} {card}  SKIPPED: not in the catalogue")
            continue
        entry = cat[stem]
        work = os.path.join(args.downloads, stem)
        os.makedirs(work, exist_ok=True)
        aac = os.path.join(work, f"{card}.aac")
        if not os.path.exists(aac) or os.path.getsize(aac) < 100000:
            try:
                urllib.request.urlretrieve(url.split("#")[0], aac)
            except Exception as e:  # expired link, no network
                log(f"{stem:28s} {card}  DOWNLOAD FAILED: {e}")
                continue
        size = os.path.getsize(aac)
        cmd = [sys.executable, os.path.join(HERE, "ra_book.py"), "--name", entry["title"],
               "--pdf", os.path.join(args.pdfs, stem + ".pdf"), "--audio", aac,
               "--first", str(entry["first"]), "--last", str(entry["last"]), "--cover", str(entry["cover"]),
               "--kit", args.kit]
        env = dict(os.environ, PYTHONIOENCODING="utf-8")
        r = subprocess.run(cmd, capture_output=True, text=True, env=env, encoding="utf-8", errors="replace")
        report = os.path.join(work, "align.txt")
        summary = ""
        if os.path.exists(report):
            lines = open(report, encoding="utf-8").read().splitlines()
            head = [l for l in lines[:6] if not l.startswith(" ")]
            summary = " | ".join(re.sub(r"demo bell \([^)]*\); ", "", l) for l in head)
        status = "ok" if r.returncode == 0 else f"FAILED rc={r.returncode}: {r.stderr.strip()[-300:]}"
        log(f"{stem:28s} {card}  {size / 1e6:5.1f} MB  {status}  :: {summary}")


if __name__ == "__main__":
    main()
