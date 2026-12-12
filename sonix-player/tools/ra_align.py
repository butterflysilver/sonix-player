#!/usr/bin/env python3
"""Times the pages of a scanned read-along book against its recording.

    python ra_align.py --pdf book.pdf --first 3 --last 26 --audio story.aac --out pages.txt
                       [--model base.en] [--truth pages_known.txt] [--report report.txt]

Every story page's OCR text is matched, in order, against the word timings
faster-whisper gives for the recording: 8-word chunks of the page are looked
for in the transcript and the page begins where the earliest of them is
spoken. The tape's own page-turn bells are found by cross-correlating the
demo bell in the intro ("...when you hear this sound") against the whole
recording; a bell belongs to the first page whose words come after it, so a
left-hand page or a picture-only page begins at its bell even when the
narrator is still finishing a song. Writes pages.txt and prints a line per page.
"""
import argparse
import json
import os
import re
import subprocess
import sys

import numpy as np
from rapidfuzz import fuzz

WORD_RE = re.compile(r"[a-z0-9']+")
SR = 16000

FFMPEG = os.environ.get("FFMPEG") or next(
    (p for p in [
        r"C:\Users\jenni\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.1-full_build\bin\ffmpeg.exe",
        "/usr/bin/ffmpeg"] if os.path.exists(p)), "ffmpeg")


def decode_audio(path, sr=SR):
    """The recording as mono float32 at sr, through ffmpeg (faster-whisper's own
    decoder needs a PyAV this machine does not have)."""
    raw = subprocess.run([FFMPEG, "-v", "error", "-i", path, "-f", "f32le", "-ac", "1", "-ar", str(sr), "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, dtype=np.float32).copy()


def norm(text):
    text = text.lower().replace("\u2019", "'").replace("\u2018", "'")
    return WORD_RE.findall(text)


def page_words(pdf, first, last):
    import pymupdf

    doc = pymupdf.open(pdf)
    out = []
    for n in range(first, last + 1):
        text = doc[n - 1].get_text()
        # Script-style books label every line with its speaker ("CHARLIE
        # BROWN:", "LUCY:"); the narrator never reads the labels.
        text = re.sub(r"(?m)^\s*[A-Z][A-Z .'-]{1,30}:\s*", "", text)
        out.append(norm(text))
    return out


def transcribe(audio, model_name, cache):
    if os.path.exists(cache):
        return json.load(open(cache, encoding="utf-8"))
    from faster_whisper import WhisperModel

    model = WhisperModel(model_name, device="cpu", compute_type="int8", cpu_threads=8)
    segments, _ = model.transcribe(decode_audio(audio), language="en", beam_size=5, word_timestamps=True,
                                   condition_on_previous_text=False)
    words = []
    for seg in segments:
        for w in seg.words or []:
            words.append({"w": w.word.strip(), "s": round(w.start, 2), "e": round(w.end, 2)})
    json.dump(words, open(cache, "w", encoding="utf-8"))
    return words


# ---------------------------------------------------------------- bells
def spectrogram(x, sr, win=1024, hop=256):
    nf = 1 + (len(x) - win) // hop
    window = np.hanning(win).astype(np.float32)
    frames = np.lib.stride_tricks.as_strided(x, shape=(nf, win), strides=(x.strides[0] * hop, x.strides[0]))
    spec = np.abs(np.fft.rfft(frames * window, axis=1))
    freqs = np.fft.rfftfreq(win, 1 / sr)
    t = np.arange(nf) * hop / sr
    return t, freqs, spec


def cluster(times, scores, gap):
    out = []
    for tm, sc in sorted(zip(times, scores)):
        if out and tm - out[-1][0] < gap:
            if sc > out[-1][1]:
                out[-1] = (tm, sc)
        else:
            out.append((tm, sc))
    return out


def bell_candidates(t, f, S):
    hi = (f >= 1500) & (f <= 6000)
    lo = (f >= 150) & (f <= 1200)
    e_hi = S[:, hi].sum(axis=1) + 1e-6
    e_lo = S[:, lo].sum(axis=1) + 1e-6
    hs = np.sort(S[:, hi], axis=1)
    peaky = hs[:, -3:].sum(axis=1) / (hs.sum(axis=1) + 1e-6)
    score = (e_hi / (e_lo + e_hi)) * peaky * np.minimum(1.0, e_hi / np.percentile(e_hi, 90))
    k = int(0.25 * SR / 256)
    sm = np.convolve(score, np.ones(k) / k, mode="same")
    thr = np.percentile(sm, 97)
    cand = np.where(sm > thr)[0]
    return cluster(t[cand], sm[cand], gap=2.0)


def find_bells(x, words, thresh):
    """The demo bell sits in the intro, between 'this sound'/'like this' and
    'let's begin'. Its log-spectrogram is matched against the whole file."""
    t, f, S = spectrogram(x, SR)
    logS = np.log1p(S * 50)
    cands = bell_candidates(t, f, S)
    # The demo sound sits in the gap before "let's begin now" (after "...this
    # sound" / "...like this"): the loudest high-band moment in that gap.
    gap_start = gap_end = None
    # "...ring like this. <bell>" or "...this sound. <bell>": the first long
    # silence after the word "this" in the intro holds the demo bell.
    for i, w in enumerate(words[:-1]):
        if w["s"] > 40:
            break
        if norm(w["w"]) in (["this"], ["sound"]) and words[i + 1]["s"] - w["e"] >= 1.0:
            gap_start, gap_end = w["e"], words[i + 1]["s"]
            break
    if gap_start is None:
        wi = next((i for i, w in enumerate(words) if norm(w["w"]) == ["begin"] and w["s"] < 40), None)
        if wi is None:
            return [], cands, None
        li = wi - 1 if wi > 0 and norm(words[wi - 1]["w"]) in (["let's"], ["lets"], ["let"]) else wi
        gap_end = words[li]["s"]
        gap_start = words[li - 1]["e"] if li > 0 else 0.0
        if gap_end - gap_start < 0.8:
            gap_start = max(0.0, gap_end - 6.0)
    hi = (f >= 1500) & (f <= 6000)
    e_hi = S[:, hi].sum(axis=1)
    a0 = np.searchsorted(t, gap_start)
    b0 = np.searchsorted(t, max(gap_start, gap_end - 0.3))
    if b0 - a0 < 10:
        return [], cands, None
    peak = t[a0 + int(np.argmax(e_hi[a0:b0]))]
    d0 = peak - 0.15
    a = np.searchsorted(t, d0)
    b = np.searchsorted(t, d0 + 1.5)
    T = logS[a:b]
    T = T - T.mean()
    T /= np.linalg.norm(T) + 1e-9
    L = b - a
    corr = np.empty(len(t) - L)
    for i in range(len(corr)):
        W = logS[i:i + L]
        W = W - W.mean()
        corr[i] = (W * T).sum() / (np.linalg.norm(W) + 1e-9)
    cand = np.where(corr > thresh)[0]
    found = cluster(t[cand] + 0.15, corr[cand], gap=2.5)
    return [(round(float(tm), 1), float(sc)) for tm, sc in found], cands, (round(d0 + 0.15, 1), round(d0 + 1.65, 1))


# ------------------------------------------------------------- matching
CHUNK = 8


def align(pages, words, min_score=72):
    """Per page: (index of the first spoken word, score, heard text, index of the last).

    Pages are placed left to right. For a page, every 8-word chunk of its text
    is scored against every transcript position in a horizon after the
    previous page (wider when pages before it found nothing). Each hit is a
    candidate start; a candidate is worth its own score plus the scores of the
    other chunks heard after it in order within the page's length, so a line
    that is repeated later in the story (a refrain, a reprise) loses to the
    real position, where the rest of the page follows. Ties go to the earlier
    position.
    """
    tw = [norm(w["w"]) for w in words]
    tw = [t[0] if t else "" for t in tw]
    n = len(tw)
    out = []
    pos = 0
    missed = 0
    for pw in pages:
        if len(pw) < 3:
            out.append((None, 0.0, "", None))
            continue
        chunks = [pw[i:i + CHUNK] for i in range(0, len(pw), CHUNK)]
        if len(chunks[-1]) < 4 and len(chunks) > 1:
            chunks.pop()
        horizon = min(n, pos + 120 + 160 * (missed + 1))
        hits = []  # (chunk index, position, score, chunk length)
        best_any = 0.0
        for ci, ch in enumerate(chunks):
            k = len(ch)
            target = " ".join(ch)
            scores = [fuzz.ratio(target, " ".join(tw[j:j + k])) for j in range(pos, max(pos + 1, horizon - k + 1))]
            best_any = max(best_any, max(scores, default=0.0))
            q = 0
            while q < len(scores):
                if scores[q] >= min_score:
                    end = min(len(scores), q + k)
                    qq = max(range(q, end), key=lambda z: scores[z])
                    hits.append((ci, pos + qq, scores[qq], k))
                    q = qq + k
                else:
                    q += 1
        if not hits:
            out.append((None, best_any, "", None))
            missed += 1
            continue
        span = len(pw) + 16
        best = None
        for ci, j, s, k in hits:
            est = j - ci * CHUNK
            total, first, last = s, j, j + k - 1
            for ci2, j2, s2, k2 in hits:
                if ci2 != ci and est - 4 <= j2 <= est + span and (j2 > j) == (ci2 > ci):
                    total += s2
                    first = min(first, j2)
                    last = max(last, j2 + k2 - 1)
            key = (total, -j)
            if best is None or key > best[0]:
                best = (key, first, s, last)
        _, first, s, last = best
        start = max(pos, first)
        out.append((start, s, " ".join(tw[start:start + CHUNK]), min(n - 1, last)))
        pos = max(start + 2, last - 6)
        missed = 0
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--pdf", required=True)
    ap.add_argument("--first", type=int, required=True)
    ap.add_argument("--last", type=int, required=True)
    ap.add_argument("--audio", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--model", default="base.en")
    ap.add_argument("--truth", help="a known pages.txt to compare against")
    ap.add_argument("--report")
    ap.add_argument("--lead", type=float, default=0.4, help="seconds before the first word that the page turns")
    ap.add_argument("--bell-thresh", type=float, default=0.25)
    args = ap.parse_args()

    pages = page_words(args.pdf, args.first, args.last)
    cache = os.path.splitext(args.audio)[0] + f".{args.model}.words.json"
    words = transcribe(args.audio, args.model, cache)
    x = decode_audio(args.audio)
    duration = len(x) / SR
    bells, cands, demo = find_bells(x, words, 0.2)
    bell_times = [b[0] for b in bells]
    matches = align(pages, words)
    count = len(pages)

    # The text start and end of every page; a page with no text borrows the next page's start.
    tstart = [None] * count
    tend = [None] * count
    for i, (j, score, _, jend) in enumerate(matches):
        if j is not None:
            tstart[i] = words[j]["s"]
            tend[i] = words[jend]["e"]
    # A page's last chunk can match a few words into the next page: a page is
    # over by the time the next page's words start.
    for i in range(count - 1):
        nxt = next((tstart[k] for k in range(i + 1, count) if tstart[k] is not None), None)
        if tend[i] is not None and nxt is not None and tend[i] > nxt - 0.2:
            tend[i] = nxt - 0.2
    borrowed = [None] * count
    for i in range(count - 1, -1, -1):
        borrowed[i] = tstart[i] if tstart[i] is not None else (borrowed[i + 1] if i + 1 < count else None)

    start = [None] * count
    how = [""] * count
    notes = []
    for i in range(count):
        if tstart[i] is not None:
            start[i] = round(max(0.0, tstart[i] - args.lead), 1)
            how[i] = "words"
    # Page 1 turns as "let's begin now" ends.
    begin = next((w for w in words if norm(w["w"]) == ["begin"] and w["s"] < 40), None)
    if begin is not None and tstart[0] is not None and begin["e"] < tstart[0]:
        start[0] = round(begin["e"] + 0.3, 1)
        how[0] = "after 'begin'"
    intro_end = begin["e"] if begin is not None else (demo[1] if demo else 0.0)
    all_bells = [(bt, sc) for bt, sc in bells if bt > intro_end]

    def inside(bt, slack=3.0):
        return any(ts is not None and te is not None and ts + 1.0 < bt < te - slack for ts, te in zip(tstart, tend))

    used = set()
    how_bells = f"{len(all_bells)} bells for {count} pages"
    # 1. The usual book chimes once per spread (every even, left-hand page), a
    #    few once per page. The bell detector's score threshold is book-dependent
    #    (music, loud bells, soft bells), so try the strict thresholds first and
    #    take the first one whose bell count fits a pattern AND whose bells land
    #    where the words say those pages begin.
    patterns = (([2 * k for k in range(1, count // 2 + 1)], "one bell per spread (even pages)"),
                (list(range(2, count + 1)), "one bell per page"))
    options = []
    for thr in (0.6, 0.5, 0.45, 0.4, 0.35, 0.3, 0.25, 0.2):
        for drop_inside in (False, True):
            cand = [bt for bt, sc in all_bells if sc >= thr and not (drop_inside and inside(bt))]
            for full_targets, label in patterns:
                if len(cand) not in (len(full_targets), len(full_targets) - 1):
                    continue
                # One bell may be too soft to hear: try the pattern with each page skipped.
                skips = [None] if len(cand) == len(full_targets) else list(range(len(full_targets)))
                for skip in skips:
                    targets = [t for k, t in enumerate(full_targets) if k != skip]
                    checks = [(bt, tstart[t - 1]) for bt, t in zip(cand, targets) if tstart[t - 1] is not None]
                    agree = sum(1 for bt, ts in checks if -1.0 <= ts - bt <= 15.0)
                    # A bell cannot ring after its own page's words have started,
                    # nor before the previous page's words: one such bell means the
                    # set is wrong (a music hit taken for a bell, a soft bell missed).
                    bad = sum(1 for bt, t in zip(cand, targets)
                              if (tstart[t - 1] is not None and bt > tstart[t - 1] + 3.0)
                              or (tstart[t - 2] is not None and bt < tstart[t - 2] - 1.0))
                    if checks and bad == 0 and agree / len(checks) >= 0.5:
                        miss = f", page {full_targets[skip]}'s bell not heard" if skip is not None else ""
                        desc = f"{label} at score>={thr}{' (bells inside pages dropped)' if drop_inside else ''}: {agree}/{len(checks)} bells agree with the words{miss}"
                        options.append(((skip is None, agree / len(checks), thr), cand, targets, desc))
    # Prefer a full set of bells over one with a bell missing, then the set that
    # agrees best with the words, then the stricter threshold.
    chosen = max(options, key=lambda o: o[0])[1:] if options else None
    if chosen:
        cand, targets, how_bells = chosen
        for bt, page in zip(cand, targets):
            i = page - 1
            if tstart[i] is not None and tstart[i] < bt - 6.0:
                notes.append(f"page {page}: its words ({tstart[i]:.1f}) come well before its bell ({bt:.1f}); kept the words")
                continue
            if tstart[i] is not None and tstart[i] > bt + 45.0:
                # the words "heard" for this page are a later repeat of its line
                notes.append(f"page {page}: its words were heard at {tstart[i]:.1f}, long after its bell ({bt:.1f}); the bell wins and the words are ignored")
                tstart[i] = tend[i] = None
            start[i] = bt
            how[i] = f"bell {bt:.1f}"
            used.add(bt)
        story_bells = cand
    else:
        story_bells = [bt for bt, sc in all_bells if sc >= args.bell_thresh and not inside(bt)]
        # 2. No pattern fits: a bell shortly before a page's first words, after
        #    the previous page has been read, is that page's turn.
        for i in range(1, count):
            if tstart[i] is None:
                continue
            lo = max(x for x in (start[i - 1], tend[i - 1] - 3.0 if tend[i - 1] is not None else None, -1.0) if x is not None)
            near = [bt for bt in story_bells if bt not in used and lo < bt <= tstart[i] + 0.5 and tstart[i] - bt <= 40.0]
            if near:
                bt = max(near)
                used.add(bt)
                start[i] = bt
                how[i] = f"bell {bt:.1f}"
    # 3. A page with no text takes a bell that rings between its neighbours.
    for i in range(1, count):
        if tstart[i] is not None or how[i].startswith("bell"):
            continue
        lo = tend[i - 1] if tend[i - 1] is not None else start[i - 1]
        hi = next((tstart[k] for k in range(i + 1, count) if tstart[k] is not None), duration)
        if lo is None:
            continue
        free = [bt for bt in story_bells if bt not in used and lo - 3.0 <= bt <= hi]
        if free:
            bt = min(free)
            used.add(bt)
            start[i] = bt
            how[i] = f"bell {bt:.1f}"
    unused = [bt for bt in story_bells if bt not in used]
    if unused:
        notes.append("bells not used: " + " ".join(f"{bt:.1f}" for bt in unused))
    # A page with no text starts when the page before it has been read out.
    for i in range(1, count):
        if tstart[i] is None and not how[i].startswith("bell") and tend[i - 1] is not None:
            start[i] = round(tend[i - 1] + 0.6, 1)
            how[i] = "after prev"
    # Monotonic: a page out of order loses its time.
    prev = -1.0
    for i in range(count):
        if start[i] is not None:
            if start[i] <= prev:
                how[i] += " OUT OF ORDER"
                start[i] = None
            else:
                prev = start[i]
    # Fill the rest halfway between neighbours.
    for i in range(count):
        if start[i] is None:
            lo = next((start[k] for k in range(i - 1, -1, -1) if start[k] is not None), None)
            hi = next((start[k] for k in range(i + 1, count) if start[k] is not None), None)
            if lo is not None and hi is not None:
                start[i] = round((lo + hi) / 2, 1)
                how[i] += " filled"

    # Page 1 always has a time: the story starts after the intro.
    if start[0] is None:
        start[0] = round(begin["e"] + 0.3, 1) if begin is not None else (round(demo[1] + 0.5, 1) if demo else 0.0)
        how[0] = "after the intro"
        for i in range(1, count):
            if start[i] is not None:
                break
            hi = next((start[k] for k in range(i + 1, count) if start[k] is not None), None)
            if hi is None:
                break
            start[i] = round((start[i - 1] + hi) / 2, 1)
            how[i] += " filled"
    # Pages after the last timed one (a refrain the words could not place, a
    # last picture page) share the rest of the recording evenly, so the reader
    # still reaches them before "The End".
    last_known = max((i for i in range(count) if start[i] is not None), default=None)
    if last_known is not None and last_known < count - 1:
        n_left = count - 1 - last_known
        step = (duration - 1.0 - start[last_known]) / (n_left + 1)
        if step > 1.0:
            for k in range(1, n_left + 1):
                start[last_known + k] = round(start[last_known] + k * step, 1)
                how[last_known + k] += " spread to the end"

    truth = {}
    if args.truth:
        for line in open(args.truth, encoding="utf-8"):
            m = re.match(r"\s*(\d+)\s+([\d.]+)", line)
            if m:
                truth[int(m.group(1))] = float(m.group(2))

    lines = [f"duration {duration:.1f} s, {len(words)} words; demo bell {demo}; {len(bells)} bell candidates: " +
             " ".join(f"{bt:.1f}@{sc:.2f}" for bt, sc in bells), how_bells] + notes
    diffs = []
    for i in range(count):
        j, score, heard, _ = matches[i]
        s = f"{start[i]:7.1f}" if start[i] is not None else "  -----"
        line = f"{i + 1:2d} {s}  {how[i]:16s} score {score:5.1f}  {heard[:48]:48s}"
        if not heard:
            line += " text: " + " ".join(pages[i][:7])
        if (i + 1) in truth and start[i] is not None:
            d = start[i] - truth[i + 1]
            diffs.append(abs(d))
            line += f"  truth {truth[i + 1]:6.1f} diff {d:+5.1f}"
        lines.append(line)
    if diffs:
        lines.insert(1, f"vs truth: mean |diff| {np.mean(diffs):.1f} s, max {np.max(diffs):.1f} s, within 2 s: {sum(d <= 2 for d in diffs)}/{len(diffs)}")
    missing = sum(1 for t in start if t is None)
    weak = sum(1 for m in matches if m[0] is None)
    lines.insert(1, f"pages {count}: {weak} without a text match, {missing} without a time")

    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(f"# page number, then the second of the recording it begins at (ra_align.py, {args.model}).\n")
        f.write(f"# bells heard at: {' '.join(f'{b:.1f}' for b in bell_times)}\n")
        for i in range(count):
            if start[i] is not None:
                f.write(f"{i + 1} {start[i]}\n")
    text = "\n".join(lines)
    print(text)
    if args.report:
        open(args.report, "w", encoding="utf-8", newline="\n").write(text + "\n")


if __name__ == "__main__":
    main()
