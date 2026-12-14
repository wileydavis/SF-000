#!/usr/bin/env python3
"""Make everything that comes from sf000-grid-v1.json:

  profiles/SF-000 <ROLE>.json           the six Grid Editor profiles (helper lua/sf000.lua inside)
  profiles/SF-000 IDENTIFY <TYPE>.json  the three IDENTIFY profiles (helper lua/identify.lua)
  api-usage.json                        every Grid function, event and callback the profiles use
  scenarios/*.json                      gridtwin_runner scenarios with the exact bytes expected
  LABELS.md                             what every control does, to print
  ../../Source/GridWire.h               SF-000's tables and test vectors for the same wire

  python3 controllers/grid/make.py           write them
  python3 controllers/grid/make.py --check   fail if any written file is not what it would make
  python3 controllers/grid/make.py --commission DIR
                                             copies of the six with a fresh instance each, for
                                             real modules (see README)
"""
import hashlib
import json
import os
import re
import secrets
import sys
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sfwire as W  # noqa: E402

M = W.MANIFEST
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
STAMP = "2026-12-08T00:00:00Z"
EDITOR = {"major": "1", "minor": "6", "patch": "9"}
NS = uuid.UUID("5f0a3c1e-6d2b-4c58-9a51-0e7b1c2d3e4f")
MAX_EVENT = 908

HELPER = open(os.path.join(HERE, "lua", "sf000.lua"), encoding="utf-8").read()
IDENT_HELPER = open(os.path.join(HERE, "lua", "identify.lua"), encoding="utf-8").read()
KINDS = {"EF44": "eeeeffff", "EN16": "e" * 16, "PBF4": "ppppffffbbbb"}


def role_hash(role):
    h = hashlib.sha256(("sf000-grid|%d|%d|%s|" % (M["protocolRevision"], M["profileRevision"], role)).encode() + HELPER.encode()).digest()
    return int.from_bytes(h[:4], "little") & ((1 << 28) - 1)


def element_events(kind, ident=False):
    """The events of one element, every one listed (empty ones too)."""
    mod = "ID" if ident else "SF"
    if kind == "e":
        return [
            (0, "--[[@cb]] self:encoder_mode(2) self:encoder_velocity(0) self:encoder_sensitivity(100) self:button_mode(0) self:button_min(0) self:button_max(127)"),
            (2, "--[[@cb]] %s.turn(self)" % mod),
            (3, "--[[@cb]] %s.press(self)" % mod),
            (6, "--[[@cb]]" if ident else "--[[@cb]] SF.flush(self)"),        # (revision 3: what turned meanwhile, at the end of its GAP)
        ]
    if kind in "fp":
        return [
            (0, "--[[@cb]] self:potmeter_resolution(7) self:potmeter_min(0) self:potmeter_max(127)"),
            (1, "--[[@cb]] %s.move(self)" % mod),
            (6, "--[[@cb]]" if ident else "--[[@cb]] SF.flush(self)"),
        ]
    return [
        (0, "--[[@cb]] self:button_mode(0) self:button_min(0) self:button_max(127)"),
        (3, "--[[@cb]] %s.press(self)" % mod),
        (6, "--[[@cb]]"),
    ]


def system_events(setup):
    return [
        (0, setup),
        (4, "--[[@cb]] page_load(page_next())"),
        (6, "--[[@cb]] SF.tick(self)" if "SF.init" in setup else "--[[@cb]]"),
    ]


def profile(name, typ, desc, pid, sys_setup, kinds, files, ident=False):
    configs = [{"controlElementNumber": 255,
                "events": [{"event": ev, "config": c} for ev, c in system_events(sys_setup)]}]
    for e, k in enumerate(kinds):
        configs.append({"controlElementNumber": e,
                        "events": [{"event": ev, "config": c} for ev, c in element_events(k, ident)]})
    for c in configs:
        for ev in c["events"]:
            n = len(ev["config"].encode("utf-8"))
            if n > MAX_EVENT:
                raise SystemExit("%s element %d event %d: %d bytes, over %d" % (name, c["controlElementNumber"], ev["event"], n, MAX_EVENT))
    return {
        "id": pid, "name": name, "description": desc, "type": typ, "configType": "profile",
        "version": EDITOR, "configs": configs, "files": files,
        "createdAt": STAMP, "modifiedAt": STAMP, "virtualPath": "",
    }


def sf_setup(r, inst):
    return ("--[[@cb]] INST=%d --[[@cb]] local p=string.format('/%%02X/sf000',page_current()) "
            "package.loaded[p]=nil SF=require(p) SF.init(self,%d,%d,INST,%d,%d)"
            % (inst, r["index"], W.MODULES[r["module"]], M["profileRevision"], role_hash(r["role"])))


def role_profile(r, inst=0, tag=""):
    name = "SF-000 " + r["role"] + tag
    pid = str(uuid.uuid5(NS, r["role"] + ("" if inst == 0 else "|%d" % inst)))
    desc = ("SF-000 Grid protocol %d, profile revision %d, role %s on %s. Install on all four pages. "
            "Instance %s." % (M["protocolRevision"], M["profileRevision"], r["role"], r["module"],
                              "not commissioned (0)" if inst == 0 else str(inst)))
    return profile(name, r["module"], desc, pid, sf_setup(r, inst), KINDS[r["module"]],
                   [{"name": "sf000.lua", "content": HELPER}])


def ident_profile(typ):
    setup = ("--[[@cb]] local p=string.format('/%%02X/identify',page_current()) "
             "package.loaded[p]=nil ID=require(p) ID.init(self,%d)" % W.MODULES[typ])
    return profile("SF-000 IDENTIFY " + typ, typ,
                   "Reports which element and event each control is to SF-000, and lights it. Plays nothing.",
                   str(uuid.uuid5(NS, "IDENTIFY|" + typ)), setup, KINDS[typ],
                   [{"name": "identify.lua", "content": IDENT_HELPER}], ident=True)


# ------------------------------------------------------------------------------------- API usage
CAP_FILE = os.environ.get("GRID_CAPABILITIES")


def api_usage(profiles):
    src = HELPER + IDENT_HELPER + "\n".join(ev["config"] for p in profiles for c in p["configs"] for ev in c["events"])
    src = re.sub(r"--\[\[.*?\]\]", " ", src)
    src = re.sub(r"--[^\n]*", " ", src)
    names = sorted(set(re.findall(r"(?<![\w.])([a-z_][a-z0-9_]*)\s*\(", src)) | set(re.findall(r":([a-z_][a-z0-9_]*)\s*\(", src)))
    lua = {"string.format", "table.unpack", "tonumber", "pairs", "require"}
    own = set(re.findall(r"function M\.(\w+)", HELPER + IDENT_HELPER)) | set(re.findall(r"local function (\w+)", HELPER + IDENT_HELPER))
    grid = [n for n in names if n not in own and n not in {"format", "unpack", "tonumber", "pairs", "require", "sub", "function", "if", "and", "or", "not", "return", "elseif", "while", "until"}]
    # Embedded Lua files do not pass through Editor's API-name translation. Include both
    # the compact firmware names and the human-name Twin fallbacks in the inventory.
    bindings = re.findall(r"local (\w+) = (\w+) or (\w+)", HELPER + IDENT_HELPER)
    aliases = {human: short for _, short, human in bindings}
    aliases.update({human: short for short, human in re.findall(r"\(e\.(\w+) or e\.(\w+)\)", HELPER + IDENT_HELPER)})
    grid = sorted((set(grid) - {local for local, _, _ in bindings}) | (set(aliases) - {"element"}))
    return {
        "schema": "sf000.grid.api-usage", "version": 1,
        "gridTwinContract": M["compatibility"]["gridTwinContract"],
        "events": {"0": "Setup (System and every control)", "1": "Potmeter (faders, pots)", "2": "Encoder", "3": "Button (encoder presses, PBF4 buttons)", "4": "Utility (System: next page)", "6": "Timer (System: 500 ms, rearmed each time)"},
        "receiveCallbacks": ["self.sysexrx_cb(self, header, hexString) on System, installed in System Setup; header is not read"],
        "notUsed": ["midirx_cb (no raw MIDI is listened to)", "midi_send (no raw MIDI is sent)", "immediate_send", "LCD, touch, endless"],
        "functions": grid,
        "firmwareAliases": dict(sorted(aliases.items())),
        "receiveSetup": "rx_mode(1, 3): forward host SysEx from USB and handle external SysEx on every module; existing Twin runtimes may omit this API",
        "luaLibrary": sorted(lua) + ["package.loaded", "bitwise operators", "integer division //"],
        "moduleCapabilities": {"EF44": "4 push encoders, 4 faders, one LED per element", "EN16": "16 push encoders, one LED per element", "PBF4": "4 pots, 4 faders, 4 buttons, one LED per element"},
    }


# ------------------------------------------------------------------------------------ scenarios
LAYOUT = [r["role"] for r in sorted(M["roles"], key=lambda r: r["index"])]   # SF_PRESET's order, assumed


class Sc:
    """A scenario under construction, keeping the seq numbers each side has reached."""

    def __init__(self, name, what):
        self.name, self.what = name, what
        self.steps = []
        self.pseq = {r: 0 for r in LAYOUT}     # profile's last seq sent
        self.hseq = {r: 0 for r in LAYOUT}     # host's last seq sent
        self.ses = {r: 0 for r in LAYOUT}
        self.page = {r: 0 for r in LAYOUT}

    def step(self, t, typ, **kw):
        d = {"t": t, "type": typ}
        d.update(kw)
        self.steps.append(d)

    def out(self, t, role, op, payload, at=None, session=None):
        self.pseq[role] = (self.pseq[role] + 1) & 16383
        ses = self.ses[role] if session is None else session
        b = W.encode(op, W.ROLES[role]["index"], ses, self.pseq[role], payload)
        self.step(t, "expect_midi", role=role, bytes=b, at=t if at is None else at)

    def hello(self, t, role, inst=0):
        r = W.ROLES[role]
        self.out(t, role, "HELLO", W.hello_payload(inst, M["profileRevision"], role_hash(role), W.MODULES[r["module"]], self.page[role], 0, *place(role)), session=0)

    def host(self, t, role, op, payload, seq=None, session=None, to_all=False):
        if seq is None:
            self.hseq[role] = (self.hseq[role] + 1) & 16383
            seq = self.hseq[role]
        ses = self.ses[role] if session is None else session
        b = W.encode(op, W.ROLES[role]["index"], ses, seq, payload)
        if to_all:
            self.step(t, "receive", bytes=b)
        else:
            self.step(t, "receive", role=role, bytes=b)
        return b

    def welcome(self, t, role, ses, observed, inst=0):
        self.pseq[role] = self.pseq[role]
        self.hseq[role] = 0
        self.ses[role] = ses
        self.host(t, role, "WELCOME", W.sevens(inst, 5), to_all=True)
        obs = [len(observed)]
        for e, v in observed:
            obs += [e, v]
        self.out(t, role, "OBSERVE", obs)
        self.out(t, role, "READY", [])

    def input(self, t, role, cc, v):
        self.out(t, role, "INPUT", [W.ROLES[role]["index"], cc, v & 127])

    def done(self):
        return {"schema": "org.gridtwin.scenario", "version": 1, "name": self.name, "layout": "SF_PRESET",
                "profiles": [{"role": r, "path": "../profiles/SF-000 %s.json" % r, "page": "all"} for r in LAYOUT],
                "steps": self.steps, "sf000": {"what": self.what}}


def place(role):
    """Grid coordinates of the role in SF_PRESET: the top-left module is the origin, +Y up."""
    row, col = W.ROLES[role]["place"]
    return col, -row


def pos(k):
    """A physical position whose 7-bit value is k whether the runtime floors or rounds."""
    return round((k + 0.25) / 127.0, 9) if k < 127 else 1.0


# where each absolute control is put before the handshake, so OBSERVE's bytes are known
START = {"MIX_LEFT": {4: 10, 5: 20, 6: 30, 7: 40}, "MIX_CENTER": {4: 50, 5: 60, 6: 70, 7: 80},
         "MIX_RIGHT": {4: 90, 5: 100, 6: 110, 7: 127},
         "PERFORMANCE": {0: 64, 1: 0, 2: 127, 3: 32, 4: 0, 5: 16, 6: 96, 7: 127}}
SESSION = {r: 1000 + 4099 * i for i, r in enumerate(LAYOUT)}


def handshake(s, t=10, hold=None):
    """Setup's HELLOs, caps placed, then every role welcomed in turn."""
    for r in LAYOUT:
        s.hello(0, r)
    for r in LAYOUT:
        for e, k in START.get(r, {}).items():
            s.step(5, "absolute", role=r, element=e, value=pos(k))
    held = {}
    if hold:
        for r, e in hold:
            s.step(6, "button", role=r, element=e, down=True)
            held.setdefault(r, []).append((e, 127))
    for r in LAYOUT:
        obs = sorted(list(START.get(r, {}).items()) + held.get(r, []))
        s.welcome(t, r, SESSION[r], obs)


def sc_handshake():
    s = Sc("SF-000 handshake", "HELLO from all six at Setup, then OBSERVE and READY on WELCOME. Caps placed and a press held before the handshake are observed, and nothing is sent as INPUT for them.")
    handshake(s, hold=[("BANK_LEFT", 15)])
    s.step(10, "expect_control", role="BANK_LEFT", element=15, pressed=True)
    s.step(20, "button", role="BANK_LEFT", element=15, down=False)
    s.input(20, "BANK_LEFT", 55, 0)
    s.step(20, "expect_led", role="MIX_LEFT", element=0, layer=1, r=0, g=0, b=0)
    return s


def sc_mixer():
    s = Sc("SF-000 mixer modules", "EF44 turns (two's complement, one frame per detent), press, hold-turn, release, faders, the bank boundary on MIX_CENTER.")
    handshake(s)
    # (revision 3) a control sends at most one INPUT a GAP (40 ms): the first at once, what comes meanwhile at the GAP's end, an
    # encoder's turns summed; a press never overtakes a turn waiting
    s.step(20, "encoder", role="MIX_LEFT", element=0, delta=1)
    s.input(20, "MIX_LEFT", 20, 1)
    s.step(21, "encoder", role="MIX_LEFT", element=0, delta=-1)
    s.step(22, "encoder", role="MIX_LEFT", element=0, delta=3)
    s.step(30, "button", role="MIX_LEFT", element=1, down=True)
    s.input(30, "MIX_LEFT", 41, 127)
    s.step(31, "encoder", role="MIX_LEFT", element=1, delta=-2)
    s.input(31, "MIX_LEFT", 21, 127)
    s.step(32, "button", role="MIX_LEFT", element=1, down=False)
    s.input(32, "MIX_LEFT", 21, 127)
    s.input(32, "MIX_LEFT", 41, 0)
    s.step(40, "absolute", role="MIX_LEFT", element=4, value=pos(95))
    s.input(40, "MIX_LEFT", 60, 95)
    s.step(41, "absolute", role="MIX_LEFT", element=4, value=pos(95))   # same place: no movement
    s.step(42, "absolute", role="MIX_CENTER", element=5, value=pos(70))  # PERC (LEFT)
    s.input(42, "MIX_CENTER", 61, 70)
    s.step(43, "absolute", role="MIX_CENTER", element=6, value=pos(71))  # BASS (RIGHT)
    s.input(43, "MIX_CENTER", 62, 71)
    s.step(44, "absolute", role="MIX_RIGHT", element=7, value=0.0)       # MASTER
    s.input(44, "MIX_RIGHT", 63, 0)
    s.step(45, "encoder", role="MIX_RIGHT", element=3, delta=1)
    s.input(45, "MIX_RIGHT", 23, 1)
    s.step(61, "advance")
    s.input(61, "MIX_LEFT", 20, 2)                                     # (-1 and +3, summed, at the end of its GAP)
    return s


def sc_banks():
    s = Sc("SF-000 bank encoders", "Both EN16s: clockwise and back, a burst as its first detent and then the rest summed at the end of its GAP, every press address.")
    handshake(s)
    for e in (0, 7, 15):
        s.step(20 + e, "encoder", role="BANK_LEFT", element=e, delta=1)
        s.input(20 + e, "BANK_LEFT", 20 + e, 1)
        s.step(20 + e, "encoder", role="BANK_RIGHT", element=e, delta=-1)
        s.input(20 + e, "BANK_RIGHT", 20 + e, 127)
    s.step(50, "encoder", role="BANK_LEFT", element=10, delta=5)
    s.input(50, "BANK_LEFT", 30, 1)                                     # (the first detent at once; the other four at its GAP's end)
    for e in range(16):
        s.step(60 + e, "button", role="BANK_RIGHT", element=e, down=True)
        s.input(60 + e, "BANK_RIGHT", 40 + e, 127)
        s.step(60 + e, "button", role="BANK_RIGHT", element=e, down=False)
        s.input(60 + e, "BANK_RIGHT", 40 + e, 0)
    s.step(91, "advance")
    s.input(91, "BANK_LEFT", 30, 4)
    return s


def sc_performance():
    s = Sc("SF-000 performance module", "PBF4 pots, faders and buttons; SF-000's target moves the ghost, never the cap.")
    handshake(s)
    s.step(20, "absolute", role="PERFORMANCE", element=0, value=pos(70))
    s.input(20, "PERFORMANCE", 20, 70)
    s.step(21, "absolute", role="PERFORMANCE", element=4, value=pos(33))
    s.input(21, "PERFORMANCE", 60, 33)
    for i, e in enumerate(range(8, 12)):
        s.step(30 + i, "button", role="PERFORMANCE", element=e, down=True)
        s.input(30 + i, "PERFORMANCE", 40 + i, 127)
    for i, e in enumerate(range(8, 12)):
        s.step(40 + i, "button", role="PERFORMANCE", element=e, down=False)
        s.input(40 + i, "PERFORMANCE", 40 + i, 0)
    s.host(50, "PERFORMANCE", "FEEDBACK", W.feedback_payload([(4, "PICKUP UP", 100), (0, "LIVE", 64)]))
    s.step(50, "expect_control", role="PERFORMANCE", element=4, physical=round(pos(33), 9), feedback=round(100 / 127, 9))
    s.step(50, "expect_control", role="PERFORMANCE", element=0, physical=round(pos(70), 9), feedback=round(64 / 127, 9))
    s.step(50, "expect_led", role="PERFORMANCE", element=4, layer=1, r=255, g=0, b=0)
    s.step(50, "expect_led", role="PERFORMANCE", element=0, layer=1, r=255, g=0, b=0, value=255)
    s.step(62, "absolute", role="PERFORMANCE", element=4, value=pos(34))   # (its GAP from 21 over at 61)
    s.input(62, "PERFORMANCE", 60, 34)
    return s


def sc_feedback():
    s = Sc("SF-000 feedback", "A known FEEDBACK frame paints LEDs; stale, wrong-session, wrong-role and broken frames change nothing.")
    handshake(s)
    s.host(20, "MIX_LEFT", "FEEDBACK", W.feedback_payload([(0, "SEL LEFT", 0), (1, "LEVEL", 64), (4, "LEVEL", 127)]))
    # (revision 7) an EF44's encoder lights its fader's LED (element 0's state on LED 4), and a fader its encoder's
    s.step(20, "expect_led", role="MIX_LEFT", element=4, layer=1, r=255, g=140, b=0, value=255)
    s.step(20, "expect_led", role="MIX_LEFT", element=5, layer=1, r=255, g=0, b=0, value=128)
    s.step(20, "expect_led", role="MIX_LEFT", element=0, layer=1, r=255, g=0, b=0, value=254)
    s.step(20, "expect_control", role="MIX_LEFT", element=4, feedback=1, physical=round(pos(10), 9))
    s.host(21, "MIX_LEFT", "FEEDBACK", W.feedback_payload([(0, "FAULT", 0)]), seq=1)                 # stale
    s.host(22, "MIX_LEFT", "FEEDBACK", W.feedback_payload([(0, "FAULT", 0)]), seq=50, session=999)   # wrong session
    bad = W.encode("FEEDBACK", 0, SESSION["MIX_LEFT"], 60, W.feedback_payload([(0, "FAULT", 0)]))
    bad[-2] = (bad[-2] + 1) & 127
    s.step(23, "receive", role="MIX_LEFT", bytes=bad)                                                    # bad check
    s.host(24, "MIX_CENTER", "FEEDBACK", W.feedback_payload([(0, "FAULT", 0)]), session=SESSION["MIX_LEFT"], seq=70)  # MIX_CENTER's role, MIX_LEFT's session
    s.step(25, "expect_led", role="MIX_LEFT", element=4, layer=1, r=255, g=140, b=0, value=255)
    s.step(25, "expect_led", role="MIX_CENTER", element=4, layer=1, r=0, g=0, b=0)
    s.host(30, "BANK_RIGHT", "FEEDBACK", W.feedback_payload([(15, "ARMED", 0), (8, "UNAVAILABLE", 0)]))
    s.step(30, "expect_led", role="BANK_RIGHT", element=15, layer=1, r=255, g=0, b=0)
    s.step(30, "expect_led", role="BANK_RIGHT", element=8, layer=1, r=30, g=0, b=0, value=255)
    return s


def sc_heartbeat():
    s = Sc("SF-000 heartbeat", "BEAT every 500 ms; ACK keeps the role; two seconds of silence from SF-000 and the profile says HELLO again and shows NO HOST.")
    handshake(s)
    for t in (500,):
        for r in LAYOUT:
            s.out(t, r, "BEAT", [0])
    for r in LAYOUT:
        s.host(510, r, "ACK", [])
    # (revision 3: eight ticks of silence, four seconds, before the profile takes SF-000 for gone)
    for t in (1000, 1500, 2000, 2500, 3000, 3500, 4000):
        for r in LAYOUT:
            s.out(t, r, "BEAT", [0])
    for r in LAYOUT:
        s.ses[r] = 0
        s.hello(4500, r)
    s.step(4500, "expect_led", role="MIX_LEFT", element=0, layer=1, r=70, g=0, b=0)
    s.step(4500, "expect_led", role="PERFORMANCE", element=11, layer=1, r=70, g=0, b=0)
    return s


def sc_page():
    s = Sc("SF-000 hardware page", "Utility goes to the next page: a held press is let go through the old page, the new page says HELLO with its page number and a fresh seq, and maps the same.")
    handshake(s)
    s.step(20, "button", role="MIX_LEFT", element=2, down=True)
    s.input(20, "MIX_LEFT", 42, 127)
    s.step(30, "utility", role="MIX_LEFT")
    s.input(30, "MIX_LEFT", 42, 0)
    s.pseq["MIX_LEFT"] = 0
    s.page["MIX_LEFT"] = 1
    s.ses["MIX_LEFT"] = 0
    s.hello(30, "MIX_LEFT")
    obs = sorted(START["MIX_LEFT"].items())
    s.welcome(40, "MIX_LEFT", 77777, obs)
    s.step(50, "encoder", role="MIX_LEFT", element=2, delta=1)
    s.input(50, "MIX_LEFT", 22, 1)
    return s


def sc_reject():
    s = Sc("SF-000 reject and resync", "REJECT (role taken) shows FAULT and admits nothing; RESYNC brings HELLO back.")
    for r in LAYOUT:
        s.hello(0, r)
    s.host(10, "BANK_LEFT", "REJECT", W.sevens(0, 5) + [1], session=0, to_all=True)
    s.step(10, "expect_led", role="BANK_LEFT", element=0, layer=1, r=255, g=0, b=0)
    s.step(11, "encoder", role="BANK_LEFT", element=0, delta=1)        # not admitted: sends nothing
    b = W.encode("RESYNC", 127, 0, 0, [])
    s.step(20, "receive", role="BANK_LEFT", bytes=b)
    s.hello(20, "BANK_LEFT")
    return s


def sc_identify():
    s = Sc("SF-000 IDENTIFY", "Each control reports its element and event, and only it lights.")
    s.steps = []
    seq = {"MIX_LEFT": 0, "BANK_LEFT": 0, "PERFORMANCE": 0}
    mods = {"MIX_LEFT": "EF44", "BANK_LEFT": "EN16", "PERFORMANCE": "PBF4"}

    def ident(t, role, e, ev, v):
        seq[role] += 1
        b = W.encode("IDENT", 127, 0, seq[role], [W.MODULES[mods[role]], e, ev, v & 127])
        s.step(t, "expect_midi", role=role, bytes=b, at=t)

    s.step(0, "clear_midi")
    s.step(10, "encoder", role="MIX_LEFT", element=3, delta=1)
    ident(10, "MIX_LEFT", 3, 2, 1)
    s.step(10, "expect_led", role="MIX_LEFT", element=3, layer=1, r=255, g=140, b=0)
    s.step(10, "expect_led", role="MIX_LEFT", element=0, layer=1, r=0, g=0, b=0)
    s.step(11, "absolute", role="MIX_LEFT", element=6, value=pos(40))
    ident(11, "MIX_LEFT", 6, 1, 40)
    s.step(12, "button", role="BANK_LEFT", element=12, down=True)
    ident(12, "BANK_LEFT", 12, 3, 127)
    s.step(13, "button", role="PERFORMANCE", element=9, down=True)
    ident(13, "PERFORMANCE", 9, 3, 127)
    d = s.done()
    d["profiles"] = [{"role": r, "path": "../profiles/SF-000 IDENTIFY %s.json" % mods[r], "page": "all"} for r in mods]
    return d


SCENARIOS = [("01-handshake", sc_handshake), ("02-mixer", sc_mixer), ("03-banks", sc_banks),
             ("04-performance", sc_performance), ("05-feedback", sc_feedback), ("06-heartbeat", sc_heartbeat),
             ("07-page", sc_page), ("08-reject", sc_reject), ("09-identify", sc_identify)]


# ---------------------------------------------------------------------------------- C++ tables
def cxx():
    o = []
    w = o.append
    w("// Generated by controllers/grid/make.py from controllers/grid/sf000-grid-v1.json. Do not edit.")
    w("#pragma once")
    w("#include <cstdint>")
    w("")
    w("namespace sf0::gridwire")
    w("{")
    w("constexpr int kProtocol = %d, kProfileRevision = %d, kVersion = %d;" % (M["protocolRevision"], M["profileRevision"], W.VERSION))
    w("constexpr std::uint8_t kId[3] = { %s };" % ", ".join("0x%02X" % b for b in W.ID))
    w("constexpr int kMaxPayload = %d, kMaxFrame = %d, kSeqWindow = %d;" % (W.MAX_PAYLOAD, M["wire"]["maxFrame"], M["wire"]["seqWindow"]))
    w("constexpr int kTickMs = %d, kHostExpiryMs = %d;" % (M["timing"]["tickMs"], M["timing"]["hostExpiryMs"]))
    w("constexpr int kAllRoles = 127;")
    w("enum Op : std::uint8_t { %s };" % ", ".join("op%s = %d" % (k.title(), v) for k, v in W.OPS.items()))
    w("enum Reject : std::uint8_t { %s };" % ", ".join("rj%s = %s" % (v.title().replace(" ", ""), k) for k, v in M["wire"]["rejectReasons"].items()))
    w("enum Module : std::uint8_t { %s };" % ", ".join("mod%s = %d" % (k, v) for k, v in W.MODULES.items()))
    w("enum State : std::uint8_t { %s };" % ", ".join("st%s = %d" % (s["name"].title().replace(" ", ""), s["id"]) for s in M["feedback"]["states"]))
    w("")
    w("struct Role { const char* name; Module module; int channel; int row, col; std::uint32_t hash; };")
    w("constexpr int kRoles = %d;" % len(M["roles"]))
    w("constexpr Role kRoleTable[kRoles] = {")
    for r in sorted(M["roles"], key=lambda r: r["index"]):
        w("    { \"%s\", mod%s, %d, %d, %d, 0x%07Xu }," % (r["role"], r["module"], r["channel"], r["place"][0], r["place"][1], role_hash(r["role"])))
    w("};")
    w("enum RoleIndex { %s };" % ", ".join("r%s = %d" % ("".join(x.title() for x in r["role"].split("_")), r["index"]) for r in M["roles"]))
    w("")
    w("// The mixer's twelve faders, left to right: the lane slug, or MASTER.")
    w("constexpr int kFaders = %d;" % len(M["surface"]["faders"]))
    w("constexpr const char* kFaderSlug[kFaders] = { %s };" % ", ".join('"%s"' % f for f in M["surface"]["faders"]))
    w("constexpr int kLeftFaders = %d;" % (M["surface"]["banks"]["LEFT"][1] + 1))
    w("")
    w("// Element counts and kinds: e encoder (with press), f fader, p pot, b button.")
    w("constexpr const char* kKinds[3] = { \"%s\", \"%s\", \"%s\" };" % (KINDS["EF44"], KINDS["EN16"], KINDS["PBF4"]))
    w("constexpr int kTurnCc = 20, kPressCc = 40, kMoveCc = 60, kPotCc = 20;")
    w("constexpr int kHoldMs = %d, kPanicMs = %d;" % (M["perform"]["holdMs"], M["perform"]["panicMs"]))
    w("")
    w("// Test vectors: frames made by the reference codec (sfwire.py).")
    w("struct Vector { const char* what; int op, role, session, seq; std::uint8_t payload[24]; int length; std::uint8_t frame[40]; int frameLength; };")
    vecs = [
        ("hello", "HELLO", 3, 0, 1, W.hello_payload(123456789, M["profileRevision"], role_hash("BANK_LEFT"), 1, 0, 0, 0, -1)),
        ("welcome", "WELCOME", 3, 2097151, 1, W.sevens(123456789, 5)),
        ("input turn back", "INPUT", 0, 1000, 16383, [0, 20, 127]),
        ("observe", "OBSERVE", 4, 5, 2, [2, 4, 0, 7, 127]),
        ("feedback", "FEEDBACK", 5, 77, 9, W.feedback_payload([(15, "ARMED", 0), (3, "LEVEL", 100)])),
        ("ack", "ACK", 1, 99, 8191, []),
        ("resync", "RESYNC", 127, 0, 0, []),
    ]
    w("constexpr Vector kVectors[] = {")
    for what, op, role, ses, seq, p in vecs:
        f = W.encode(op, role, ses, seq, p)
        w("    { \"%s\", %d, %d, %d, %d, { %s }, %d, { %s }, %d }," % (what, W.OPS[op], role, ses, seq, ", ".join(map(str, p)) or "0", len(p), ", ".join(map(str, f)), len(f)))
    w("};")
    w("} // namespace sf0::gridwire")
    return "\n".join(o) + "\n"


# --------------------------------------------------------------------------------------- labels
def labels():
    o = ["# SF-000 on the Grid: what every control does", "",
         "Made by `make.py` from `sf000-grid-v1.json`. The element numbers are the Grid's; which is where on the real module is unverified until IDENTIFY has been run (README).", ""]
    f = M["surface"]["faders"]
    for r in sorted(M["roles"], key=lambda r: r["index"]):
        o.append("## %s (%s, channel %d)" % (r["role"], r["module"], r["channel"]))
        o.append("")
        if r["module"] == "EF44":
            o.append("Revision 7: an encoder's light is on its fader's LED, and a fader's on its encoder's.")
            o.append("")
            o.append("| Element | Turn | Press | Held and turned |")
            o.append("|---|---|---|---|")
            for i, k in enumerate(r["faders"]):
                t = f[k].upper().replace("_", " ")
                if f[k] == "MASTER":
                    o.append("| %d encoder | DUB return LEVEL | select MASTER (RIGHT) | SPACE return LEVEL |" % i)
                else:
                    o.append("| %d encoder | %s SEND A / DUB (SEQ: its page of sixteen steps) | select %s (%s); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |" % (i, t, t, "LEFT" if k < 6 else "RIGHT"))
            for i, k in enumerate(r["faders"]):
                t = f[k].upper().replace("_", " ")
                o.append("| %d fader | %s | | |" % (i + 4, "MASTER output" if f[k] == "MASTER" else t + " level"))
        elif r["module"] == "EN16":
            o.append("| Element | Turn (PERFORM) | Held and turned (PERFORM) | Turn (MASTER selected, RIGHT only) | Press |")
            o.append("|---|---|---|---|---|")
            for i in range(16):
                o.append("| %d | %s | %s | %s | %s |" % (i, M["perform"]["cells"][i], M["perform"].get("heldTurn", [""] * 16)[i] or "-", M["perform"]["master"][i].replace("_", " ").upper(), M["perform"]["presses"][i] or "(none)"))
            o.append("")
            o.append("In SEQ (its lane's EF44 knob tapped while chosen) encoder N is step N of the page: a tap lights a dark step or chooses a lit one, two taps within 350 ms put it out, a turn is its velocity (a dark step turned is chosen, not lit), a step held and a later one pressed is a tie, a white (tied) step tapped chooses the step its tie begins on and two taps undo the tie. The screen's 4x4 below that side's CONFIG shows the same steps (SEQ there is the same state).")
        else:
            o.append("| Element | Control |")
            o.append("|---|---|")
            P = M["performance"]
            for i in range(4):
                o.append("| %d pot | %s |" % (i, P["pots"][i]))
            for i in range(4):
                o.append("| %d fader | %s |" % (i + 4, P["faders"][i]))
            for i in range(4):
                o.append("| %d button | %s |" % (i + 8, P["buttons"][i]))
        o.append("")
    return "\n".join(o)


# ------------------------------------------------------------------------------------------ main
def outputs():
    out = {}
    profs = []
    for r in M["roles"]:
        p = role_profile(r)
        profs.append(p)
        out["profiles/SF-000 %s.json" % r["role"]] = json.dumps(p, indent=2) + "\n"
    for typ in ("EF44", "EN16", "PBF4"):
        p = ident_profile(typ)
        profs.append(p)
        out["profiles/SF-000 IDENTIFY %s.json" % typ] = json.dumps(p, indent=2) + "\n"
    out["api-usage.json"] = json.dumps(api_usage(profs), indent=2) + "\n"
    for name, fn in SCENARIOS:
        s = fn()
        out["scenarios/%s.json" % name] = json.dumps(s.done() if isinstance(s, Sc) else s, indent=1) + "\n"
    out["LABELS.md"] = labels()
    # Wiley's six, commissioned (their instances in commissioned/instances.json): made again with every revision, to load as they are
    kept = os.path.join(HERE, "commissioned", "instances.json")
    if os.path.exists(kept):
        inst = json.load(open(kept, encoding="utf-8"))
        for r in M["roles"]:
            if r["role"] in inst:
                i = int(inst[r["role"]])
                out["commissioned/SF-000 %s.json" % r["role"]] = json.dumps(role_profile(r, i, " #%05X" % (i & 0xFFFFF)), indent=2) + "\n"
    out[os.path.relpath(os.path.join(REPO, "Source", "GridWire.h"), HERE)] = cxx()
    return out


def main():
    args = sys.argv[1:]
    if args[:1] == ["--commission"]:
        dest = args[1]
        os.makedirs(dest, exist_ok=True)
        # --keep FILE: the instances of a set already commissioned ({"MIX_LEFT": 8858764195, ...}), so its modules stay themselves
        keep = json.load(open(args[args.index("--keep") + 1], encoding="utf-8")) if "--keep" in args else {}
        for r in M["roles"]:
            inst = int(keep[r["role"]]) if r["role"] in keep else (secrets.randbits(35) or 1)
            p = role_profile(r, inst, " #%05X" % (inst & 0xFFFFF))
            with open(os.path.join(dest, "SF-000 %s.json" % r["role"]), "w", encoding="utf-8") as fh:
                json.dump(p, fh, indent=2)
            print("%-12s instance %d" % (r["role"], inst))
        return 0
    check = "--check" in args
    bad = []
    for rel, text in outputs().items():
        path = os.path.normpath(os.path.join(HERE, rel))
        if check:
            have = open(path, encoding="utf-8").read() if os.path.exists(path) else None
            if have != text:
                bad.append(rel)
        else:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="utf-8") as fh:
                fh.write(text)
    if bad:
        print("not as make.py would make them:", *bad, sep="\n  ")
        return 1
    print("checked" if check else "written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
