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
| Encoder, turned | STACK (white ring), LEVEL (blue), or one of four parameters (red, orange, yellow, green) |
| Encoder, pressed | the next of those three |
| Encoder, pressed and turned a click | in STACK, on a stack that travels by itself: it is yours, exactly where it is, until you do it again. Then it goes back to its travel (docs/BOX.md, Taking one over). The ring breathes slowly while a stack travels, is steady in your hand, and pulses while it returns |
| Encoder, turned, in PARAMETER | what you add stays on that parameter, on top of whatever the stacks, their travels and the faders do. While something is added the key breathes, and a screen says how much (CUTOFF +15) |
| Encoder, pressed twice quickly, in PARAMETER | what was added to that parameter eases away in 80 ms; the encoder stays in PARAMETER. 280 ms at most between the two; 450 with a mouse, a phone or a remote |
| Encoder, held | its lane is muted on the next beat, and stays muted. A press then brings it back on the next beat (several pressed inside one beat come back together); it turns as ever meanwhile |
| Key, tapped | the fader's next macro; in PARAMETER, the next parameter |
| Key, held | in STACK its live effect (riser, impact, tape stop, stutter); in LEVEL and PARAMETER the lane drops out |
| Two outer keys | run or stop |
| Two inner keys | the next module |

The four parameters: GATE (DECAY on a drum), DENSITY, FILTER, and CHARACTER on KICK FORGE, CUTOFF on SYNTH, POSITION on SAMPLE.

**What a hand adds** is kept apart from the set (`Session::handTurn`): where a parameter ends up is what the stacks make it, and the macros, and the hand, held between nothing and full. Carried past an end it is not lost, and turning further out at an end stores nothing up. It lasts through mutes, stops, modes, stacks and travels, until it is put back, another module is loaded or the Mini-J starts again. It is in no module, session or export. CUTOFF, POSITION and CHARACTER keep to their own instrument. A snapshot taken on the Mac holds what is heard, this with it. A knob turned on its lane's own page is simply at that place, and what was added to it is gone.

With a mouse, a click only takes hold of an encoder: drag it to turn it, or use the wheel over it (SHIFT: finely). **Double-click it** to press it, for the next mode; double-click and drag on the second click to take over a stack that travels, or to let it go; two double-clicks one after the other put a parameter back; double-click and hold to mute its lane, and double-click to bring it back. SHIFT and a click hold a key down, and the next key clicked is pressed with it.

## The screen

Jumbo-J's deck with the box in the PBF4's place, between the two EN16s and their panels (Source/MiniFront.inc). The three mixers' places above are covers. Taking hold of an encoder brings its lane to its side: the kick and the hat on the left, lanes 3 and 4 on the right. What those places had and a module still needs is elsewhere: NOTES is in the top bar, and SEND A is the first of the four knobs at the foot of each panel.

## Not in it

Rabbit Hole (its source is untouched; only the way into it is left out) and arrangements.

## The box itself

The engine with no screen, the board's firmware and how they are put together: docs/BOX.md.

## Still to do

Sending a module to the box over USB-C (a USB stick does it now: EXPORT on MODULES; docs/BOX.md).
