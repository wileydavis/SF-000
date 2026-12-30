# Building Mini-J modules that a Raspberry Pi 5 can play

For whoever writes modules for the Mini-J hardware (four tracks, one Pi 5). Over 100 % load the sound drops out. Figures are for Mini-J Pi v11.

## Aim

- **Average load under 70 %, and no second over 80 %**, at every position of every stack, not only where the module starts.
- An almost empty module (STARTER) is already about 50 %. That leaves about 30 points for everything you add, on all four tracks together.
- Reference: Ion Tide peaks at about 80 %. Treat it as the ceiling, not as normal.

## What one SYNTH track costs

Approximate points of Pi load for **one track**, playing eighth notes: CLEAN LP filter, table B mixed in, no unison, release about 0.9 s. That base is about 6 points. Measured on a computer and scaled to the Pi: good for comparing, not to the point.

| Setting | Points for the track |
|---|---|
| Base | 6 |
| MONO, or VOICES 1 | 2 |
| Release 40 ms | 2 |
| Table B out (MIX 0, no FM, AM or SYNC) | 5 |
| WARP, NOISE, or CLEAN BP or HP | 6 to 7 |
| UNISON 2 / 4 / 7 | 7 / 10 / 15 |
| BODY, short / long (GONG, long decay) | 9 / 14 |
| SYNC | 10 |
| FM, TIMBRE, LADDER or MS-20 | 11 |
| Sixteenths instead of eighths | 10 |
| LOW-PASS GATE | 12 |
| Release 2.3 s / 5 s | 12 / 14 |
| CHORD of four notes | 14 |
| DIODE (the 303 filter), polyphonic | 22 |
| FM + UNISON 4 + CHORD + release 2.3 s | about 43: too much on its own |

Costs multiply more than they add: a dear sound times many notes ringing at once.

## Rules

1. **Count ringing notes, not VOICES.** VOICES limits the notes being held. Notes in their release do not count, and up to 20 can ring at once. VOICES 4 and VOICES 16 cost the same with a long release. Shorten the release, play fewer notes, or use VOICES 1.
2. **GATE above half way lengthens RELEASE, up to eight times.** A release that looks short may not be. Check the two together.
3. **Use reverb and delay sends for long tails.** The returns run anyway, so a short note into SPACE costs much less than a long release.
4. **One rich track at a time.** At most one track with a long release together with FM, UNISON, CHORD or BODY. Keep the others plain or mono.
5. **FM, TIMBRE, AM, SYNC, LADDER, DIODE and MS-20 make the synth run at twice the rate.** Any amount above zero does it: FM 0.02 costs as much as FM 0.5. If it is hardly heard, set it to exactly 0.
6. **DIODE is for VOICES 1.** Mono it is cheap. Polyphonic it is the dearest filter, and the Pi cannot share its notes with a second core. The same goes for NOISE above 0, and for tables made from a recording (FILE, SAMPLE, RECORDING).
7. **Leave unused layers at exactly 0:** MIX, SUB, NOISE, BODY, LOW-PASS GATE, SPACE.
8. **Do not change the instrument along a long travel unless you need to.** Where two neighbouring snapshots differ in the instrument itself (its menus, switches or CONFIG, with `instrument` in the stack's `reach`), both play for the whole way between them, and that track costs double. Travel its knobs (SHAPE, CUTOFF, DECAY and so on) instead.
9. **Set every track the module uses.** Track sounds stay loaded when another module is chosen. The first snapshots of the module must bring the instrument for all four tracks, or it plays with whatever was there before: a different sound, and perhaps a much dearer one.
10. **Check the dear corner.** Every macro up, longest DECAY and GATE, busiest pattern, with the stacks at the snapshots that ring longest. That is where a set drops out.

11. **Give the module its room.** A module with no `room` plays in whatever SPACE the last one left. Put the impulse response in the file: see below.
12. **REGEN is cheap.** A convolution's REGEN and DAMPING cost about half a point of load. A long impulse response costs what it costs whether they are on or not.

### A module with its own room

The smallest whole one is `authoring/examples/room-and-sample.sf000`: a room, a sample on track 2, a macro on SPACE. In a module of your own:

1. Put the file at `samples/<first 8 hex of its SHA-256>/<name>.wav` in the zip, and list it in `assets` with its whole `sha256` and `bytes`.
2. Give the module a `room` (`FORMAT.md`, "A module's room") that names it in `places`.
3. Add `module.room.v1` to `requires.capabilities`.
4. To bring in the room's own resonance with a macro, tie it to both with a full amount:
   `{ "k": 2, "s": 1, "fx": "CONVOLUTION", "id": "regen", "d": 1.0 }` and the same with `"id": "damping"`.

Both do nothing in the first part of their way, so one macro brings in one after the other: DAMPING opens at 50 % (18 kHz, down to 3 kHz), REGEN at 75 %. At 75 to 90 % each phrase is answered, darker every time; at 90 to 97 % notes run together into a chord; past 97 % the chord goes on after the notes have stopped. Snapshots of the module need `"__model": 1` in `setup.returns[1]` for their own SPACE settings to be used.

Or let the app do it: `Mini-J --roombind IN.sf000 OUT.sf000 ROOM.wav` does all four to a module that is finished.

Knobs in a file are 0 to 1. VOICES is (voices - 1) / 15, so 4 is 0.2. UNISON is (copies - 1) / 6. RELEASE 0.3 is about 40 ms, 0.6 about 0.9 s, 0.75 about 2.3 s, 0.9 about 5 s.

## Measure it

On the `mini-j` branch, with the Mini-J app closed:

    Mini-J --modulecost my-module.sf000

On a Mac the program is `Mini-J.app/Contents/MacOS/Mini-J`. It plays the module, stands each stack at several of its snapshots, and prints the load of each track, how many buffers were late, and the dearest place.

Its percentages are for the computer it runs on, not a Pi. So measure `starter.sf000` on the same machine first and compare averages:

| Average, against STARTER | On a Pi |
|---|---|
| up to 1.5 times | comfortable (the stress module is about here, 57 %) |
| 1.5 to 2 times | fine, check the dear corner |
| about 2.3 times | Ion Tide: at the ceiling |
| more | expect dropouts |

It does not move the macros. The load shown at the top of the unit's web page is the final word.
