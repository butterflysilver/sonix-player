"""Find the page-turn chimes in a Disney read-along tape.

usage: python3 chimes.py story.wav [--template T0 T1] [--thresh X]

Mono WAV in. Prints candidate chime times. Two passes:
  1. tonal-bell detector: frames whose spectrum has a few strong narrow peaks
     above 1.5 kHz and little speech-band energy, sustained with decay.
  2. if --template is given (seconds of a known chime, e.g. the demo one in
     the intro), cross-correlate its log-spectrogram against the whole file
     and report the peaks instead.
"""
import sys
import wave

import numpy as np


def load(path):
    w = wave.open(path, "rb")
    sr = w.getframerate()
    n = w.getnframes()
    raw = w.readframes(n)
    ch = w.getnchannels()
    x = np.frombuffer(raw, dtype=np.int16).astype(np.float32) / 32768.0
    if ch > 1:
        x = x.reshape(-1, ch).mean(axis=1)
    return sr, x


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


def main():
    path = sys.argv[1]
    args = sys.argv[2:]
    template = None
    thresh = None
    if "--template" in args:
        i = args.index("--template")
        template = (float(args[i + 1]), float(args[i + 2]))
    if "--thresh" in args:
        thresh = float(args[args.index("--thresh") + 1])

    sr, x = load(path)
    t, f, S = spectrogram(x, sr)
    logS = np.log1p(S * 50)

    if template is None:
        hi = (f >= 1500) & (f <= 6000)
        lo = (f >= 150) & (f <= 1200)
        e_hi = S[:, hi].sum(axis=1) + 1e-6
        e_lo = S[:, lo].sum(axis=1) + 1e-6
        # peakiness: top-3 bins share of the high band
        hs = np.sort(S[:, hi], axis=1)
        peaky = hs[:, -3:].sum(axis=1) / (hs.sum(axis=1) + 1e-6)
        score = (e_hi / (e_lo + e_hi)) * peaky * np.minimum(1.0, e_hi / np.percentile(e_hi, 90))
        # smooth over ~0.25 s
        k = int(0.25 * sr / 256)
        sm = np.convolve(score, np.ones(k) / k, mode="same")
        thr = thresh if thresh is not None else np.percentile(sm, 97)
        cand = np.where(sm > thr)[0]
        found = cluster(t[cand], sm[cand], gap=2.0)
        print(f"# bell-detector: {len(found)} candidates, threshold {thr:.3f} (duration {t[-1]:.1f} s)")
        for tm, sc in found:
            print(f"{tm:8.2f}  {sc:.3f}")
    else:
        a = np.searchsorted(t, template[0])
        b = np.searchsorted(t, template[1])
        T = logS[a:b]
        T = T - T.mean()
        T /= np.linalg.norm(T) + 1e-9
        L = b - a
        corr = np.empty(len(t) - L)
        for i in range(len(corr)):
            W = logS[i:i + L]
            W = W - W.mean()
            corr[i] = (W * T).sum() / (np.linalg.norm(W) + 1e-9)
        thr = thresh if thresh is not None else max(0.35, np.percentile(corr, 99.5))
        cand = np.where(corr > thr)[0]
        found = cluster(t[cand], corr[cand], gap=2.0)
        print(f"# template {template[0]:.2f}-{template[1]:.2f}s: {len(found)} matches over {thr:.3f} (duration {t[-1]:.1f} s)")
        for tm, sc in found:
            print(f"{tm:8.2f}  {sc:.3f}")


if __name__ == "__main__":
    main()
