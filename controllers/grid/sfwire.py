"""The SF-000 Grid wire format, protocol 1: the reference codec in Python.

Written from sf000-grid-v1.json, not from the Lua helper, so the scenarios and test vectors it
makes are a second account of the format that the helper (and SF-000's C++ codec) must agree with.
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
MANIFEST = json.load(open(os.path.join(HERE, "sf000-grid-v1.json"), encoding="utf-8"))
W = MANIFEST["wire"]
ID = list(W["id"])
VERSION = W["version"]
OPS = {k: v["code"] for k, v in W["ops"].items()}
OP_NAMES = {v: k for k, v in OPS.items()}
MAX_PAYLOAD = W["maxPayload"]
ROLES = {r["role"]: r for r in MANIFEST["roles"]}
MODULES = W["modules"]
STATES = {s["name"]: s for s in MANIFEST["feedback"]["states"]}


class WireError(ValueError):
    pass


def sevens(v, n):
    return [(v >> (7 * i)) & 127 for i in range(n)]


def unsevens(bs):
    v = 0
    for i, b in enumerate(bs):
        v |= b << (7 * i)
    return v


def encode(op, role, session, seq, payload):
    op = OPS[op] if isinstance(op, str) else op
    payload = list(payload)
    if len(payload) > MAX_PAYLOAD:
        raise WireError("payload too long")
    if any(not (0 <= b <= 127) for b in payload):
        raise WireError("payload byte above 127")
    body = [VERSION, op, role] + sevens(session, 3) + sevens(seq, 2) + [len(payload)] + payload
    return [0xF0] + ID + body + [sum(body) & 127, 0xF7]


def decode(frame):
    """A frame's fields, or WireError for anything a receiver must drop."""
    f = list(frame)
    n = len(f)
    if n < 15:
        raise WireError("short")
    if f[0] != 0xF0 or f[-1] != 0xF7:
        raise WireError("framing")
    if f[1:4] != ID:
        raise WireError("not SF")
    if any(b > 127 for b in f[1:-1]):
        raise WireError("byte above 127")
    if f[4] != VERSION:
        raise WireError("version")
    length = f[12]
    if n != 15 + length:
        raise WireError("length")
    if sum(f[4:13 + length]) & 127 != f[13 + length]:
        raise WireError("check")
    return {
        "op": f[5],
        "name": OP_NAMES.get(f[5], "?"),
        "role": f[6],
        "session": unsevens(f[7:10]),
        "seq": unsevens(f[10:12]),
        "payload": f[13:13 + length],
    }


def hello_payload(instance, rev, hash28, module, page, rotation, x, y):
    return sevens(instance, 5) + [rev] + sevens(hash28, 4) + [module, page, rotation & 3,
                                                              max(0, min(127, x + 64)),
                                                              max(0, min(127, y + 64))]


def feedback_payload(items):
    p = [len(items)]
    for e, state, level in items:
        p += [e, STATES[state]["id"] if isinstance(state, str) else state, level]
    return p


def hexs(frame):
    return "".join("%02x" % b for b in frame)
