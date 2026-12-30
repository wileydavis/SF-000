# Mini-J

The four-lane instrument, on the branch `mini-j`. It is the same program as Jumbo-J with seven of its lanes put away: the same engine, snapshots, stacks, macros and modules, so a module made in one is a module in the other. `sf0::mini::on` (Source/Mini.h) says which instrument the program is, settled once in `initialise`, before anything is made.

- **Build it:** double-click `Build Mini-J.command` (or `SF000_MINI=1 ./build.sh`). It goes into `build-mini/` as `Mini-J.app`, beside Jumbo-J and never instead of it.
- **Or, from a Jumbo-J build:** `--mini` on the command line.
- **Its library is its own:** `~/Library/Application Support/Mini-J`, recordings in `Music/Mini-J`. It never looks for, opens or copies the SF-000 library, and both may be open at once.
- **Its checks:** `Mini-J --minicheck`.

## The lanes

KICK (`kick`), HAT (`closed_hat`), LANE 3 (`bass`), LANE 4 (`lead`). A lane keeps the slug it has in Jumbo-J, so snapshots are the same file. The other seven are not shown, not played and not worked out.

## The front panel (Source/MiniPanel.h)

All of its behaviour is one class with no screen and no wire in it. The box in the deck, drawn in 3D where Jumbo-J has its PBF4, drives it with the mouse; the board in the real box is to drive it over its serial link, so the two cannot come to differ.

| | |
|---|---|
| Fader | its macro, always |
| Encoder, turned | STACK (white ring), LEVEL (blue), or one of eleven parameters, each its own colour |
| Encoder, pressed | the next of those three |
| Encoder, pressed and turned a click | in STACK, on a stack that travels by itself: it is yours, exactly where it is, until you do it again. Then it goes back to its travel (docs/BOX.md, Taking one over). The ring breathes slowly while a stack travels, is steady in your hand, and pulses while it returns |
| Encoder, turned, in PARAMETER | what you add stays on that parameter, on top of whatever the stacks, their travels and the faders do. While something is added the key breathes, and a screen says how much (CUT +15) |
| Encoder, pressed twice quickly, in PARAMETER | what was added to that parameter eases away in 80 ms; the encoder stays in PARAMETER. 280 ms at most between the two; 450 with a mouse, a phone or a remote |
| Encoder, held | its lane is muted on the next beat, and stays muted. A press then brings it back on the next beat (several pressed inside one beat come back together); it turns as ever meanwhile |
| Key, tapped | the fader's next macro; in PARAMETER, the next of the eleven |
| Key, held | in STACK its live effect (riser, impact, tape stop, stutter); in LEVEL and PARAMETER the lane drops out |
| Two outer keys | run or stop |
| Two inner keys | the next module |

**The eleven**, in the same places on every track. The short names and colours are written down once, in `Source/HandTable.h`; what each turns is `Session::handDest`.

| Light | Name | Colour | SYNTH | SAMPLE | KICK FORGE |
|---:|---|---|---|---|---|
| 1 | GATE | red | GATE, or DECAY on a track that plays hits | the same | the same |
| 2 | DENS | orange | DENSITY | the same | the same |
| 3 | FILT | yellow | the track's FILTER, from the middle | the same | the same |
| 4 | CUT | green | CUTOFF | CUTOFF | TONE |
| 5 | RES | mint | RES | RESONANCE | BODY |
| 6 | ENV | cyan | ENV AMT | ENV AMOUNT, from the middle | IMPACT |
| 7 | CHAR | sky blue | SHAPE | POSITION | CHARACTER |
| 8 | DRIVE | blue | DRIVE | DRIVE | DRIVE |
| 9 | TUNE | indigo | TUNE, from the middle | TUNE | TUNE |
| 10 | SND A | violet | the track's own SEND A | the same | the same |
| 11 | SND B | magenta | the track's own SEND B | the same | the same |

**Two things the ring says.** Tap the key and one light shows which of the eleven you are on, for half a second. Then it becomes the value, and stays that, moving with the stacks, their travels and the faders. Turn the encoder and it is the value at once. A sampler's CUT, RES and ENV are in its CONFIG and on no knob of the deck in Jumbo-J; what a hand adds to them is a push, as a macro's is, so the values themselves stay as the set has them.

**DRY** is how much of a track goes straight to the mix. It is taken off after the sends, so at nothing the track is heard only through DUB and SPACE, and goes on feeding them. It is beside SEND A on the app's main page and with the sends on a track's own page. A macro reaches it, and a stack that moves SENDS moves it. Another module starts with every track at full.

**A macro's targets each have a shape.** MODULES, a fader, SHAPE on any of its targets: which stretch of the fader it answers to, what it adds at the start and at the end, and the way between (LINEAR, SLOW START, SLOW END, SMOOTH, or POINTS you put and drag). The white line is where the fader is now. COPY and PASTE take a shape to another target; RESET makes it a plain line. So one fader can bring a track's send up early and let its direct sound go late. Checks: `Mini-J --drycheck`.

**What a hand adds** is kept apart from the set (`Session::handTurn`): where a parameter ends up is what the stacks make it, and the macros, and the hand, held between nothing and full. Carried past an end it is not lost, and turning further out at an end stores nothing up. It lasts through mutes, stops, modes, stacks and travels, until it is put back, another module is loaded or the Mini-J starts again. It is in no module, session or export. CUT to TUNE keep to their own instrument: change it and they wait, and are there again when it is back. A snapshot taken on the Mac holds what is heard, this with it. A knob turned on its lane's own page is simply at that place, and what was added to it is gone.

With a mouse, a click only takes hold of an encoder: drag it to turn it, or use the wheel over it (SHIFT: finely). **Double-click it** to press it, for the next mode; double-click and drag on the second click to take over a stack that travels, or to let it go; two double-clicks one after the other put a parameter back; double-click and hold to mute its lane, and double-click to bring it back. SHIFT and a click hold a key down, and the next key clicked is pressed with it.

## A module's room, and REGEN (Source/SessionRoom.inc, suite/modules/RoomLoop.h)

Each module keeps its own SPACE (`FORMAT.md`, "A module's room"). `Session::roomLoad` asks for it, TERROIR's worker reads every file to one side (`Module::stage`), and `Session::roomSettle` puts it in whole: files, CONFIG, knobs, reverb, then the macros' ties. Another module chosen meanwhile drops what was being read. RUN waits for a room that is on its way (4 s at most). A missing file leaves the room that plays, and `roomSays()` names the module's place and file.

The room is changed by a hand on SPACE's CONFIG or knobs, a file put on it, or its MODEL. What snapshots, macros and a player's own offsets do is not written into it.

**REGEN and DAMPING** are the last two in a convolution's CONFIG (TIME, fourth row). At nought the module is what it was, to the bit. The wet sound, before FREEZE, WIDTH and DUCK, goes back into the convolution in mono after a 30 ms delay that drifts by up to 4 ms, cut under 130 Hz and closed from 4.2 kHz to 1.6 kHz by DAMPING. Against whistles: each response is measured by quarter octaves when it is built and its strong bands evened; a band that stands over its neighbours for more than 140 ms is turned down in 0.12 s and let up in 4 s; the same for everything over 1.1 kHz against the body; each band has a level of its own it is held under, so a chord stays a chord; the whole is held under -14 dB, and peaks are rounded. A room that is itself one ringing note will hold that note.

`--roomcheck` tests both. `--roomplay FILE.sf000 DIR rise|throw|slow|edge|kill|long [noregen]` plays the listening tests, the room alone beside the whole.

## The screen

Jumbo-J's deck with the box in the PBF4's place, between the two EN16s and their panels (Source/MiniFront.inc). The three mixers' places above are covers. Each bank has the eleven in the same order, read as a page is, each with its colour over it; then LEVEL, one more of the instrument's own (ENV DECAY, SIZE or GROUND) and EQ LOW, MID and HIGH. A thin line in its colour and a turned-down corner mark the one that track's encoder is on. What there is no room for (ACCENT; SCAN, SPREAD, ATTACK and RELEASE; the kick's POSITION) is in the track's editor, in its place there. A real EN16 has the same order; its presses are where they were. Taking hold of an encoder brings its lane to its side: the kick and the hat on the left, lanes 3 and 4 on the right. What those places had and a module still needs is elsewhere: NOTES is in the top bar, and SEND A is the first of the four knobs at the foot of each panel.

## Not in it

Rabbit Hole (its source is untouched; only the way into it is left out) and arrangements.

## The box itself

The engine with no screen, the board's firmware and how they are put together: docs/BOX.md.

## Still to do

Sending a module to the box over USB-C (a USB stick does it now: EXPORT on MODULES; docs/BOX.md).
