"""SONG: a track's stems made into SF-000 chips and an arrangement of them, to play the song live on SF-000.

Wiley, Dec 8 2026: "Would it be possible to create a tool that can take a track, split it into stems if it's not
already split, and attempt to create snapshots for SF-000 that closely resemble a selected point in the track? ...
This would include the sequencer notes." / "also the goal would be to produce a series of snapshots so i can play
live my older songs on the sf-000" / "they're just audio stems."

What it does, from the stems (Ableton's four, or one file a part):
  the grid    the tempo (or the one given) and where bar 1 is;
  the notes   each drum stem's hits, as steps of KICK, CLOSED HAT, OPEN HAT, CLAP and PERC (the drum stem is taken apart
              by NMF: the few sounds it is made of, and when each is struck), with velocity and ratchets; the bass's and
              the lead's notes, with their gates;
  the parts   where the song changes (four bars at least), each part a chip: every lane's pattern, as short as it
              repeats (a bar, two, four, eight); a part the same as one before it is the same chip;
  the song    the parts in a line, with their bars: an arrangement.

It writes SONG.sfsong (dropped on SF-000's window: the chips go into the library and the song is a new arrangement)
and SONG.txt (what it heard, to read). A chip holds the notes; it leaves the sounds alone: imported, the song plays on
whatever the rig has (a lane the song does not use is given no steps). Matching the sounds is to come.

Only numpy, scipy and soundfile (what the analysis is made with). Run: ./start.sh --song FOLDER [--bpm 120]
"""
from __future__ import annotations

import json
import math
import re
import time
from pathlib import Path

import numpy as np
import scipy.signal as ss
import soundfile as sf

SR = 22050                 # what it listens at
HOP = 128                  # ~5.8 ms a frame
VERSION = 1

# SF-000's lanes (Rig.h), in the order the session file keeps them; the octave a new step has
LANES = ["kick", "closed_hat", "open_hat", "clap", "perc", "bass", "rumble", "lead", "chord", "pad", "voice"]
OCTAVE = {"kick": 3, "closed_hat": 3, "open_hat": 3, "clap": 3, "perc": 3, "bass": 1, "rumble": 3, "lead": 3, "chord": 3, "pad": 3, "voice": 3}
DRUMS = ["kick", "closed_hat", "open_hat", "clap", "perc"]

# what a file is, by its name (Ableton's stem separation names them "... (Drums).aif" and so on)
ROLES = [
    ("drums", r"\bdrum|\(drums\)|\bbeat|\bdrm"),
    ("kick", r"\bkick|\bbd\b|\bbassdrum"),
    ("closed_hat", r"closed.?hat|\bch\b|\bhh\b|\bhat"),
    ("open_hat", r"open.?hat|\boh\b"),
    ("clap", r"\bclap|\bsnare|\bsd\b"),
    ("perc", r"\bperc|\btom|\brim|\bshaker|\bconga"),
    ("rumble", r"\brumble"),
    ("bass", r"\bbass|\(bass\)|\bsub\b"),
    ("vocals", r"\bvocal|\(vocals\)|\bvox|\bvoice"),
    ("chord", r"\bchord|\bstab"),
    ("pad", r"\bpad|\bdrone|\batmos"),
    ("lead", r"\blead|\bacid|\bsynth|\bmelod|\barp|\(others\)|\bother"),
]
AUDIO = {".wav", ".aif", ".aiff", ".flac", ".ogg"}


def say(*w):
    print(*w, flush=True)


# ------------------------------------------------------------------------------------------------ reading
def role_of(name: str) -> str | None:
    n = name.lower()
    for role, rx in ROLES:
        if re.search(rx, n):
            return role
    return None


def find_stems(path: Path) -> dict[str, Path]:
    """The stems: a folder of them (looked through, a level or two down), or an Ableton set (the files it names, where
    they are now: beside it, in its project's Samples)."""
    files: list[Path] = []
    if path.is_dir():
        files = [p for p in sorted(path.rglob("*")) if p.suffix.lower() in AUDIO and p.is_file()]
    elif path.suffix.lower() == ".als":
        import gzip
        import xml.etree.ElementTree as ET
        raw = path.read_bytes()
        root = ET.fromstring(gzip.decompress(raw) if raw[:2] == b"\x1f\x8b" else raw)       # (a set is gzipped XML; a plain one is read too)
        for fr in root.iter("FileRef"):
            for key in ("Path", "RelativePath"):
                e = fr.find(key)
                if e is None or not e.get("Value"):
                    continue
                p = Path(e.get("Value"))
                for cand in (p, path.parent / p, *path.parent.rglob(p.name)):
                    if cand.suffix.lower() in AUDIO and cand.is_file():
                        files.append(cand)
                        break
    else:
        files = [path]
    stems: dict[str, Path] = {}
    for f in files:
        r = role_of(f.stem)
        if r and r not in stems:
            stems[r] = f
    return stems


def load(path: Path) -> np.ndarray:
    y, sr = sf.read(str(path), dtype="float32", always_2d=True)
    y = y.mean(axis=1)
    if sr != SR:
        g = math.gcd(int(sr), SR)
        y = ss.resample_poly(y, SR // g, int(sr) // g).astype(np.float32)
    return y


# ------------------------------------------------------------------------------------------------ spectra
def stft_mag(y: np.ndarray, n_fft=2048) -> np.ndarray:
    """Frame k is centred on sample k·HOP (so a frame's time is when what it hears is)."""
    _, _, Z = ss.stft(np.pad(y, (n_fft // 2, 0)), fs=SR, nperseg=n_fft, noverlap=n_fft - HOP, boundary=None, padded=True)
    return np.abs(Z).astype(np.float32)


def mel_bank(n_fft=1024, n_mels=64, fmin=20.0, fmax=11000.0) -> tuple[np.ndarray, np.ndarray]:
    def hz2mel(f): return 2595.0 * np.log10(1.0 + f / 700.0)
    def mel2hz(m): return 700.0 * (10 ** (m / 2595.0) - 1.0)
    pts = mel2hz(np.linspace(hz2mel(fmin), hz2mel(fmax), n_mels + 2))
    freqs = np.linspace(0, SR / 2, n_fft // 2 + 1)
    W = np.zeros((n_mels, len(freqs)), np.float32)
    for i in range(n_mels):
        lo, c, hi = pts[i], pts[i + 1], pts[i + 2]
        W[i] = np.clip(np.minimum((freqs - lo) / (c - lo + 1e-9), (hi - freqs) / (hi - c + 1e-9)), 0, None)
    return W, pts[1:-1]


def nmf(V: np.ndarray, k: int, iters=200, seed=0) -> tuple[np.ndarray, np.ndarray]:
    """V ≈ W·H, KL divergence, multiplicative updates (Lee and Seung)."""
    rng = np.random.default_rng(seed)
    m, n = V.shape
    W = rng.random((m, k), dtype=np.float32) + 0.1
    H = rng.random((k, n), dtype=np.float32) + 0.1
    eps = 1e-9
    for _ in range(iters):
        WH = W @ H + eps
        H *= (W.T @ (V / WH)) / (W.sum(axis=0)[:, None] + eps)
        WH = W @ H + eps
        W *= ((V / WH) @ H.T) / (H.sum(axis=1)[None, :] + eps)
        s = W.sum(axis=0) + eps
        W /= s; H *= s[:, None]
    return W, H


# ------------------------------------------------------------------------------------------------ the grid
def onset_env(y: np.ndarray) -> np.ndarray:
    S = stft_mag(y, 1024)
    L = np.log1p(100.0 * S)
    flux = np.maximum(0.0, np.diff(L, axis=1, prepend=L[:, :1])).sum(axis=0)
    return flux / (flux.max() + 1e-9)


def find_grid(y: np.ndarray, bpm: float | None) -> tuple[float, float]:
    """The tempo (between 90 and 160, or as given) and where the first beat is, in seconds."""
    env = onset_env(y)
    fps = SR / HOP
    if not bpm:
        env0 = env - env.mean()
        ac = np.correlate(env0[: int(fps * 60)], env0[: int(fps * 60)], mode="full")[len(env0[: int(fps * 60)]) - 1:]
        best, bestv = 120.0, -1e9
        for b in np.arange(90.0, 160.01, 0.05):
            lag = 60.0 / b * fps
            v = sum(np.interp(lag * m, np.arange(len(ac)), ac) for m in (1, 2, 4, 8)) / 4
            if v > bestv:
                best, bestv = b, v
        bpm = round(best * 20) / 20                 # (to a twentieth: a set's tempo is a round number, or near one)
        if abs(bpm - round(bpm)) < 0.15:
            bpm = float(round(bpm))
    beat = 60.0 / bpm
    # the phase of the beat: where the low end's onsets fall (the kick: the hats are on the offbeats), folded on it
    low = ss.sosfilt(ss.butter(4, 150, "lowpass", fs=SR, output="sos"), y)
    env = onset_env(low)
    t = np.arange(len(env)) / fps
    bins = 200
    h, _ = np.histogram(t % beat, bins=bins, range=(0, beat), weights=env ** 2)
    h = np.convolve(np.r_[h, h, h], np.ones(5) / 5, mode="same")[bins:2 * bins]
    phase = (np.argmax(h) / bins) * beat
    if phase > beat - 0.04:
        phase -= beat
    phase = max(0.0, phase - 0.006) if phase > 0.045 else 0.0   # (a set exported from Live starts on the grid: an onset found under 45 ms after it is that)
    return float(bpm), float(phase)


# ------------------------------------------------------------------------------------------------ hits
def peaks_at_steps(act: np.ndarray, t0: float, step: float, n: int, rise_frac=0.3, sub=True):
    """Each step's hit from an activation (a rise in it near the step): strength (0: none) and whether a second hit came
    half a step on (a ratchet)."""
    fps = SR / HOP
    a = ss.lfilter([1.0], [1.0, -0.5], act)              # (a little smoothing)
    diff = np.maximum(0.0, np.diff(a, prepend=a[0]))
    pos = diff[diff > 0]
    scale = np.percentile(pos, 99.5) if pos.size else 1.0
    out = np.zeros(n, np.float32); rat = np.zeros(n, np.int32)
    for i in range(n):
        c = t0 + i * step
        lo, hi = int((c - 0.025) * fps), int((c + 0.045) * fps)
        if hi <= 0 or lo >= len(diff):
            continue
        lo = max(lo, 0)
        r = diff[lo:hi].sum()
        if r > rise_frac * scale:
            out[i] = r
            if sub:
                # a second hit half a step on: a rise as big as the first, after the first had fallen away
                lo2, hi2 = int((c + step / 2 - 0.015) * fps), int((c + step / 2 + 0.03) * fps)
                m1 = a[lo:hi].max() if hi > lo else 0.0
                gap = a[int((c + 0.03) * fps): max(int((c + 0.03) * fps) + 1, lo2)]
                if 0 <= lo2 < len(diff) and diff[lo2:hi2].sum() > max(rise_frac * scale, 0.9 * r) and gap.size and gap.min() < 0.3 * m1 \
                        and a[lo2:hi2].max() > 0.8 * m1:
                    rat[i] = 2
    return out, rat


def velocities(strength: np.ndarray) -> np.ndarray:
    on = strength > 0
    if not on.any():
        return np.zeros_like(strength)
    ref = np.percentile(strength[on], 95)
    v = np.where(on, np.clip(0.25 + 0.75 * np.sqrt(strength / (ref + 1e-9)), 0.25, 1.0), 0.0)
    return np.round(v * 20) / 20


def drums_from_mix(y: np.ndarray, t0: float, step: float, n: int, info: dict) -> dict[str, tuple[np.ndarray, np.ndarray]]:
    """A drum stem taken apart into the lanes: its sounds by NMF, each sound a lane by where its energy is and how long
    it rings; then each lane's hits on the steps."""
    S = stft_mag(y, 1024)
    W_mel, centres = mel_bank(1024)
    V = (W_mel @ (S ** 2)) ** 0.5
    k = 8
    W, H = nmf(V, k)
    fps = SR / HOP
    comps = []
    for i in range(k):
        w, h = W[:, i], H[i]
        centroid = float((w @ centres) / (w.sum() + 1e-9))
        peakf = float(centres[int(np.argmax(w))])
        top = np.argsort(h)[-300:]
        ring = float(np.mean([np.sum(h[p:p + 80] > 0.4 * h[p]) for p in top]) / fps * 1000)
        energy = float(h.sum() * w.sum())
        if centroid < 260 or (peakf < 160 and centroid < 700):         # (a clap's noise can peak low: its centre is high)
            lane = "kick"
        elif centroid > 4500:
            lane = "open_hat" if ring > 140 else "closed_hat"
        elif centroid > 1600:
            lane = "clap"
        else:
            lane = "perc"
        comps.append({"lane": lane, "centroid": round(centroid), "peak": round(peakf), "ring_ms": round(ring), "energy": energy})
    tot = sum(c["energy"] for c in comps) + 1e-9
    for c in comps:
        c["share"] = round(c["energy"] / tot, 3)
        del c["energy"]
    info["drum sounds"] = comps
    # (a sound struck with the kick nearly every time it is struck is the kick's own: its body, its click)
    kick_idx = [i for i, c in enumerate(comps) if c["lane"] == "kick"]
    if kick_idx:
        k_on = peaks_at_steps(H[kick_idx].sum(axis=0), t0, step, n, rise_frac=0.22, sub=False)[0] > 0
        for i, c in enumerate(comps):
            if c["lane"] != "kick" and c["centroid"] < 1600:
                on = peaks_at_steps(H[i], t0, step, n, rise_frac=0.3, sub=False)[0] > 0
                if on.sum() >= 8 and (on & k_on).sum() >= 0.8 * on.sum():
                    c["lane"] = "kick"; c["body"] = True; c["why"] = "the kick's body: struck with it, and no hits of its own"
    out = {}
    for lane in DRUMS:
        idx = [i for i, c in enumerate(comps) if c["lane"] == lane and c["share"] > 0.01 and not c.get("body")]
        if not idx:
            continue
        act = H[idx].sum(axis=0)
        # (a kick's second hit half a step on is its own sub swelling, not a ratchet: a kick roll is on the steps)
        st, rat = peaks_at_steps(act, t0, step, n, rise_frac=0.22 if lane == "kick" else 0.3, sub=lane != "kick")
        # (a hit far weaker than the one a step before it is that one ringing on, not a hit: an 808's swell)
        for i in range(1, n):
            if st[i] > 0 and st[i - 1] > 0 and st[i] < 0.45 * st[i - 1]:
                st[i] = 0.0
        out[lane] = (st, rat)
    # (one sound heard faintly in another's lane: a hit far weaker than that lane's own, where another lane hits as hard as it
    # usually does, is the other's, not this one's. A clap on the kick's beat, as loud as a clap, is a clap.)
    med = {ln: float(np.percentile(st[st > 0], 90)) if (st > 0).any() else 0.0 for ln, (st, _) in out.items()}     # (a lane's usual strong hit)
    for ln, (st, rat) in list(out.items()):
        st = st.copy()
        for other, (so, _) in out.items():
            if other == ln or med[other] <= 0:
                continue
            bleed = (st > 0) & (st < 0.35 * med[ln]) & (so >= 0.8 * med[other])
            st[bleed] = 0.0
        out[ln] = (st, rat)
    return out


def one_drum(y: np.ndarray, t0: float, step: float, n: int):
    env = onset_env(y)
    return peaks_at_steps(env, t0, step, n, rise_frac=0.3)


# ------------------------------------------------------------------------------------------------ notes
def pitch_track(y: np.ndarray, lo: int, hi: int):
    """The strongest note a frame (MIDI, a quarter of a semitone at a time) by harmonic salience: each note scored by the
    energy at its first six harmonics, the higher ones counting less. A note an octave up is taken where the one found
    has hardly anything at its own fundamental (the octave below a note gets its even harmonics). How sure: how far the
    best stands above the rest."""
    n_fft = 8192 if lo < 40 else 4096
    hop = 512
    _, _, Z = ss.stft(np.pad(y, (n_fft // 2, 0)), fs=SR, nperseg=n_fft, noverlap=n_fft - hop, boundary=None, padded=True)
    S = np.log1p(20.0 * np.abs(Z)).astype(np.float32)
    nb = S.shape[0]
    cands = np.arange(lo, hi + 0.01, 0.25)
    f = 440.0 * 2 ** ((cands - 69) / 12)
    sal = np.zeros((len(cands), S.shape[1]), np.float32)
    fund = np.zeros_like(sal)
    for h in range(1, 7):
        b = np.round(f * h * n_fft / SR).astype(int)
        ok = b < nb - 1
        v = np.zeros_like(sal)
        v[ok] = np.maximum(np.maximum(S[b[ok]], S[np.maximum(b[ok] - 1, 0)]), S[b[ok] + 1])
        sal += (0.8 ** (h - 1)) * v
        if h == 1:
            fund = v
    best = np.argmax(sal, axis=0)
    cols = np.arange(sal.shape[1])
    top = sal[best, cols]
    up = np.minimum(best + 48, len(cands) - 1)        # (an octave up: 48 quarters)
    take_up = (sal[up, cols] > 0.75 * top) & (fund[best, cols] < 0.35 * fund[up, cols])
    best = np.where(take_up, up, best)
    midi = cands[best]
    med = np.median(sal, axis=0)
    conf = (sal[best, cols] - med) / (sal[best, cols] + 1e-9)
    return midi.astype(np.float32), conf.astype(np.float32), hop


def notes_from(y: np.ndarray, t0: float, step: float, n: int, lo: int, hi: int):
    """A melodic stem's notes on the steps: for each step, whether a note begins there (a rise in its loudness, or its
    pitch moving), its note (MIDI), velocity, and how many steps it is held."""
    midi, conf, hop = pitch_track(y, lo, hi)
    fps = SR / hop
    rms = np.sqrt(np.convolve(y ** 2, np.ones(hop) / hop, mode="same")[::hop][: len(midi)] + 1e-12)
    db = 20 * np.log10(rms + 1e-9)
    loud = np.percentile(db, 97)
    sounding = db > loud - 28
    sure = conf > np.percentile(conf[sounding], 25) if sounding.any() else conf > 0.5
    env = onset_env(y)
    on_s, _ = peaks_at_steps(env, t0, step, n, rise_frac=0.25, sub=False)
    pitch = np.full(n, np.nan); level = np.full(n, -120.0)
    for i in range(n):
        c = t0 + i * step
        a, b = int((c + 0.015) * fps), int((c + step * 0.85) * fps) + 1
        if a >= len(midi):
            break
        b = min(b, len(midi))
        level[i] = db[a:b].max()
        keep = sounding[a:b] & sure[a:b]
        if keep.sum() >= 1:
            vals = np.round(midi[a:b][keep])
            pitch[i] = float(np.bincount(vals.astype(int)).argmax())
    starts = np.zeros(n, bool)
    prev = np.nan
    for i in range(n):
        p = pitch[i]
        if np.isnan(p):
            prev = np.nan
            continue
        struck = on_s[i] > 0 and (i == 0 or level[i] > level[i - 1] + 1.0)   # (struck again: louder than the step before)
        if struck or np.isnan(prev) or p != prev:
            starts[i] = True
        prev = p
    vel = np.where(starts, np.clip((level - (loud - 24)) / 24, 0.25, 1.0), 0.0)
    vel = np.round(vel * 20) / 20
    gate = np.zeros(n, np.float32)
    for i in np.where(starts)[0]:
        j = i + 1
        while j < n and not starts[j] and pitch[j] == pitch[i]:
            j += 1
        gate[i] = (j - i) - 0.1 if j - i > 1 else 0.6
    notes = np.where(starts, pitch, -1).astype(int)
    return starts, notes, vel, gate


# ------------------------------------------------------------------------------------------------ parts
def bar_prints(lanes: dict, bars: int) -> np.ndarray:
    """A bar each: what plays in it, lane by lane, as numbers to compare: a drum lane's steps; a lane of notes, how busy it
    is (its notes themselves are too fine a thing to cut a song by)."""
    rows = []
    for b in range(bars):
        row = []
        for ln in LANES:
            on = lanes[ln]["on"][b * 16:(b + 1) * 16] if ln in lanes else np.zeros(16, bool)
            if ln in DRUMS or ln == "rumble":
                row += list(on.astype(np.float32) * 0.5)
            row.append(float(on.sum()) / 4.0)
        rows.append(row)
    return np.array(rows, np.float32)


def find_parts(lanes: dict, bars: int, levels: np.ndarray) -> list[tuple[int, int]]:
    """Where the song changes: on four bars (eight preferred), where what plays (and how loud each stem is) is unlike the
    four bars before. A part runs to the next change."""
    L = bar_prints(lanes, bars)
    Lv = levels / 4.0
    def d(M, b): return float(np.abs(M[b:b + 4].mean(axis=0) - M[b - 4:b].mean(axis=0)).sum())
    cuts = [0]
    for b in range(4, bars, 4):
        # (what plays, or how loud the stems are, unlike the four bars before: on eight bars, a clear change; on the four
        # between them, a big one. Stems a few dB apart, or a lane's notes moving, are the same part.)
        dl, dv = d(L, b), d(Lv, b)
        # a lane that plays (a hit or more a beat, near enough) where it did not, or stops: how many
        flips = 0
        for ln in lanes:
            was, now = lanes[ln]["on"][(b - 4) * 16:b * 16].mean() * 4, lanes[ln]["on"][b * 16:(b + 4) * 16].mean() * 4
            flips += (was < 0.15 and now >= 0.6) or (now < 0.15 and was >= 0.6)
        cut = (dl > 4.0 or dv > 2.5 or flips >= 1) if b % 8 == 0 else (dl > 8.0 or dv > 5.0 or flips >= 2)
        if cut and b - cuts[-1] >= 4:
            cuts.append(b)
    cuts.append(bars)
    return [(cuts[i], cuts[i + 1]) for i in range(len(cuts) - 1)]


def shortest_loop(lane: dict, a: int, b: int) -> int:
    """The fewest bars (1, 2, 4, 8) that, repeated, play what the lane plays in bars a to b closely enough."""
    on = lane["on"][a * 16:b * 16]
    note = lane.get("note")
    note = note[a * 16:b * 16] if note is not None else None
    total = b - a
    for L in (1, 2, 4, 8):
        if L > total:
            break
        n = L * 16
        reps = [on[r * n:(r + 1) * n] for r in range(total // L)]
        if not reps:
            continue
        cons = np.mean(reps, axis=0) >= 0.5
        agree = np.mean([np.mean(r == cons) for r in reps])
        if note is not None:
            nreps = [note[r * n:(r + 1) * n] for r in range(total // L)]
            same = np.mean([np.mean((nr == nreps[0]) | ~cons) for nr in nreps])
            agree = min(agree, same)
        if agree >= 0.94:
            return L
    return min(8, total)


def pattern_of(lane_name: str, lane: dict, a: int, b: int) -> dict:
    L = shortest_loop(lane, a, b)
    n = L * 16
    reps = (b - a) // L
    on = lane["on"][a * 16:(a + reps * L) * 16].reshape(reps, n)
    vel = lane["vel"][a * 16:(a + reps * L) * 16].reshape(reps, n)
    rat = lane["rat"][a * 16:(a + reps * L) * 16].reshape(reps, n)
    cons = on.mean(axis=0) >= 0.5
    steps = []
    for i in np.where(cons)[0]:
        v = float(np.round(vel[:, i][on[:, i]].mean() * 20) / 20) if on[:, i].any() else 0.75
        r = int(np.median(rat[:, i][on[:, i]])) if on[:, i].any() else 1
        r = max(1, r)
        if lane_name in OCTAVE and "note" in lane:
            notes = lane["note"][a * 16:(a + reps * L) * 16].reshape(reps, n)[:, i]
            notes = notes[notes >= 0]
            m = int(np.bincount(notes).argmax()) if notes.size else 48
            g = lane["gate"][a * 16:(a + reps * L) * 16].reshape(reps, n)[:, i]
            gate = float(np.round(np.median(g[g > 0]) * 4) / 4) if (g > 0).any() else 1.0
            octave, pc = max(0, min(8, m // 12 - 2)), m % 12
            steps.append([int(i), round(float(v), 2), round(float(gate), 2), int(r), int(pc), int(octave)])
        else:
            steps.append([int(i), round(float(v), 2), 1.0, int(r), 0, OCTAVE.get(lane_name, 3)])
    return {"len": n, "steps": steps}


# ------------------------------------------------------------------------------------------------ the whole
def analyse(stems: dict[str, Path], bpm: float | None, name: str, chosen: tuple[float, float] | None = None) -> tuple[dict, str]:
    t_start = time.time()
    audio = {r: load(p) for r, p in stems.items()}
    length = max(len(y) for y in audio.values())
    for r in audio:
        audio[r] = np.pad(audio[r], (0, length - len(audio[r])))
    # silent stems are not stems (Ableton's VOCALS of a song with none)
    def db_of(y): return 20 * np.log10(np.sqrt(np.mean(y ** 2)) + 1e-9)
    silent = [r for r, y in audio.items() if db_of(y) < -50]
    for r in silent:
        del audio[r]
    drumish = audio.get("drums", audio.get("kick", sum(audio.values())))
    bpm, t0 = find_grid(drumish, bpm)
    step = 60.0 / bpm / 4
    bars = int((length / SR - t0) / (step * 16))
    n = bars * 16
    info: dict = {"bpm": bpm, "first beat (s)": round(t0, 4), "bars": bars, "stems": {r: str(p.name) for r, p in stems.items()}, "silent": silent}
    lanes: dict[str, dict] = {}
    def put(lane, st, rat, notes=None, gate=None):
        on = st > 0
        d = {"on": on, "vel": velocities(st), "rat": np.where(on, np.maximum(rat, 1), 0)}
        if notes is not None:
            d["note"] = notes; d["gate"] = gate; d["vel"] = st
        lanes[lane] = d
    if "drums" in audio:
        for lane, (st, rat) in drums_from_mix(audio["drums"], t0, step, n, info).items():
            put(lane, st, rat)
    for lane in DRUMS + ["rumble"]:
        if lane in audio:
            st, rat = one_drum(audio[lane], t0, step, n)
            put(lane, st, rat)
    for role, lane, lo, hi in (("bass", "bass", 24, 64), ("lead", "lead", 40, 96), ("chord", "chord", 40, 96), ("pad", "pad", 36, 90), ("vocals", "voice", 40, 90)):
        if role in audio:
            starts, notes, vel, gate = notes_from(audio[role], t0, step, n, lo, hi)
            put(lane, vel, np.ones(n, np.int32), notes, gate)
            lanes[lane]["on"] = starts
    # how loud each stem is, bar by bar (to find the parts by)
    hop = int(step * 16 * SR)
    levels = np.array([[db_of(audio[r][int(t0 * SR) + b * hop: int(t0 * SR) + (b + 1) * hop]) for r in sorted(audio)] for b in range(bars)])
    levels = np.maximum(levels, -60.0)
    parts = find_parts(lanes, bars, levels)
    if chosen is not None:      # (--at: only the part around that moment)
        at_bar = int((chosen[0] - t0) / (step * 16))
        span = max(1, int(round(chosen[1] / (step * 16)))) if chosen[1] > 0 else None
        if span:
            parts = [(max(0, at_bar), min(bars, at_bar + span))]
        else:
            parts = [p for p in parts if p[0] <= at_bar < p[1]] or [(max(0, at_bar), min(bars, at_bar + 8))]
    chips, song, seen = [], [], {}
    letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    short = re.sub(r"[^A-Z0-9 \-]", "", name.upper())[:14].strip() or "SONG"
    for (a, b) in parts:
        pats = {}
        for ln in LANES:
            if ln in lanes and lanes[ln]["on"][a * 16:b * 16].sum() >= max(2, (b - a)):    # (a stray hit or two is not a part)
                pats[ln] = pattern_of(ln, lanes[ln], a, b)
        key = json.dumps(pats, sort_keys=True)
        if key not in seen:
            tag = letters[len(chips) % 26] + ("" if len(chips) < 26 else str(len(chips) // 26))
            seen[key] = tag
            chips.append({"key": tag, "name": f"{short} {tag}", "patterns": pats, "from_bar": a + 1})
        song.append({"chip": seen[key], "bars": b - a, "from_bar": a + 1})
    # (a last part of a bar or two with nothing in it is the song's tail, not a part)
    while len(song) > 1 and song[-1]["bars"] <= 2 and not next(c for c in chips if c["key"] == song[-1]["chip"])["patterns"]:
        gone = song.pop()["chip"]
        if not any(p["chip"] == gone for p in song):
            chips = [c for c in chips if c["key"] != gone]
    # (the arrangement's parts are at most 64 bars long in SF-000: a longer run of one chip is cut)
    out_song = []
    for p in song:
        left = p["bars"]
        while left > 0:
            out_song.append({"chip": p["chip"], "bars": min(64, left)})
            left -= 64
    doc = {
        "sf000song": 1,
        "name": name,
        "bpm": bpm,
        "made": {"tool": "sf000-analysis song", "v": VERSION, "at": int(time.time() * 1000), "stems": info["stems"]},
        "chips": [{k: v for k, v in c.items() if k != "from_bar"} for c in chips],
        "song": {"parts": out_song},
        "heard": info,
    }
    text = describe_song(name, info, chips, song, lanes, bars, time.time() - t_start)
    return doc, text


def describe_song(name, info, chips, song, lanes, bars, secs) -> str:
    out = [f"{name}", f"{info['bpm']:.2f} BPM, bar 1 at {info['first beat (s)']:.3f} s, {bars} bars ({secs:.0f} s to work out)", ""]
    out.append("STEMS: " + ", ".join(f"{r}: {f}" for r, f in info["stems"].items()))
    if info["silent"]:
        out.append("SILENT (left out): " + ", ".join(info["silent"]))
    if "drum sounds" in info:
        out.append("")
        out.append("THE DRUM STEM, TAKEN APART (each sound, the lane it went to):")
        for c in sorted(info["drum sounds"], key=lambda c: c["centroid"]):
            out.append(f"  {c['lane']:11s} centre {c['centroid']:5d} Hz, strongest at {c['peak']:5d} Hz, rings {c['ring_ms']:4d} ms, {100 * c['share']:4.1f} % of the drums" + (f" ({c['why']})" if c.get('why') else ""))
    out.append("")
    out.append("THE SONG: " + "  ".join(f"{p['chip']}x{p['bars']}" for p in song))
    out.append("")
    names = "C C# D D# E F F# G G# A A# B".split()
    for c in chips:
        out.append(f"CHIP {c['key']} ({c['name']}), first at bar {c['from_bar']}")
        for ln in LANES:
            if ln not in c["patterns"]:
                continue
            p = c["patterns"][ln]
            n = p["len"]
            row = ["."] * n
            for s in p["steps"]:
                i, v, g, r = s[0], s[1], s[2], s[3]
                row[i] = ("R" if r > 1 else "X" if v >= 0.8 else "x" if v >= 0.5 else "o")
                if len(s) >= 6 and ln in ("bass", "lead", "chord", "pad", "voice"):
                    row[i] = names[s[4]][0].lower() if v < 0.8 else names[s[4]][0]
            bars_txt = " ".join("".join(row[b * 16:(b + 1) * 16]) for b in range(n // 16))
            out.append(f"  {ln:10s} {n // 16} bar{'s' if n > 16 else ' '}  {bars_txt}")
            if ln in ("bass", "lead", "chord", "pad", "voice"):
                ns = [f"{names[s[4]]}{s[5]}" for s in p["steps"]]       # (as SF-000 names them: C3 is MIDI 60)
                if ns:
                    out.append(f"  {'':10s}          notes: {' '.join(ns[:32])}{' ...' if len(ns) > 32 else ''}")
        out.append("")
    out.append("X a hard hit, x a medium one, o a soft one, R a ratchet; on a lane that plays notes, the note's letter (a capital: hard).")
    return "\n".join(out)


def dumps(doc: dict) -> str:
    """The song file: readable, a step to a line."""
    text = json.dumps(doc, indent=1)
    return re.sub(r"\[\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+)\s*\]", r"[\1, \2, \3, \4, \5, \6]", text)


def run(path: str, bpm: float | None, out: str | None, name: str | None, at: str | None) -> int:
    p = Path(path).expanduser()
    stems = find_stems(p)
    if not stems:
        say(f"No stems found in {p} (wav, aif, flac; named for what they are: drums, bass, kick, ... or Ableton's '(Drums)').")
        return 1
    say("STEMS: " + ", ".join(f"{r} = {f.name}" for r, f in stems.items()))
    song_name = name or re.sub(r"\s*\[.*?\]|\s*\(.*?\)", "", next(iter(stems.values())).stem).strip() or p.stem      # (the stems' own name: "KG-2v4 [date] (Drums)" is KG-2v4)
    chosen = None
    if at:
        m = re.match(r"^(\d+):(\d+(?:\.\d+)?)(?:\+(\d+(?:\.\d+)?))?$", at) or re.match(r"^(\d+(?:\.\d+)?)()(?:\+(\d+(?:\.\d+)?))?$", at)
        if not m:
            say("--at: M:SS, or seconds; +SECONDS for how long (otherwise the part it is in)")
            return 1
        secs = float(m.group(1)) * 60 + float(m.group(2)) if m.group(2) else float(m.group(1))
        chosen = (secs, float(m.group(3) or 0))
    doc, text = analyse(stems, bpm, song_name, chosen)
    dest = Path(out).expanduser() if out else (p if p.is_dir() else p.parent) / f"{song_name}.sfsong"
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(dumps(doc))
    dest.with_suffix(".txt").write_text(text)
    say(text)
    say("")
    nc, npt = len(doc["chips"]), len(doc["song"]["parts"])
    say(f"WROTE {dest}  (drop it on SF-000's window: {nc} chip{'s' if nc != 1 else ''}, an arrangement of {npt} part{'s' if npt != 1 else ''})")
    say(f"AND   {dest.with_suffix('.txt')}")
    return 0
