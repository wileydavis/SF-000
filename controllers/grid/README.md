# SF-000 on Grid

Six Grid profiles for the rig in Wiley's picture, and SF-000's side of them:

| | Left | Center | Right |
|---|---|---|---|
| Top | EF44 **MIX_LEFT** | EF44 **MIX_CENTER** | EF44 **MIX_RIGHT** |
| Bottom | EN16 **BANK_LEFT** | PBF4 **PERFORMANCE** | EN16 **BANK_RIGHT** |

The twelve EF44 faders are the mixer: KICK, RUMBLE, CLOSED HAT, OPEN HAT, CLAP, PERC | BASS, LEAD,
CHORD, PAD, VOICE, MASTER. RUMBLE is fader 2, beside KICK. The first six are the LEFT bank, the
rest RIGHT; the middle EF44 has two of each. `LABELS.md` has every control.

The same profile files go on the hardware and into Grid Twin. Nothing about SF-000 lives in the
twin: it runs these profiles' Lua, and the profiles talk to SF-000 over MIDI.

## What is here

| File | What |
|---|---|
| `sf000-grid-v1.json` | The manifest: roles, addresses, the wire format, feedback colours, timing. Everything else is made from it. |
| `lua/sf000.lua` | The helper every role's profile carries (one file, about 9 KB). |
| `lua/identify.lua` | The IDENTIFY helper. |
| `profiles/SF-000 <ROLE>.json` | The six profiles, Grid Editor's format, all elements and events listed. |
| `profiles/SF-000 IDENTIFY <TYPE>.json` | IDENTIFY for EF44, EN16 and PBF4. |
| `scenarios/*.json` | `gridtwin_runner` scenarios with the exact bytes each gesture must send. |
| `api-usage.json` | Every Grid function, event and callback the profiles use. |
| `LABELS.md` | What every control does, to print. |
| `make.py` | Makes all of the above, and `Source/GridWire.h` for SF-000. `--check` says if any is stale. |
| `sfwire.py` | The wire format in Python: a second account of it, from the manifest, not from the Lua. |
| `tests/` | `python3 -m unittest discover -s controllers/grid/tests` (needs `pip install lupa`). |

## The wire

Everything is SysEx, both ways. No raw CC or note leaves a profile, so nothing from the Grid can
play KICK through SF-000's ordinary MIDI map: an input that has sent one of these frames is a
Grid's, and SF-000 plays nothing else from it.

```
F0 7D 53 47 | version | op | role | session (3) | seq (2) | length | payload | check | F7
```

`7D` is MIDI's non-commercial ID, used for development; it is not an Intech protocol. (SF-000's
E16 rings use `7D 53 46`; the Grid's `47` keeps the two apart.) The
manifest has every op. In short: a profile says HELLO (its instance, role, revision, hash, module,
page, place). SF-000 answers WELCOME with a new session, or REJECT with a reason (ROLE TAKEN,
PROFILE MISMATCH, PROTOCOL VERSION, UNKNOWN ROLE). The profile then says where its caps are and
which buttons are down (OBSERVE: nothing moves for it), then READY, and only then sends INPUT.
It sends a BEAT every 500 ms. SF-000 answers each, and lets the role go after two seconds of
silence: that module's holds end, its pickups start again, and it has to say HELLO again. The
profile does the same from its side: two seconds with nothing from SF-000 and its lights pulse
dim red (NO HOST) and it says HELLO every second until it is welcomed.

The PBF4's faders (the macros) are picked up: until the cap reaches SF-000's value or crosses
it, it writes nothing, and its light ramps up or down to say which way to move. In the twin the
target is the ghost; the cap never moves. The mixers' faders and the PBF4's pots are never picked
up: where they stand is the value, laid on when the module connects (SF-000's side; the
profiles are unchanged).

## Profile revision 3 (Dec 9): the PBF4 that went red, the pots, the lights

On the real rig revision 2 worked, except that turning the PBF4's second pot sometimes turned
every module dim red and left them dead for a moment. The Debug Monitor showed `#stdoFull` (a
module's output for one batch of events is 255 characters; a pot sent a message for every step
it moved) and `MIDI TX dropped` (the USB link overflowing). With messages dropped, the heartbeats
were lost too, and the modules took SF-000 for gone. Revision 3:

1. **A control sends at most one INPUT each 40 ms** (its own timer, event 6): the first at once,
   what came meanwhile at the end (a fader's or pot's newest place; an encoder's detents summed,
   at most 63). A press sends what is waiting first, then itself: it is never overtaken.
2. **SF-000 paces the lights**: at most one FEEDBACK frame to a module each 60 ms, two modules at
   a time, in turn. And it applies a fader's or pot's newest value once a service, not each one.
3. **Four seconds of silence**, not two, before either side lets the other go (eight ticks).
4. **The PBF4's pots are absolute**: no pickup; where they stand is their stack knobs, set when
   the PBF4 connects and when another module goes in the chassis.
5. **The lights**: red at a brightness for everything; amber a lane chosen (and IDENTIFY's);
   green a glide.

## Profile revision 7 (Dec 13): an EF44's lights swapped

On an EF44 an encoder's state lights its fader's LED, and a fader's lights its encoder's (SF-000's
hundred and fifty-sixth build): the encoders' lights say the most (the lane chosen, SEQ's page, a
send's level) and the knob hides its own LED from where it is played, while a fader's place is seen
on its cap. Only the LED moves: a fader's level still goes to the fader (its ghost for the twin).
IDENTIFY is its own profile and lights the control touched, as before. The EN16s and the PBF4 are
as they were.

Load the six from `commissioned/` again: SF-000 refuses revision 6.

## Profile revision 6 (Dec 13): ROYGBIV, and SEQ's colours

Where a colour is a place, it is ROYGBIV (red, orange, yellow, green, blue, indigo, violet), so a
glance says where in a cycle something is (SF-000's hundred and fifty-fifth build):

1. **SLOT 1 to 4** are red, orange, yellow, green (they were red, yellow, cyan, magenta).
2. **HUE (23) and HUE PULSING (24)**: the level is the colour and the brightness: level / 8 a
   place (0 to 6 ROYGBIV, 7 to 11 the colours between them, 12 white), level % 8 how bright. For
   SEQ, on encoders only: a step's note, a tie's white, the chosen step pulsing, the page on the
   EF44. A pulse at a new level begins again, lit.
3. **SLOT 1 to 4 GLIDE (25 to 28)**: a macro fader whose recall glides pulses in its slot's
   colour (green being the fourth slot's, GLIDE's steady green could not be told from it). Its
   level is still its place, as SLOT's is.

Load the six from `commissioned/` again: SF-000 refuses revision 5 (PROFILE MISMATCH).

## Profile revision 5 (Dec 10): the macro faders' colours

A PBF4 fader is lit the colour of the macro up in its bank (SF-000's hundred and fifty-first
build): SLOT 1 to 4, red, yellow, cyan, magenta, as bright as the fader is high and never quite
out. The buttons are SF-000's to read (a tap, a hold): nothing about them changed here.

## Profile revision 4 (Dec 9): GLIDE you can see

On the rig the EN16s never showed GLIDE. SF-000 was sending it, but GLIDE was a slow green pulse
that began dark: a glide of a beat was over before it lit, and during a turn every new frame
began it again. Revision 4:

1. **GLIDE is a steady green.**
2. **A pulse already running is not begun again** when the same state comes again.

`commissioned/` holds your six with their instances (`commissioned/instances.json`), made again
by `make.py` with every revision: load those, not `profiles/` (instance 0). Their names and ids
are the ones already in Grid Editor, so each replaces its old self.

## Install on the modules

Grid Editor 1.6.9 or later (the first that stores page files inside a profile).

**Profile revision 2 fixes real-firmware startup and reception.** Rebuild SF-000 with the
regenerated `Source/GridWire.h` before loading the revision 2 performance profiles. Older
binaries correctly reject them as PROFILE MISMATCH; IDENTIFY is diagnostic-only and can be
tested with the older binary. Run `python3 controllers/grid/make.py` after changing the
helper, and generate/commission the profiles from that same source. Do not copy old hashes
into the new profiles. Commissioned identities may be preserved when updating a set.

Embedded page files bypass Editor's human-name translation, so the helpers bind compact
firmware names explicitly, retaining fallbacks for existing Twin runtimes. Physical control
counts come from each model's control layout; `element_count()` also includes the internal
System element on firmware. The System timer uses the physical-control count as its index.
The production helper enables `rx_mode(1, 3)` so host SysEx reaches the attached module and
the other modules on the Grid network.

1. **IDENTIFY first.** Load `SF-000 IDENTIFY EF44.json` onto one EF44 (page 1 is enough), run
   SF-000, and turn, move and press each control left to right, top to bottom. Each lights alone,
   and SF-000 logs which element and event it was. If the order is not 0, 1, 2 ... across and
   down, send me the list: the profiles assume that order and it has not been checked on a real
   module. Do the same for an EN16 and the PBF4.
2. **Commission.** `python3 controllers/grid/make.py --commission ~/Desktop/sf-grid` writes the
   six profiles again, each with an instance number of its own. Use these on the hardware, not
   the ones in `profiles/` (which are instance 0, uncommissioned, and fine for the twin). Two
   modules with the same instance and role are taken for a copy and the second is refused.
3. For each module: Clear, load its role's profile onto **all four pages**, Store. The side
   button changes page; every page is the same mapping.
4. Open SF-000. Each module's lights go from dim red to its colours when it is welcomed.

## Run the scenarios in Grid Twin

From the twin's build:

```bash
for s in /Users/wiley/Developer/SF-000/controllers/grid/scenarios/*.json; do
  build/macos-arm64/gridtwin_runner "$s" --report "/tmp/$(basename "$s" .json)-report.json" || echo "FAILED: $s"
done
```

The scenarios assume SF_PRESET lists its modules MIX_LEFT, MIX_CENTER, MIX_RIGHT, BANK_LEFT,
PERFORMANCE, BANK_RIGHT (top row, then bottom). If the twin's order differs, the first failure
will show a HELLO from another role where one was expected; tell me the order and I'll remake
them.

## What is checked, and what is not

- **Checked here:** the profiles run in a small Lua stand-in for the twin's runtime
  (`tests/gridsim.py`, written from RUNTIME.md and SCENARIOS.md) and pass all nine scenarios.
  SF-000's codec makes the reference codec's frames byte for byte (`--test`, the Grid checks).
  SF-000's side (roles, pickup, banks, holds, stale frames, feedback) is tested with frames made
  in the test.
- **Firmware API regression:** `tests/firmware_surface_test.lua` uses a compact-name-only
  model derived from Grid firmware 1.5.8, including a System element without a LED and
  disabled-by-default SysEx RX. It exercises all six roles and all three IDENTIFY types.
  The Python test runner requires `lupa >= 2.8` for this Lua 5.5 test. It remains a model,
  not a physical USB test.
- **Not yet:** the scenarios in the real `gridtwin_runner`; the two apps over real virtual MIDI
  ports; anything on hardware: element order, LED addresses, whether a module hears SysEx without
  changing its receive settings, what `potmeter_state` reads at power-up, USB power with every
  light on.
- **Still to come on SF-000's side:** CUE STACK and TAKE, LIVE INPUT, the per-lane DUB and SPACE
  throws. Their buttons light dim red and flash when pressed. (VIEW, PAGE PREV and PAGE NEXT did
  something from the hundred and forty-third build to the hundred and sixty-third; from the hundred and sixty-fourth
  the three presses do nothing: an EN16 is PERFORM or SEQ, and CONFIG is the mouse's.)
