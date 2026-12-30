#!/usr/bin/env python3
"""Mini-J's releases, made. (docs/UPDATES.md. The release workflow runs this; on the box it is minij-update that reads them.)

  pack.py folder OUT --binary Mini-J --build N       the folder that is put on a Pi, and that an update's payload is made of
  pack.py package FOLDER OUTDIR --channel test       a signed package of it, and the channel's signed list that says so
  pack.py promote PACKAGE OUTDIR                     a test package, let out to everyone: the same bytes, the stable key
  pack.py public KEY.pub OUT.pem                     a public key as ssh-keygen writes it, as openssl reads it
The private key is read from the environment, MINIJ_KEY, and never written anywhere.
"""
import argparse, hashlib, io, json, os, shutil, subprocess, sys, tarfile, zipfile
from cryptography.hazmat.primitives import serialization as S
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey

HERE = os.path.dirname(os.path.abspath(__file__)); BOX = os.path.dirname(HERE)
def load(p):
    with open(p, encoding="utf-8") as f: return json.load(f)


def key():
    raw = os.environ.get("MINIJ_KEY", "").strip()
    if not raw: sys.exit("MINIJ_KEY is empty: there is no key to sign with")
    k = S.load_ssh_private_key(raw.encode() + b"\n", None) if "OPENSSH" in raw else S.load_pem_private_key(raw.encode() + b"\n", None)
    if not isinstance(k, Ed25519PrivateKey): sys.exit("The key is of another kind than Ed25519")
    return k


def pem(pub): return pub.public_bytes(S.Encoding.PEM, S.PublicFormat.SubjectPublicKeyInfo)


def known(k, channel):
    """refused before anything is let out: a key the boxes do not have"""
    want = pem(k.public_key())
    for n in sorted(os.listdir(HERE + "/keys")):
        if n.startswith(channel) and n.endswith(".pem"):
            with open(f"{HERE}/keys/{n}", "rb") as f:
                if f.read().split() == want.split(): return
    sys.exit(f"box/update/keys has no {channel} key that goes with this one: no Mini-J would take it")


def said(m): return json.dumps(m, indent=1, ensure_ascii=False).encode()


def folder(a):
    r = load(HERE + "/release.json"); shutil.rmtree(a.out, ignore_errors=True); os.makedirs(a.out + "/updater/keys")
    shutil.copy(a.binary, a.out + "/Mini-J"); os.chmod(a.out + "/Mini-J", 0o755)
    for f in ("report.py", "play", "diagnose", "headphones", "install.sh", "put-on-pi.sh", "minij.service", "minij-net.service", "minij-update.service"): shutil.copy(f"{BOX}/pi/{f}", a.out)
    for f in ("minij_board.bin", "minij_board.uf2"): shutil.copy(f"{BOX}/firmware/{f}", a.out)
    for f in ("minij-update", "minij-net", "sources.json"): shutil.copy(f"{HERE}/{f}", a.out + "/updater")
    for f in os.listdir(HERE + "/keys"):
        if f.endswith(".pem"): shutil.copy(f"{HERE}/keys/{f}", a.out + "/updater/keys")
    with open(a.out + "/VERSION.json", "w", encoding="utf-8") as f: json.dump({"build": a.build, "version": f"{r['version']}.{a.build}", "commit": a.commit}, f)


IN = ("Mini-J", "VERSION.json", "report.py", "play", "diagnose", "headphones", "minij_board.bin", "minij.service", "minij-net.service", "updater")
RUNS = ("Mini-J", "report.py", "play", "diagnose", "headphones", "updater/minij-update", "updater/minij-net")


def payload(d):
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w", format=tarfile.PAX_FORMAT) as t:
        for top in IN:
            names = [top] if os.path.isfile(f"{d}/{top}") else sorted(os.path.relpath(os.path.join(r, f), d) for r, _, fs in os.walk(f"{d}/{top}") for f in fs)
            if not names: sys.exit(f"{top} is missing")
            for n in names:
                i = tarfile.TarInfo(n); i.size = os.path.getsize(f"{d}/{n}"); i.mode = 0o755 if n in RUNS else 0o644
                with open(f"{d}/{n}", "rb") as f: t.addfile(i, f)
    return subprocess.run(["gzip", "-9n"], input=raw.getvalue(), stdout=subprocess.PIPE, check=True).stdout


def let_out(out, k, channel, build, version, tgz, notes, r):
    known(k, channel); os.makedirs(out, exist_ok=True)
    m = {"what": "minij.package", "product": "mini-j", "channel": channel, "speaks": 1, "machine": "pi5", "build": build, "version": version,
         "size": len(tgz), "sha256": hashlib.sha256(tgz).hexdigest(), "from": r["from"], "board": r["board"], "notes": notes[:600]}
    name = f"MiniJ_{version}.minij"; w = said(m)
    with zipfile.ZipFile(f"{out}/{name}", "w", zipfile.ZIP_STORED) as z: z.writestr("manifest.json", w); z.writestr("manifest.sig", k.sign(w)); z.writestr("payload.tar.gz", tgz)
    at = load(HERE + "/sources.json")[channel][0].rsplit("/", 1)[0]
    c = said({**m, "what": "minij.channel", "bytes": os.path.getsize(f"{out}/{name}"), "urls": [f"{at}/{name}"], "rollout": r["rollout"] if channel == "stable" else 100})
    for n, b in ((f"{channel}.json", c), (f"{channel}.json.sig", k.sign(c))):
        with open(f"{out}/{n}", "wb") as f: f.write(b)
    print(name)


def package(a):
    v, r = load(a.folder + "/VERSION.json"), load(HERE + "/release.json")
    let_out(a.out, key(), a.channel, v["build"], v["version"], payload(a.folder), a.notes or r["notes"], r)


def promote(a):
    with zipfile.ZipFile(a.package) as z: w, sig, tgz = z.read("manifest.json"), z.read("manifest.sig"), z.read("payload.tar.gz")
    good = False
    for n in os.listdir(HERE + "/keys"):
        if n.startswith("test") and n.endswith(".pem"):
            with open(f"{HERE}/keys/{n}", "rb") as f: pub = S.load_pem_public_key(f.read())
            try: pub.verify(sig, w); good = True
            except Exception: pass
    m = json.loads(w)
    if not good or hashlib.sha256(tgz).hexdigest() != m["sha256"]: sys.exit("That is not a test package of ours")
    r = load(HERE + "/release.json"); let_out(a.out, key(), "stable", m["build"], m["version"], tgz, r["notes"], r)


def public(a):
    with open(a.key, "rb") as f: k = S.load_ssh_public_key(f.read())
    if not isinstance(k, Ed25519PublicKey): sys.exit("Not an Ed25519 key")
    with open(a.out, "wb") as f: f.write(pem(k))


p = argparse.ArgumentParser(); s = p.add_subparsers(required=True)
q = s.add_parser("folder"); q.add_argument("out"); q.add_argument("--binary", required=True); q.add_argument("--build", type=int, required=True); q.add_argument("--commit", default=""); q.set_defaults(do=folder)
q = s.add_parser("package"); q.add_argument("folder"); q.add_argument("out"); q.add_argument("--channel", choices=("test", "stable"), default="test"); q.add_argument("--notes", default=""); q.set_defaults(do=package)
q = s.add_parser("promote"); q.add_argument("package"); q.add_argument("out"); q.set_defaults(do=promote)
q = s.add_parser("public"); q.add_argument("key"); q.add_argument("out"); q.set_defaults(do=public)
a = p.parse_args(); a.do(a)
