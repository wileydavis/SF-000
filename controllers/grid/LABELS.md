# SF-000 on the Grid: what every control does

Made by `make.py` from `sf000-grid-v1.json`. The element numbers are the Grid's; which is where on the real module is unverified until IDENTIFY has been run (README).

## MIX_LEFT (EF44, channel 1)

| Element | Turn | Press | Held and turned |
|---|---|---|---|
| 0 encoder | KICK SEND A / DUB | select KICK (LEFT) | SEND B / SPACE |
| 1 encoder | RUMBLE SEND A / DUB | select RUMBLE (LEFT) | SEND B / SPACE |
| 2 encoder | CLOSED HAT SEND A / DUB | select CLOSED HAT (LEFT) | SEND B / SPACE |
| 3 encoder | OPEN HAT SEND A / DUB | select OPEN HAT (LEFT) | SEND B / SPACE |
| 4 fader | KICK level | | |
| 5 fader | RUMBLE level | | |
| 6 fader | CLOSED HAT level | | |
| 7 fader | OPEN HAT level | | |

## MIX_CENTER (EF44, channel 2)

| Element | Turn | Press | Held and turned |
|---|---|---|---|
| 0 encoder | CLAP SEND A / DUB | select CLAP (LEFT) | SEND B / SPACE |
| 1 encoder | PERC SEND A / DUB | select PERC (LEFT) | SEND B / SPACE |
| 2 encoder | BASS SEND A / DUB | select BASS (RIGHT) | SEND B / SPACE |
| 3 encoder | LEAD SEND A / DUB | select LEAD (RIGHT) | SEND B / SPACE |
| 4 fader | CLAP level | | |
| 5 fader | PERC level | | |
| 6 fader | BASS level | | |
| 7 fader | LEAD level | | |

## MIX_RIGHT (EF44, channel 3)

| Element | Turn | Press | Held and turned |
|---|---|---|---|
| 0 encoder | CHORD SEND A / DUB | select CHORD (RIGHT) | SEND B / SPACE |
| 1 encoder | PAD SEND A / DUB | select PAD (RIGHT) | SEND B / SPACE |
| 2 encoder | VOICE SEND A / DUB | select VOICE (RIGHT) | SEND B / SPACE |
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
| 12 | SEND B | INSERT 1 MIX | SPACE LEVEL | VIEW |
| 13 | LOW | INSERT 2 MIX | DRUM BUS LEVEL | PAGE PREV |
| 14 | MID | INSERT 3 MIX | GLIDE | PAGE NEXT |
| 15 | HIGH | - | TEMPO | NOTE REC |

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
| 8 button | FILL LEFT |
| 9 button | DUB THROW LEFT |
| 10 button | SPACE THROW RIGHT |
| 11 button | FILL RIGHT |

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
| 12 | SEND B | INSERT 1 MIX | SPACE LEVEL | VIEW |
| 13 | LOW | INSERT 2 MIX | DRUM BUS LEVEL | PAGE PREV |
| 14 | MID | INSERT 3 MIX | GLIDE | PAGE NEXT |
| 15 | HIGH | - | TEMPO | NOTE REC |
