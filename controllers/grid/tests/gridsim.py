"""A small stand-in for Grid Twin's profile runtime and gridtwin_runner, for this repository's tests.

It follows the twin's RUNTIME.md and SCENARIOS.md (contract 1) for the parts the SF-000 profiles
use: Setup order, element registers, two's-complement encoders, momentary buttons, potmeters
whose host target never moves the cap, one-shot timers, page loads that let go of held buttons
through the old page, SysEx in as a lowercase hex string, LED registers, page-local require. It is
not the twin: a scenario passing here still has to pass in gridtwin_runner, and then on hardware.
Needs lupa (pip install lupa); Lua 5.4 stands in for the twin's 5.5.
"""
import json
import os

import re
import lupa
from lupa import lua54


def _load(path):
    with open(path, encoding="utf-8") as fh:
        return json.load(fh)


def _dump(obj, path):
    with open(path, "w", encoding="utf-8") as fh:
        json.dump(obj, fh)


MOCK = r"""
local N, PAGE, X, Y, ROT, HOST_out, HOST_timer, HOST_page, FIRMWARE = ...
element = {}
local E = {}
E.__index = E
LED = {}
for i = 0, N do
  element[i] = setmetatable({idx = i, ev = 0, emode = 0, evel = 0, esens = 100,
    bv = 0, bmin = 0, bmax = 127, bmode = 0, bstate = 0,
    pv = 0, pmin = 0, pmax = 127, pres = 7, pstate = 0, fb = nil}, E)
  LED[i] = {[0] = {r=0,g=0,b=0,ph=0,rate=0,typ=0,to=0}, {r=0,g=0,b=0,ph=0,rate=0,typ=0,to=0}, {r=0,g=0,b=0,ph=0,rate=0,typ=0,to=0}}
end
element[255] = element[N]
local ELEMS = element
local function reg(name, field)
  E[name] = function(self, v) if v ~= nil then self[field] = v end return self[field] end
end
reg("encoder_value", "ev") reg("encoder_mode", "emode") reg("encoder_velocity", "evel") reg("encoder_sensitivity", "esens")
reg("button_value", "bv") reg("button_min", "bmin") reg("button_max", "bmax") reg("button_mode", "bmode")
reg("potmeter_min", "pmin") reg("potmeter_max", "pmax") reg("potmeter_resolution", "pres")
function E:element_index() return self.idx end
function E:led_index() return self.idx end
function E:button_state() return self.bstate end
function E:potmeter_state() return self.pstate end
function E:potmeter_value(v)
  if v ~= nil then
    assert(math.type(v) == "integer" and v >= 0 and v <= 127, "potmeter_value: bad value")
    self.pv = v self.fb = v return v
  end
  return self.pv
end
function element_count() return N end
function page_current() return PAGE end
function page_next() return (PAGE + 1) % 4 end
function page_load(i) HOST_page(i) end
function module_rotation() return ROT end
function module_position_x() return X end
function module_position_y() return Y end
function timer_start(i, ms) assert(math.type(i) == "integer" and i >= 0 and i <= N, "timer index out of range") HOST_timer(i, ms) end
local function L(a, l)
  assert(LED[a] ~= nil, "bad LED address") assert(LED[a][l] ~= nil, "bad LED layer") return LED[a][l]
end
local function byte(v) assert(math.type(v) == "integer" and v >= 0 and v <= 255, "LED value out of range") return v end
function led_color(a, l, r, g, b) local x = L(a, l) x.r, x.g, x.b = byte(r), byte(g), byte(b) end
function led_value(a, l, v) L(a, l).ph = byte(v) end
function led_animation_phase_rate_type(a, l, ph, rate, typ)
  local x = L(a, l) x.ph, x.rate, x.typ = byte(ph), rate, typ
  assert(typ >= 0 and typ <= 3, "bad LED shape")
end
function led_timeout(a, l, t) assert(t >= 0 and t <= 65535) L(a, l).to = t end
function midi_sysex_send(...)
  local t = {...}
  assert(#t >= 3 and t[1] == 240 and t[#t] == 247 and #t <= 4096, "midi_sysex_send: not a complete SysEx")
  for i = 2, #t - 1 do assert(math.type(t[i]) == "integer" and t[i] >= 0 and t[i] <= 127, "midi_sysex_send: data byte above 127") end
  HOST_out(t)
end
io, os, debug, coroutine, dofile, loadfile = nil, nil, nil, nil, nil, nil
FILES = {}
function require(path)
  local name = path:match("^/(%x%x)/(.+)$")
  local pg = path:match("^/(%x%x)/")
  if pg ~= nil then
    assert(tonumber(pg, 16) == PAGE, "cross-page require")
    name = path:sub(5)
  else
    name = path
  end
  name = name:gsub("%.lua$", "")
  if package.loaded[path] ~= nil then return package.loaded[path] end
  local src = FILES[name]
  assert(src ~= nil, "require: no file " .. path)
  local f = assert(load(src, "=" .. name))
  local m = f()
  package.loaded[path] = m
  return m
end
EV = {}
function compile(e, ev, code)
  EV[e] = EV[e] or {}
  EV[e][ev] = assert(load("local self = ... " .. code, "=e" .. e .. "/" .. ev))
end
function fire(e, ev)
  local f = EV[e] and EV[e][ev]
  if f then f(ELEMS[e]) end
end
RXMODE = {[0] = 0, 0, 0, 0}
function rx_mode(t, m) if m == nil then return RXMODE[t] end RXMODE[t] = m end
function rx(hex)
  -- (on the firmware SysEx from the host is heard only once SysEx is set to be handled: rx_mode(1, 3))
  if FIRMWARE and (RXMODE[1] & 2) == 0 then return end
  local s = ELEMS[N]
  if s.sysexrx_cb then s.sysexrx_cb(s, {13}, hex) end
end
-- Firmware 1.5.8 as a helper file meets it: only the compact names (event code is compressed to them by the
-- Editor, a file is not), an element count that takes in System, and no LED on System.
if FIRMWARE then
  local G = {element = "ele", element_count = "gec", page_current = "gpc", page_next = "gpn", page_load = "gpl",
             module_rotation = "gmr", module_position_x = "gmx", module_position_y = "gmy", timer_start = "gtt",
             led_color = "glc", led_value = "glp", led_animation_phase_rate_type = "glpfs", led_timeout = "glt",
             midi_sysex_send = "gmss", rx_mode = "grxm"}
  for h, c in pairs(G) do _G[c] = _G[h] _G[h] = nil end
  gec = function() return N + 1 end
  local Mth = {encoder_value = "eva", encoder_mode = "emo", encoder_velocity = "ev0", encoder_sensitivity = "ese",
               button_value = "bva", button_min = "bmi", button_max = "bma", button_mode = "bmo", button_state = "bst",
               potmeter_min = "pmi", potmeter_max = "pma", potmeter_resolution = "pmo", potmeter_state = "pst",
               potmeter_value = "pva", element_index = "ind", led_index = "lix"}
  for h, c in pairs(Mth) do E[c] = E[h] E[h] = nil end
  local lix = E.lix
  E.lix = function(self) assert(self.idx < N, "System has no LED") return lix(self) end
end
"""

# The Editor compresses event code to the firmware's compact names (files it sends as they are).
EDITOR_NAMES = {"page_current": "gpc", "page_next": "gpn", "page_load": "gpl", "encoder_mode": "emo",
                "encoder_velocity": "ev0", "encoder_sensitivity": "ese", "button_mode": "bmo", "button_min": "bmi",
                "button_max": "bma", "potmeter_resolution": "pmo", "potmeter_min": "pmi", "potmeter_max": "pma",
                "element_index": "ind", "encoder_value": "eva", "button_value": "bva", "potmeter_value": "pva"}


def editor_compress(code):
    return re.sub(r"\b(%s)\b" % "|".join(EDITOR_NAMES), lambda m: EDITOR_NAMES[m.group(1)], code)

KINDS = {"EF44": "eeeeffff", "EN16": "e" * 16, "PBF4": "ppppffffbbbb"}


class Fail(AssertionError):
    pass


class Module:
    def __init__(self, sim, role, typ, x, y, firmware=False):
        self.sim, self.role, self.typ, self.firmware = sim, role, typ, firmware
        self.kinds = KINDS[typ]
        self.n = len(self.kinds)
        self.x, self.y = x, y
        self.profiles = {}           # page -> profile dict
        self.page = 0
        self.phys = {e: 0.0 for e in range(self.n) if self.kinds[e] in "fp"}
        self.plog = {e: 0 for e in self.phys}
        self.pressed = set()
        self.lua = None
        self.timers = {}             # element -> deadline in ms (System's: the heartbeat; a control's: its GAP)
        self.pending_page = None

    # -------------------------------------------------------------------------- VM
    def activate(self, page, now):
        prof = self.profiles.get(page)
        self.page = page
        self.timers = {}
        if prof is None:
            self.lua = None
            return
        rt = lua54.LuaRuntime(unpack_returned_tuples=True)
        out = lambda t: self.sim.emit(self.role, [int(v) for v in t.values()])

        def timer(i, ms):
            if not (0 <= ms <= 3600000):
                raise Fail("timer_start out of range")
            if ms == 0:
                self.timers.pop(int(i), None)
            else:
                self.timers[int(i)] = self.sim.now + ms

        def page_req(i):
            self.pending_page = int(i)

        rt.execute(MOCK, self.n, page, self.x, self.y, 0, out, timer, page_req, self.firmware)
        g = rt.globals()
        for f in prof.get("files", []):
            name = f["name"][:-4] if f["name"].endswith(".lua") else f["name"]
            g.FILES[name] = f["content"]
            rt.execute("local s = ... assert(load(s))", f["content"])          # syntax check, as the twin does
        for c in prof["configs"]:
            e = self.n if c["controlElementNumber"] == 255 else c["controlElementNumber"]
            for ev in c["events"]:
                g.compile(e, ev["event"], editor_compress(ev["config"]) if self.firmware else ev["config"])
        self.lua = rt
        # caps and registers carry over from the physical module
        for e in range(self.n):
            el = g.ele[e] if self.firmware else g.element[e]
            if e in self.phys:
                el.pstate = self.plog[e]
                el.pv = self.plog[e]
        g.fire(self.n, 0)
        for e in range(self.n):
            g.fire(e, 0)
        self.after()

    def after(self):
        """Pending page loads, run once the callback that asked has finished."""
        while self.pending_page is not None:
            p = self.pending_page
            self.pending_page = None
            for e in sorted(self.pressed):
                self.pressed.discard(e)
                self._button_event(e, False)
            self.activate(p, self.sim.now)

    def call(self, e, ev):
        if self.lua is not None:
            self.lua.globals().fire(e, ev)
        self.after()

    # ---------------------------------------------------------------------- gestures
    def el(self, e):
        g = self.lua.globals()
        return g.ele[e] if self.firmware else g.element[e]

    def encoder(self, e, delta):
        if self.kinds[e] != "e":
            raise Fail("not an encoder")
        for _ in range(abs(delta)):
            el = self.el(e)
            mode = el.emode
            if mode == 2:
                el.ev = 1 if delta > 0 else 127
            elif mode == 1:
                el.ev = 65 if delta > 0 else 63
            else:
                el.ev = max(0, min(127, el.ev + (1 if delta > 0 else -1)))
            self.call(e, 2)
            if self.lua is not None and mode in (1, 2):
                self.el(e).ev = 64 if mode == 1 else 0

    def _button_event(self, e, down):
        if self.lua is None:
            return
        el = self.el(e)
        el.bv = el.bmax if down else el.bmin
        el.bstate = 127 if down else 0
        self.lua.globals().fire(e, 3)

    def button(self, e, down):
        if self.kinds[e] not in "eb":
            raise Fail("not a button")
        if down == (e in self.pressed):
            return
        if down:
            self.pressed.add(e)
        else:
            self.pressed.discard(e)
        self._button_event(e, down)
        self.after()

    def absolute(self, e, x):
        if self.kinds[e] not in "fp":
            raise Fail("not a pot or fader")
        self.phys[e] = x
        v = int(round(x * 127))
        if self.lua is not None:
            self.el(e).pstate = v
        if v == self.plog[e]:
            return
        self.plog[e] = v
        if self.lua is not None:
            self.el(e).pv = v
        self.call(e, 1)

    def receive(self, data):
        if self.lua is None:
            return
        if data[0] == 0xF0:
            self.lua.globals().rx("".join("%02x" % b for b in data))
        self.after()

    def advance(self, t):
        # every timer due by then, earliest first (a control's GAP, the System's heartbeat)
        while True:
            due = [(d, e) for e, d in self.timers.items() if d <= t]
            if not due:
                return
            d, e = min(due)
            del self.timers[e]
            self.call(e, 6)

    def led(self, e, layer):
        x = self.lua.globals().LED[e][layer]
        ph, typ = x.ph, x.typ
        vis = ph if typ == 0 else (255 - ph if typ == 1 else (255 if ph < 128 else 0) if typ == 2 else ph)
        return {"r": x.r, "g": x.g, "b": x.b, "value": vis}

    def control(self, e):
        d = {"pressed": e in self.pressed}
        if e in self.phys:
            d["physical"] = self.phys[e]
            fb = self.el(e).fb
            d["feedback"] = None if fb is None else fb / 127.0
        return d


class Sim:
    LAYOUT = [("MIX_LEFT", "EF44", 0, 0), ("MIX_CENTER", "EF44", 1, 0), ("MIX_RIGHT", "EF44", 2, 0),
              ("BANK_LEFT", "EN16", 0, -1), ("PERFORMANCE", "PBF4", 1, -1), ("BANK_RIGHT", "EN16", 2, -1)]

    def __init__(self, firmware=False):
        self.now = 0
        self.queue = []
        self.mods = {r: Module(self, r, t, x, y, firmware) for r, t, x, y in self.LAYOUT}

    def emit(self, role, data):
        self.queue.append((role, data, self.now))

    def run(self, path):
        sc = _load(path)
        base = os.path.dirname(os.path.abspath(path))
        assert sc["schema"] == "org.gridtwin.scenario" and sc["version"] == 1 and sc["layout"] == "SF_PRESET"
        for p in sc.get("profiles", []):
            prof = _load(os.path.join(base, p["path"]))
            m = self.mods[p["role"]]
            if prof["type"] != m.typ:
                raise Fail("%s: profile for %s on a %s" % (p["role"], prof["type"], m.typ))
            for pg in (range(4) if p["page"] == "all" else [p["page"]]):
                m.profiles[pg] = prof
        for r, *_ in self.LAYOUT:
            self.mods[r].activate(0, 0)
        last = 0
        for i, s in enumerate(sc["steps"]):
            t = s["t"]
            if t < last:
                raise Fail("step %d: time goes back" % i)
            last = t
            self.now = t
            for r, *_ in self.LAYOUT:
                self.mods[r].advance(t)
            try:
                self.step(s)
            except Fail as e:
                raise Fail("step %d (%s at %d ms): %s" % (i, s["type"], t, e)) from None
        if self.queue:
            raise Fail("unasserted MIDI left: %s" % [(r, d) for r, d, _ in self.queue[:4]])

    def step(self, s):
        k = s["type"]
        m = self.mods.get(s.get("role"))
        if k == "encoder":
            m.encoder(s["element"], s["delta"])
        elif k == "button":
            m.button(s["element"], s["down"])
        elif k == "absolute":
            m.absolute(s["element"], s["value"])
        elif k == "receive":
            for mm in ([m] if m else [self.mods[r] for r, *_ in self.LAYOUT]):
                mm.receive(s["bytes"])
        elif k == "utility":
            m.call(m.n, 4)
        elif k == "page":
            m.activate(s["page"], self.now)
        elif k == "advance":
            pass
        elif k == "clear_midi":
            self.queue.clear()
        elif k == "expect_midi":
            if not self.queue:
                raise Fail("expected %s, nothing sent" % s["bytes"])
            role, data, at = self.queue.pop(0)
            if data != s["bytes"] or ("role" in s and role != s["role"]) or ("at" in s and at != s["at"]):
                raise Fail("expected %s from %s at %s, got %s from %s at %s" % (s["bytes"], s.get("role"), s.get("at"), data, role, at))
        elif k == "expect_control":
            have = m.control(s["element"])
            for key in ("physical", "feedback", "pressed"):
                if key in s:
                    want, got = s[key], have.get(key)
                    if isinstance(want, (int, float)) and not isinstance(want, bool) and got is not None:
                        ok = abs(want - got) <= 0.00001
                    else:
                        ok = want == got
                    if not ok:
                        raise Fail("%s %s: want %s, have %s" % (s["role"], key, want, got))
        elif k == "expect_led":
            have = m.led(s["element"], s["layer"])
            for key in ("r", "g", "b", "value"):
                if key in s and have[key] != s[key]:
                    raise Fail("%s element %d layer %d %s: want %s, have %s" % (s["role"], s["element"], s["layer"], key, s[key], have[key]))
        else:
            raise Fail("unknown step %s" % k)
