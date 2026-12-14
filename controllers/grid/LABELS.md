# SF-000 on the Grid: what every control does

Made by `make.py` from `sf000-grid-v1.json`. The element numbers are the Grid's; which is where on the real module is unverified until IDENTIFY has been run (README).

## MIX_LEFT (EF44, channel 1)

Revision 7: an encoder's light is on its fader's LED, and a fader's on its encoder's.

| Element | Turn | Press | Held and turned |
|---|---|---|---|
| 0 encoder | KICK SEND A / DUB (SEQ: its page of sixteen steps) | select KICK (LEFT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 1 encoder | RUMBLE SEND A / DUB (SEQ: its page of sixteen steps) | select RUMBLE (LEFT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 2 encoder | CLOSED HAT SEND A / DUB (SEQ: its page of sixteen steps) | select CLOSED HAT (LEFT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 3 encoder | OPEN HAT SEND A / DUB (SEQ: its page of sixteen steps) | select OPEN HAT (LEFT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 4 fader | KICK level | | |
| 5 fader | RUMBLE level | | |
| 6 fader | CLOSED HAT level | | |
| 7 fader | OPEN HAT level | | |

## MIX_CENTER (EF44, channel 2)

Revision 7: an encoder's light is on its fader's LED, and a fader's on its encoder's.

| Element | Turn | Press | Held and turned |
|---|---|---|---|
| 0 encoder | CLAP SEND A / DUB (SEQ: its page of sixteen steps) | select CLAP (LEFT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 1 encoder | PERC SEND A / DUB (SEQ: its page of sixteen steps) | select PERC (LEFT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 2 encoder | BASS SEND A / DUB (SEQ: its page of sixteen steps) | select BASS (RIGHT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 3 encoder | LEAD SEND A / DUB (SEQ: its page of sixteen steps) | select LEAD (RIGHT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 4 fader | CLAP level | | |
| 5 fader | PERC level | | |
| 6 fader | BASS level | | |
| 7 fader | LEAD level | | |

## MIX_RIGHT (EF44, channel 3)

Revision 7: an encoder's light is on its fader's LED, and a fader's on its encoder's.

| Element | Turn | Press | Held and turned |
|---|---|---|---|
| 0 encoder | CHORD SEND A / DUB (SEQ: its page of sixteen steps) | select CHORD (RIGHT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 1 encoder | PAD SEND A / DUB (SEQ: its page of sixteen steps) | select PAD (RIGHT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 2 encoder | VOICE SEND A / DUB (SEQ: its page of sixteen steps) | select VOICE (RIGHT); chosen already, a tap: SEQ | SEND B / SPACE (SEQ: the pattern's LENGTH) |
| 3 encoder | DUB return LEVEL | select MASTER (RIGHT) | SPACE return LEVEL |
| 4 fader | CHORD level | | |
| 5 fader | PAD level | | |
| 6 fader | VOICE level | | |
| 7 fader | MASTER output | | |

## BANK_LEFT (EN16, channel 4)

| Element | Turn (PERFORM) | Held and turned (PERFORM) | Turn (MASTER selected, RIGHT only) | Press |
|---|---|---|---|---|
| 0 | ENGINE 1 | - | KICK FILTER | RUN/STOP |
| 1 | ENGINE 2 | - | RUMBLE FILTER | CAPTURE |
| 2 | ENGINE 3 | - | CLOSED HAT FILTER | PREV CUE |
| 3 | ENGINE 4 | - | OPEN HAT FILTER | NEXT CUE |
| 4 | ENGINE 5 | - | CLAP FILTER | MORPHS CUE/LIVE |
| 5 | ENGINE 6 | - | PERC FILTER | (none) |
| 6 | ENGINE 7 | - | BASS FILTER | TAKE CUE |
| 7 | ENGINE 8 | - | LEAD FILTER | FINE |
| 8 | DECAY | - | CHORD FILTER | MUTE |
| 9 | DENSITY | - | PAD FILTER | FILL |
| 10 | FILTER | - | VOICE FILTER | SET REC |
| 11 | LEVEL | - | DUB LEVEL | LIVE INPUT |
| 12 | SEND B | INSERT 1 MIX | SPACE LEVEL | (none) |
| 13 | LOW | INSERT 2 MIX | DRUM BUS LEVEL | (none) |
| 14 | MID | INSERT 3 MIX | GLIDE | (none) |
| 15 | HIGH | - | TEMPO | NOTE REC |

In SEQ (its lane's EF44 knob tapped while chosen) encoder N is step N of the page: a tap lights a dark step or chooses a lit one, two taps within 350 ms put it out, a turn is its velocity (a dark step turned is chosen, not lit), a step held and a later one pressed is a tie, a white (tied) step tapped chooses the step its tie begins on and two taps undo the tie. The screen's 4x4 below that side's CONFIG shows the same steps (SEQ there is the same state).

## PERFORMANCE (PBF4, channel 5)

| Element | Control |
|---|---|
| 0 pot | MORPH 1 |
| 1 pot | MORPH 2 |
| 2 pot | MORPH 3 |
| 3 pot | MORPH 4 |
| 4 fader | MACRO 1 |
| 5 fader | MACRO 2 |
| 6 fader | MACRO 3 |
| 7 fader | MACRO 4 |
| 8 button | tap: fader 1's next macro; held: RISER |
| 9 button | tap: fader 2's next macro; held: IMPACT |
| 10 button | tap: fader 3's next macro (SEQ: the chosen step's note up); held: TAPE STOP |
| 11 button | tap: fader 4's next macro (SEQ: the chosen step's octave up); held: STUTTER |

## BANK_RIGHT (EN16, channel 6)

| Element | Turn (PERFORM) | Held and turned (PERFORM) | Turn (MASTER selected, RIGHT only) | Press |
|---|---|---|---|---|
| 0 | ENGINE 1 | - | KICK FILTER | RUN/STOP |
| 1 | ENGINE 2 | - | RUMBLE FILTER | CAPTURE |
| 2 | ENGINE 3 | - | CLOSED HAT FILTER | PREV CUE |
| 3 | ENGINE 4 | - | OPEN HAT FILTER | NEXT CUE |
| 4 | ENGINE 5 | - | CLAP FILTER | MORPHS CUE/LIVE |
| 5 | ENGINE 6 | - | PERC FILTER | (none) |
| 6 | ENGINE 7 | - | BASS FILTER | TAKE CUE |
| 7 | ENGINE 8 | - | LEAD FILTER | FINE |
| 8 | DECAY | - | CHORD FILTER | MUTE |
| 9 | DENSITY | - | PAD FILTER | FILL |
| 10 | FILTER | - | VOICE FILTER | SET REC |
| 11 | LEVEL | - | DUB LEVEL | LIVE INPUT |
| 12 | SEND B | INSERT 1 MIX | SPACE LEVEL | (none) |
| 13 | LOW | INSERT 2 MIX | DRUM BUS LEVEL | (none) |
| 14 | MID | INSERT 3 MIX | GLIDE | (none) |
| 15 | HIGH | - | TEMPO | NOTE REC |

In SEQ (its lane's EF44 knob tapped while chosen) encoder N is step N of the page: a tap lights a dark step or chooses a lit one, two taps within 350 ms put it out, a turn is its velocity (a dark step turned is chosen, not lit), a step held and a later one pressed is a tie, a white (tied) step tapped chooses the step its tie begins on and two taps undo the tie. The screen's 4x4 below that side's CONFIG shows the same steps (SEQ there is the same state).
