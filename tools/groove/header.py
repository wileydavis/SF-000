import sys, json, re
tab = json.load(open(sys.argv[1])); out = sys.argv[2]
def label(p):
    if not p["src"]: return p["style"]
    st = p["src"].split("/")[-1].split("_")[1]
    parts = [x for x in st.split("-") if not re.match(r"groove\d+$", x)]
    word = parts[-1] if parts else st
    if word in ("brazilian",): word = parts[0]
    return "%s %d" % (word.upper(), p["bpm"])
def arr(a, lo, hi): return "{ " + ", ".join("{ " + ", ".join("%.3ff" % min(hi, max(lo, x)) for x in row) + " }" for row in a) + " }"
L = []
L.append("// The groove table (the hundred and thirty-third build): written by tools/groove/table.py from the Groove MIDI Dataset")
L.append("// (Google LLC, CC BY 4.0: https://magenta.tensorflow.org/datasets/groove), and the drum machines' 16th swing. Do not edit by hand.")
L.append("// Each frame: per role (KICK, SNARE, HATS, ALL) and 16th of the bar, d how early or late (in 16ths; + late), v how hard (against")
L.append("// the role's middle), sd and sv how much each varied from bar to bar as it was played.")
L.append("#pragma once")
L.append("namespace grv")
L.append("{")
L.append("struct Frame { const char* label; const char* source; float d[4][16], v[4][16], sd[4][16], sv[4][16]; };")
L.append("constexpr int kFrames = %d;" % len(tab))
L.append("inline const Frame frames[kFrames] = {")
for p in tab:
    L.append('    { "%s", "%s",' % (label(p), p["src"]))
    L.append("      " + arr(p["D"], -0.45, 0.45) + ",")
    L.append("      " + arr(p["V"], 0.2, 2.0) + ",")
    L.append("      " + arr(p["SD"], 0.0, 0.25) + ",")
    L.append("      " + arr(p["SV"], 0.0, 0.6) + " },")
L.append("};")
L.append("} // namespace grv")
open(out, "w").write("\n".join(L) + "\n")
print([label(p) for p in tab])
