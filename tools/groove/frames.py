# Each 4/4 "beat" performance of the Groove MIDI Dataset as a frame: per role and 16th position, how early or late
# (in 16ths), how hard (against the role's median), and how much each varies from bar to bar.
import sys, csv, json, math, mido
import numpy as np
root = sys.argv[1]; out = sys.argv[2]
ROLES = ["KICK", "SNARE", "HATS", "ALL"]
def role(n):
    if n in (35, 36): return 0
    if n in (37, 38, 40, 39): return 1
    if n in (42, 44, 46, 22, 26, 51, 59, 53, 54, 70, 69): return 2   # hats, ride, shaker-like: the time-keepers
    return 3
CLASS = [0,2,1,3]*4   # quarter, 16th e, 8th off, 16th a
CLASS = [0 if p%4==0 else 2 if p%4==2 else 1 if p%4==1 else 3 for p in range(16)]
frames = []
for row in csv.DictReader(open(root + "/info.csv")):
    if row["beat_type"] != "beat" or row["time_signature"] != "4-4": continue
    m = mido.MidiFile(root + "/" + row["midi_filename"])
    six = m.ticks_per_beat / 4.0
    t = 0; notes = []
    for msg in m.tracks[0]:
        t += msg.time
        if msg.type == "note_on" and msg.velocity > 0: notes.append((t / six, msg.note, msg.velocity))
    if len(notes) < 32: continue
    hits = [[[] for _ in range(16)] for _ in range(4)]      # (bar, off, vel)
    for pos, n, v in notes:
        k = int(round(pos)); off = pos - k
        if abs(off) > 0.45: continue
        r = role(n)
        for rr in (r, 3) if r != 3 else (3,):
            hits[rr][k % 16].append((k // 16, off, v))
    nbars = max(1, int(max(p for p, _, _ in notes) // 16) + 1)
    # the anchor: the kick on the beat (else everything on the beat) is the grid
    q = [o for p in (0,4,8,12) for (_, o, _) in hits[0][p]]
    if len(q) < 4: q = [o for p in (0,4,8,12) for (_, o, _) in hits[3][p]]
    anchor = float(np.median(q)) if q else 0.0
    f = {"style": row["style"].split("/")[0], "drummer": row["drummer"], "bpm": int(row["bpm"]), "file": row["midi_filename"], "bars": nbars}
    D = np.zeros((4,16)); V = np.ones((4,16)); SD = np.zeros((4,16)); SV = np.zeros((4,16)); OCC = np.zeros((4,16)); have = np.zeros((4,16), bool)
    for r in range(4):
        allv = [v for p in range(16) for (_,_,v) in hits[r][p]]
        med = float(np.median(allv)) if allv else 1.0
        for p in range(16):
            h = hits[r][p]
            OCC[r,p] = min(1.0, len(h) / nbars)
            if len(h) >= 2:
                offs = np.array([o for _,o,_ in h]) - anchor; vs = np.array([v for _,_,v in h]) / med
                D[r,p] = offs.mean(); V[r,p] = vs.mean(); SD[r,p] = offs.std(); SV[r,p] = vs.std(); have[r,p] = True
    # positions not played: the same kind of position in this lane's role, else in everything, else straight
    for r in range(4):
        for p in range(16):
            if have[r,p]: continue
            for src in (r, 3):
                same = [pp for pp in range(16) if CLASS[pp] == CLASS[p] and have[src,pp]]
                if same:
                    w = OCC[src, same] + 1e-6
                    D[r,p] = np.average(D[src,same], weights=w); V[r,p] = np.average(V[src,same], weights=w)
                    SD[r,p] = np.average(SD[src,same], weights=w); SV[r,p] = np.average(SV[src,same], weights=w); break
    f.update(D=D.round(4).tolist(), V=V.round(4).tolist(), SD=SD.round(4).tolist(), SV=SV.round(4).tolist(), OCC=OCC.round(3).tolist())
    frames.append(f)
json.dump(frames, open(out, "w"))
print(len(frames), "frames")
D = np.array([f["D"] for f in frames]); print("mean offset by position (ALL):", np.round(D[:,3].mean(0), 3))
print("swing-ish (8th-off minus quarters, ALL) percentiles:", np.round(np.percentile(D[:,3,[2,6,10,14]].mean(1), [5,25,50,75,95]), 3))
print("16th e/a late:", np.round(np.percentile(D[:,3,[1,3,5,7,9,11,13,15]].mean(1), [5,25,50,75,95]), 3))
