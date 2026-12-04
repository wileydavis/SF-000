# The groove table: real performances chosen to cover the dataset (one from each of K groups, the one nearest its
# group's middle), and the drum machines' swing; ordered so neighbours are alike and the subtle comes first.
import sys, json, math
import numpy as np
frames = json.load(open(sys.argv[1])); K = int(sys.argv[2]); out = sys.argv[3]
fr = [f for f in frames if f["bars"] >= 8]
D = np.array([f["D"] for f in fr]); V = np.array([f["V"] for f in fr]); SD = np.array([f["SD"] for f in fr]); SV = np.array([f["SV"] for f in fr])
def feat(D, V): return np.concatenate([D.reshape(len(D), -1) * 4.0, (V.reshape(len(V), -1) - 1.0) * 0.5], 1)
X = feat(D, V)
rng = np.random.default_rng(7)
best = None
for trial in range(12):
    C = X[rng.choice(len(X), K, replace=False)]
    for it in range(60):
        lab = ((X[:, None, :] - C[None]) ** 2).sum(2).argmin(1)
        C2 = np.array([X[lab == k].mean(0) if (lab == k).any() else C[k] for k in range(K)])
        if np.allclose(C, C2): break
        C = C2
    inert = ((X - C[lab]) ** 2).sum()
    if best is None or inert < best[0]: best = (inert, C, lab)
_, C, lab = best
picks = []
for k in range(K):
    idx = np.where(lab == k)[0]
    if len(idx) == 0: continue
    m = idx[((X[idx] - C[k]) ** 2).sum(1).argmin()]
    styles = [fr[i]["style"] for i in idx]
    picks.append(dict(D=D[m], V=V[m], SD=SD[m], SV=SV[m], style=max(set(styles), key=styles.count), src=fr[m]["file"], n=len(idx), bpm=fr[m]["bpm"]))
# the machines: MPC 16th swing (the second of each pair of 16ths moved later), even velocity, no spread
for s in (50, 54, 58, 62, 66, 71):
    d = np.zeros((4, 16)); d[:, 1::2] = s / 50.0 - 1.0
    picks.append(dict(D=d, V=np.ones((4, 16)), SD=np.zeros((4, 16)), SV=np.zeros((4, 16)), style="MPC %d%%" % s if s > 50 else "STRAIGHT", src="", n=0, bpm=0))
P = np.array([feat(p["D"][None], p["V"][None])[0] for p in picks])
strength = np.array([math.sqrt((p["D"][3] ** 2).mean() + 0.25 * ((p["V"][3] - 1) ** 2).mean()) for p in picks])
# order: three bands by strength (subtle, middle, wild), each an open path of nearest neighbours tidied by 2-opt, each
# band starting next to where the last ended
n = len(picks); dist = np.sqrt(((P[:, None] - P[None]) ** 2).sum(2))
start = [i for i, p in enumerate(picks) if p["style"] == "STRAIGHT"][0]
q1, q2 = np.quantile(strength, [0.42, 0.75])
bands = [[i for i in range(n) if i != start and strength[i] < q1], [i for i in range(n) if q1 <= strength[i] < q2], [i for i in range(n) if strength[i] >= q2]]
def total(p): return sum(dist[p[i], p[i + 1]] for i in range(len(p) - 1))
path = [start]
for b in bands:
    left = set(b); seg = []
    cur = path[-1]
    while left:
        j = min(left, key=lambda j: dist[cur, j]); seg.append(j); left.remove(j); cur = j
    full = [path[-1]] + seg
    improved = True
    while improved:
        improved = False
        for i in range(1, len(full) - 1):
            for j in range(i + 1, len(full)):
                q = full[:i] + full[i:j + 1][::-1] + full[j + 1:]
                if total(q) < total(full) - 1e-9: full = q; improved = True
    path += full[1:]
tab = [picks[i] for i in path]
for i, p in enumerate(tab): print("%2d %-12s str %.3f step %.3f  %s" % (i, p["style"], strength[path[i]], dist[path[i-1], path[i]] if i else 0, p["src"]))
json.dump([dict(D=p["D"].tolist(), V=p["V"].tolist(), SD=p["SD"].tolist(), SV=p["SV"].tolist(), style=p["style"], src=p["src"], bpm=p["bpm"]) for p in tab], open(out, "w"))
