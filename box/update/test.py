#!/usr/bin/env python3
"""The updater and the Wi-Fi helper held to what docs/UPDATES.md says, with a pretend box, system and network.    python3 box/update/test.py"""
import hashlib, http.server, io, json, os, shutil, signal, subprocess, sys, tarfile, tempfile, threading, time, zipfile
from cryptography.hazmat.primitives import serialization as S
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

HERE = os.path.dirname(os.path.abspath(__file__)); T = tempfile.mkdtemp(); R = T + "/root"; OPT = R + "/opt/mini-j"; BAD = 0
K = {n: Ed25519PrivateKey.generate() for n in ("test", "stable", "nobody")}
def check(ok, what):
    global BAD; BAD += not ok; print(("ok    " if ok else "FAIL  ") + what, flush=True)
def put(p, s, mode=0o644):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p + "~", "wb" if isinstance(s, bytes) else "w") as f: f.write(s)
    os.chmod(p + "~", mode); os.replace(p + "~", p)
def j(p):
    try:
        with open(p) as f: return json.load(f)
    except (OSError, ValueError): return {}
def until(f, s=15):
    t = time.time()
    while time.time() - t < s:
        if f(): return True
        time.sleep(0.05)
    return False

# ---- the pretend system: "systemctl" starts and stops a pretend box, which says it is well or falls over as its version says
put(T + "/systemctl", f"""#!/usr/bin/env python3
import os, subprocess, sys, time
R, a = {R!r}, sys.argv[1:]
open({T!r} + "/calls", "a").write(" ".join(a) + "\\n")
if a[-1] != "minij": sys.exit(0)
try: os.kill(int(open({T!r} + "/pid").read()), 9)
except (OSError, ValueError): pass
if a[0] in ("start", "restart"):
    p = subprocess.Popen([sys.executable, {T!r} + "/box.py"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True); open({T!r} + "/pid", "w").write(str(p.pid))
""", 0o755)
put(T + "/box.py", f"""
import json, os, subprocess, sys, time
R = {R!r}
while True:
    subprocess.run([sys.executable, R + "/opt/mini-j/updater/minij-update", "guard"])
    v = json.load(open(R + "/opt/mini-j/current/VERSION.json")); how = v.get("how", "well")
    if how == "falls": time.sleep(0.1); continue
    t0 = time.time()
    while True:
        w = {{"build": v["build"], "at": time.time(), "run": os.path.exists({T!r} + "/running"), "stopped": 1000, "well": how == "well"}}
        os.makedirs(R + "/run/minij", exist_ok=True); open(R + "/run/minij/box.new", "w").write(json.dumps(w)); os.replace(R + "/run/minij/box.new", R + "/run/minij/box.json"); time.sleep(0.1)
""")
ENV = {**os.environ, "MINIJ_ROOT": R, "MINIJ_CALL": T + "/systemctl", "MINIJ_WELL": "4", "MINIJ_TURN": "0.1", "MINIJ_IDLE": "5", "MINIJ_NMCLI": T + "/nmcli", "MINIJ_NETWAIT": "0.5"}

def package(build, key="test", channel="test", how="well", says=None, extra=None, spoil=False, machine="pi5", inside=None):
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w:gz") as t:
        files = {"VERSION.json": json.dumps({"build": inside or build, "version": f"9.{build}", "how": how}).encode(), "Mini-J": b"x" * 5000, "minij_board.bin": b"board%d" % build, "minij.service": b"User=@USER@ %d\n" % build,
                 "updater/minij-update": open(HERE + "/minij-update", "rb").read() + (b"\n# newer\n" if build == 102 else b""), "updater/sources.json": json.dumps({"test": [f"{WEB}/test.json"], "stable": [f"{WEB}/stable.json"]}).encode()}
        for c in ("test", "stable"): files[f"updater/keys/{c}.pem"] = pem(c)
        for n, b in files.items(): i = tarfile.TarInfo(n); i.size = len(b); i.mode = 0o755; t.addfile(i, io.BytesIO(b))
        if extra: i = tarfile.TarInfo(extra); i.size = 1; t.addfile(i, io.BytesIO(b"x"))
    tgz = raw.getvalue(); m = {"what": "minij.package", "product": "mini-j", "channel": channel, "speaks": 1, "machine": machine, "build": build, "version": f"9.{build}", "size": len(tgz), "sha256": hashlib.sha256(tgz).hexdigest(), "from": 0, "board": "install" if build == 102 else "hold", "notes": "New things"}
    m.update(says or {}); w = json.dumps(m).encode(); out = io.BytesIO()
    if spoil: tgz = tgz[:-9] + b"spoiled!!"
    with zipfile.ZipFile(out, "w") as z: z.writestr("manifest.json", w); z.writestr("manifest.sig", K[key].sign(w)); z.writestr("payload.tar.gz", tgz)
    return out.getvalue(), m
def pem(c): return K[c].public_key().public_bytes(S.Encoding.PEM, S.PublicFormat.SubjectPublicKeyInfo)
def offer(build, key="test", channel="test", **k):
    b, m = package(build, key, channel, **k); put(f"{T}/web/{build}.minij", b); c = json.dumps({**m, "what": "minij.channel", "bytes": len(b), "urls": [f"{WEB}/{build}.minij"], "rollout": 100}).encode()
    put(f"{T}/web/{channel}.json", c); put(f"{T}/web/{channel}.json.sig", K[key].sign(c))
class H(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a): super().__init__(*a, directory=T + "/web")
    def log_message(self, *a): pass
os.makedirs(T + "/web"); web = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=web.serve_forever, daemon=True).start(); WEB = f"http://127.0.0.1:{web.server_port}"

V = OPT + "/versions/100"
put(V + "/VERSION.json", json.dumps({"build": 100, "version": "9.100"})); put(V + "/minij.service", "User=@USER@ 100\n"); os.symlink("versions/100", OPT + "/current")
for c in ("test", "stable"): put(f"{OPT}/updater/keys/{c}.pem", pem(c))
put(OPT + "/updater/minij-update", open(HERE + "/minij-update").read(), 0o755); put(R + "/etc/systemd/system/minij.service", "User=me 100\n"); put(OPT + "/board/minij_board.bin", "board100")
os.makedirs(R + "/media/minij/sda1"); put(R + "/home/me/.config/Mini-J/session.json", "the session")
CONF = R + "/etc/mini-j/update.json"; put(CONF, json.dumps({"channel": "stable", "auto": False, "user": "me", "home": "/home/me", "sources": {"test": [WEB + "/test.json"], "stable": [WEB + "/stable.json"]}}))
now = lambda: os.path.basename(os.readlink(OPT + "/current")); st = lambda: j(R + "/run/minij-update/status.json"); wish = lambda **k: put(R + "/run/minij/wish.json", json.dumps(k))
P = None
def up():
    global P; P = subprocess.Popen(["bash", "-c", f"while true; do {sys.executable} {OPT}/updater/minij-update serve; sleep 0.2; done"], env=ENV, stdout=open(T + "/log", "a"), stderr=subprocess.STDOUT, start_new_session=True)
def down():
    try: os.killpg(P.pid, signal.SIGKILL)
    except OSError: pass
    P.wait()
def stick(b): put(R + "/media/minij/sda1/u.minij", b)
def refused(b, words, what): n = now(); stick(b); check(until(lambda: words in st().get("last", "") and st()["lastBad"]) and now() == n, what); wish(do="seen"); until(lambda: st().get("last") == "")
try:
    subprocess.run([T + "/systemctl", "start", "minij"], env=ENV); time.sleep(0.4); up(); check(until(lambda: st().get("build") == 100), "It says what it has")
    refused(package(101, "nobody", "stable")[0], "not signed", "Another's key is refused")
    refused(package(101, "nobody", "test")[0], "not signed", "Another's test key too")
    refused(package(101)[0], "test build", "A customer's box refuses a test build")
    refused(package(101, "test", "stable")[0], "test build", "and one that only says it is released")
    refused(package(101, "stable", "stable", spoil=True)[0], "arrive whole", "One that was spoiled on the way is refused")
    refused(package(101, "stable", "stable", machine="pi4")[0], "another kind", "One for another machine is refused")
    refused(package(99, "stable", "stable")[0], "newer one", "An older one is refused, though it is signed")
    refused(package(101, "stable", "stable", inside=77)[0], "not what it says", "One whose inside says another build is refused")
    refused(package(101, "stable", "stable", extra="../../etc/evil")[0], "should not", "One that would write elsewhere is refused"); check(not os.path.exists(R + "/etc/evil") and not os.path.exists(OPT + "/etc/evil"), "and has written nothing")
    refused(b"not a zip at all", "arrive whole", "Something else by that name is refused")
    offer(101, "stable", "stable"); wish(do="check"); check(until(lambda: st().get("offer") == "9.101" and st().get("ready")), "A released one is found, and fetched")
    time.sleep(1); check(now() == "100", "and waits to be asked"); put(T + "/running", ""); time.sleep(0.5); wish(do="install"); time.sleep(1); check(now() == "100" and "Stop the music" in st()["says"], "Not while the music runs"); os.unlink(T + "/running"); time.sleep(0.4)
    wish(do="install"); check(until(lambda: st().get("last") == "Updated to 9.101."), "Asked, it goes in"); check(open(R + "/etc/systemd/system/minij.service").read() == "User=me 101\n" and os.readlink(OPT + "/previous") == "versions/100", "with its service, and the one before is kept")
    check(open(OPT + "/board/minij_board.bin").read() == "board100", "The control board's firmware is left alone unless the release says so")
    # a builder's box
    wish(do="auto", on=True); c = j(CONF); c["channel"] = "test"; until(lambda: j(CONF).get("auto")); c = j(CONF); c["channel"] = "test"; put(CONF, json.dumps(c)); offer(102); wish(do="check")
    check(until(lambda: st().get("last") == "Updated to 9.102."), "The builder's box takes a test build by itself"); check(open(OPT + "/board/minij_board.bin").read() == "board102", "and the board's firmware when it says so")
    check(until(lambda: "# newer" in open(OPT + "/updater/minij-update").read()) and until(lambda: st().get("build") == 102), "The updater that came with it takes over")
    put(R + "/home/me/.config/Mini-J/session.json", "before 103"); offer(103, how="falls"); wish(do="check"); check(until(lambda: "did not start" in st().get("last", ""), 20) and now() == "102", "One that keeps falling over is taken back")
    check(open(R + "/home/me/.config/Mini-J/session.json").read() == "before 103" and open(R + "/etc/systemd/system/minij.service").read() == "User=me 102\n", "with the session and the service as they were"); time.sleep(1.5); check(now() == "102" and st().get("offer") == "", "and is not tried again by itself")
    offer(104, how="unwell"); wish(do="check"); check(until(lambda: "9.104 did not start" in st().get("last", ""), 20) and now() == "102", "One that starts but is not well is taken back too")
    c = j(CONF); c.update(channel="stable", auto=False); put(CONF, json.dumps(c)); down(); put(R + "/boot/firmware/Mini-J builder.txt", ""); up(); check(until(lambda: j(CONF)["channel"] == "test" and j(CONF)["auto"]), "A card marked as the builder's makes it take test builds")
    # the power goes just after a new one has gone in
    offer(105); wish(do="check"); until(lambda: now() == "105", 15); down(); os.kill(int(open(T + "/pid").read()), 9); time.sleep(0.3); subprocess.run([T + "/systemctl", "start", "minij"], env=ENV); up()
    check(until(lambda: now() == "105" and not os.path.exists(R + "/var/lib/mini-j/update/pending.json") and st().get("state") == "idle"), "The power going in the middle of one: it is finished at the next start")
    wish(do="auto", on=False); until(lambda: not st().get("auto")); wish(do="back"); check(until(lambda: now() == "102" and "again" in st().get("last", "")), "Going back by hand"); time.sleep(1); check(now() == "102", "and it stays there")
    web.shutdown(); web.server_close(); wish(do="check"); check(until(lambda: "could not reach" in st().get("says", "")), "No internet is said, and nothing else changes")
finally: down(); subprocess.run([T + "/systemctl", "stop", "minij"], env=ENV)

# ---- the Wi-Fi, with a pretend nmcli: a network "Home" whose password is "right one", and a "Shop" that is open
put(T + "/nmcli", f"""#!/usr/bin/env python3
import configparser, glob, json, os, sys
T, F, a = {T!r}, {R!r} + "/etc/NetworkManager/system-connections", sys.argv[1:]
S = T + "/nm.json"
try: s = json.load(open(S))
except Exception: s = {{"on": "", "own": False, "cons": {{}}}}
def out(x): print(x)
def end(rc=0): json.dump(s, open(S + "~", "w")); os.replace(S + "~", S); sys.exit(rc)
open(T + "/nmcalls", "a").write(json.dumps(a) + "\\n"); w = " ".join(a)
if a[:4] == ["-t", "-f", "DEVICE,TYPE", "device"]: out("wlan0:wifi"); out("eth0:ethernet"); end()
if "DEVICE,TYPE,STATE,CONNECTION" in a: out("wlan0:wifi:" + ("connected:" + s["on"].replace(":", "\\\\:") if s["on"] else "disconnected:")); out("eth0:ethernet:unavailable:"); end()
if "NAME,TYPE,UUID" in a:
    for n, c in s["cons"].items(): out(n + ":802-11-wireless:" + c["uuid"])
    end()
if a[:2] == ["-g", "802-11-wireless.ssid"]: out(next(c["ssid"] for c in s["cons"].values() if c["uuid"] == a[-1]).replace(":", "\\\\:")); end()
if a[:2] == ["-g", "connection.uuid"]: out(s["cons"].get(a[-1], {{}}).get("uuid", "")); end()
if "SIGNAL,SECURITY,SSID" in a:
    if s["on"] == "minij-own": end()
    out("80:WPA2:Home"); out("60::Shop\\\\: open"); out("40:WPA2 802.1X:Office"); out("30:WPA2:Home"); out("20:WPA2:"); end()
if a[:2] == ["connection", "delete"]:
    k = a[-1]
    for n in [n for n, c in s["cons"].items() if k in (n, c["uuid"])]:
        del s["cons"][n]
        if s["on"] == n: s["on"] = ""
    end()
if a[:2] == ["connection", "add"]: s["cons"]["minij-own"] = {{"uuid": "own", "ssid": a[a.index("ssid") + 1], "psk": a[-1]}}; end()
if a[:2] == ["connection", "load"]:
    c = configparser.RawConfigParser(); c.read(a[2]); n = c["connection"]["id"]; assert os.stat(a[2]).st_mode & 0o77 == 0
    s["cons"][n] = {{"uuid": "u-" + n, "ssid": bytes(int(x) for x in c["wifi"]["ssid"].split(";") if x).decode(), "psk": c["wifi-security"]["psk"] if c.has_section("wifi-security") else ""}}; end()
if "connection" in a and "up" in a:
    n = next((n for n, c in s["cons"].items() if a[-1] in (n, c["uuid"])), None); c = s["cons"].get(n)
    if n is None: end(10)
    if n != "minij-own":
        s["on"] = ""
        if c["ssid"] == "Home" and c["psk"] != "right one": print("Error: Secrets were required, but not provided.", file=sys.stderr); end(4)
        if c["ssid"] not in ("Home", "Shop: open"): print("Error: not found", file=sys.stderr); end(10)
    s["on"] = n; end()
if a[:2] == ["connection", "down"]: s["on"] = ""; end()
end()
""", 0o755)
NM = lambda: j(T + "/nm.json"); net = lambda: j(R + "/run/minij-update/net.json"); nw = lambda **k: put(R + "/run/minij/net-wish.json", json.dumps(k)); put(R + "/run/minij/box.json", "{}"); os.makedirs(R + "/boot/firmware", exist_ok=True)
def nup():
    return subprocess.Popen([sys.executable, HERE + "/minij-net", "serve"], env=ENV, stdout=open(T + "/netlog", "a"), stderr=subprocess.STDOUT)
N = nup()
try:
    check(until(lambda: net().get("own")), "With no network known, its own goes up"); card = open(R + "/boot/firmware/Mini-J Wi-Fi.txt", newline="").read(); w = net()
    check(w["setup"] and w["name"] == w["ssid"] and f"Name: {w['name']}\r\n" in card and f"Password: {w['word']}\r\n" in card and NM()["cons"]["minij-own"]["psk"] == w["word"] and len(w["word"]) == 10, "under the name and password that are on the card, and on the page")
    check([n["ssid"] for n in w["list"]] == ["Home", "Shop: open", "Office"] and [n["can"] for n in w["list"]] == [True, True, False], "It has looked about first, and lists each network once")
    nw(do="join", ssid="Home", word="wrong one"); check(until(lambda: "password for Home was not right" in net().get("says", "")) and net()["own"] and len(NM()["cons"]) == 1, "A wrong password: its own is back, says why, and nothing is kept")
    nw(do="join", ssid="Home", word="short"); check(until(lambda: "8 to 63" in net().get("says", "")), "A password that cannot be one is said at once")
    nw(do="join", ssid="Home", word=""); check(until(lambda: "needs its password" in net().get("says", "")), "One that is missing too")
    nw(do="join", ssid="Office", word="whatever it is"); check(until(lambda: "sign-in" in net().get("says", "")), "One with a sign-in is said to be out of its reach")
    nw(do="join", ssid="Home", word="right one"); check(until(lambda: net().get("ssid") == "Home" and not net()["own"] and net()["state"] == "idle"), "The right one, and it is on it")
    nw(do="done"); check(until(lambda: net().get("setup") is False), "Set up once is set up")
    put(R + "/run/minij/box.json", json.dumps({"run": True})); nw(do="own"); check(until(lambda: "Stop the music" in net().get("says", "")) and net()["ssid"] == "Home", "Not while the music runs"); put(R + "/run/minij/box.json", "{}")
    nw(do="join", ssid="Shop: open"); check(until(lambda: net().get("ssid") == "Shop: open"), "An open one, with a colon in its name"); nw(do="join", ssid="Home"); check(until(lambda: net().get("ssid") == "Home"), "One it knows, without its password")
    nw(do="join", ssid="Cellar", word="hidden away", hidden=True); check(until(lambda: "Cellar could not be joined" in net().get("says", "")) and net()["ssid"] == "Home", "One that is not there: back to the one before")
    nw(do="own"); check(until(lambda: net().get("own") and net()["only"]), "Its own because it was chosen"); N.kill(); N.wait(); s = NM(); s["on"] = ""; put(T + "/nm.json", json.dumps(s)); N = nup(); check(until(lambda: net().get("own") and NM()["on"] == "minij-own"), "and again at the next start")
    nw(do="forget", ssid="Home"); check(until(lambda: "Home is forgotten" in net().get("says", "")) and not any(c["ssid"] == "Home" for c in NM()["cons"].values()), "One is forgotten")
    N.kill(); N.wait(); put(R + "/boot/firmware/Mini-J Wi-Fi.txt", "Name: Mini-J LABEL\r\nPassword: from the label\r\n"); s = NM(); s["on"] = ""; put(T + "/nm.json", json.dumps(s)); N = nup(); check(until(lambda: net().get("ssid") == "Mini-J LABEL" and net()["word"] == "from the label"), "What is written on the card is what it goes by")
    everything = open(T + "/netlog").read() + open(T + "/nmcalls").read() + json.dumps(net()); check("right one" not in everything and "wrong one" not in everything, "No password of another network is in its log, on a command line or on the page")
    check("unexpected" not in open(T + "/netlog").read() and "unexpected" not in open(T + "/log").read(), "Nothing unexpected on the way")
finally: N.kill()
if BAD: print(open(T + "/log").read()[-3000:], open(T + "/netlog").read()[-3000:])
else: shutil.rmtree(T, ignore_errors=True)
print("ALL CHECKS PASSED" if not BAD else f"{BAD} FAILED"); sys.exit(BAD > 0)
