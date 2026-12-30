# Mini-J in its box

The four-track instrument with no screen: a Raspberry Pi 5 plays it, and the control board (Mini J fader module, rev A) is its panel. All of it is on the branch `mini-j`.

| Part | Where | What it is |
|---|---|---|
| The link | `box/link/minij_link.h` | The serial protocol, one file compiled into both ends |
| The board | `box/board/core.h`, `main.cpp` | Firmware for the RP2350B. `core.h` has no chip in it; `main.cpp` is the pins |
| The Pi | `Source/Box.h`, `Box.cpp` | `Mini-J --box`: the link to `MiniPanel`, the lights, the sound device, the log, the board's updates |
| The checks | `Source/BoxCheck.cpp` | `Mini-J --boxcheck`: the board's own `core.h` against the real engine over a pretended wire |
| Putting it in | `box/pi/` | Installer, service, card image, and the report on a test |
| Setup, Wi-Fi, updates | `box/update/` | docs/UPDATES.md |

## Wires

| Pi header | Board | |
|---|---|---|
| 4 | CHAIN IN 1 | 5 V |
| 6 | CHAIN IN 4 | ground |
| 8 (TX) | EXPANSION 4 | lights and updates to the board |
| 10 (RX) | EXPANSION 3 | the controls to the Pi |

CHAIN IN's two middle wires go nowhere: insulate them. Never have a computer on the board's USB-C while the Pi powers it.

## First time, for each unit

1. **Board alone, over USB-C, before any wire is on it.** Hold BOOT, tap RESET, let go of BOOT: a drive appears on the computer. Copy `minij_board.uf2` onto it. A dim amber light goes round each knob: it is running and waiting for the Pi.
2. **Card.** Raspberry Pi Imager, **Use custom**, `MiniJ_card.img.xz` (docs/UPDATES.md). Everything is on it.
3. **For a unit to work on, with a user and SSH,** instead: Raspberry Pi OS Lite (64-bit) with a user, Wi-Fi and SSH set; then from the Mac, in the Pi folder, `./put-on-pi.sh you@minij.local --builder`, and restart the Pi once.
4. **Wires.** Everything unplugged. Solder the four, then check with a meter: no short between 5 V and ground, and 5 V on the right one.
5. **Close it and turn it on.** The knobs light and it waits, stopped, with its macros where the faders stand. The two outer keys together start it, and stop it.

After that the board should not need its USB-C again: when the Pi has another version of the firmware (`/opt/mini-j/board`, which an update changes only when its release says so), it writes it over the wire as it starts (about ten seconds). **Do not cut the power during that.** If it happens in the last two seconds of it, the board has to be loaded over USB-C again.

## What the lights say

| | |
|---|---|
| Ring | the encoder's value; white a stack, blue a level, one of eleven colours a parameter (docs/MINI-J.md, The eleven). Just after a tap of the key, one light: which of them it is |
| Foot of the ring | the beat; faint and steady when stopped. **Red, the ring faint:** its track is muted. **Blinking red:** it goes out, or comes back, on the next beat |
| Light over a key | which of its four macros the fader has. **Blinking:** the fader is not where its macro is, and takes hold when it is brought there. This is only after changing module. A tap to another macro brings it in at the fader and puts the one before it to nought, as on Jumbo-J; and as the box starts, the macros go to the faders |
| A white ring breathing slowly (three seconds) | its stack is travelling by itself |
| Steady | it is in your hand, or has no travel |
| Pulsing (one second) | it is on its way back to its travel |
| Dark, light, dark | it has just been taken over, or let go |
| All rings alike, for a second | the module's number |
| Every light green | a USB stick was read and its modules are in. Red: at least one of its files could not be |
| Foot of the ring, brighter, stopped | it is joined to others on the network, or following a MIDI clock |
| Amber going round | the board has not heard from the Pi |
| Red going round | it had, and has lost it |

## Modules on a stick

In the app: MODULES, EXPORT. Copy the `.sf000` files to the top of a USB stick (FAT32 or exFAT). With the music stopped, put it in a USB port. The files are added to what is there, the first is loaded, and the two inner keys step through all of them. The same module exported again takes the place of the older one. If the stick has a folder called `REPLACE`, the files in it take the place of every module on the unit. It is mounted to be read only: pull it out when the lights have said so.

A module brings its room with it: which reverb SPACE is, how it is set, and its impulse response. EXPORT says what goes in the file and how large it is before it asks where to put it. A module from before there were rooms has none, and EXPORT offers to send the one it is in now. When a module is chosen while another plays, the old room goes on until the new one is read.

## Tempo

Hold the two left keys (1 and 2): the rings show the tempo, a digit on each (hundreds, tens, ones, tenths). Still holding: knob 2 changes the tens, knob 3 the ones, knob 4 the tenths, and key 4 is tap tempo. The mixer has the same. The range is 60 to 200.

A snapshot has no tempo, so a stack never changes it. A module can have one: it is set in the app, at the top of the main page, and goes into the file at EXPORT. The unit takes it only when the module is loaded with the music stopped and nobody else on the network playing. A module without one leaves the tempo as it is.

## Stacks

**How far a click goes.** An encoder on its stack goes by how fast it is turned: slowly (four clicks a second or fewer) the whole travel is 1024 clicks, at an ordinary pace 256, spun 48, with no step between the three. A pause of a third of a second or a turn the other way starts careful again.

**Travels.** A stack can turn itself. In the app: MODULES, a stack, TRAVEL. It is kept with the module and goes to the unit on the stick.

| | |
|---|---|
| START WITH RUN | it sets off when the music starts (a module's travels never start by being loaded while it plays) |
| WAY | once; back and forth; loop (jumps back to its beginning); drift (wanders between the two places, never outside them, the same way each time; press DRIFT again for another way) |
| CURVE | even, smooth, slow start, slow end. On a drift, of each of its legs |
| FROM, TO | OFF, any stop, or HERE: anywhere between two of them. AS IT STANDS: from wherever the knob is |
| OVER | a quarter of a bar to 16384 bars, or a second to eight hours. Of a back and forth, one way; of a drift, a leg |
| YOUR HAND | what an ordinary turn does. TAKES IT: the travel is over until the next RUN or START. MOVES IT: it goes on, that much further along. AND IT RETURNS: the same, and what you added goes away over the time you say |
| LET GO, IT | what happens after you take it over (below) and let it go. REJOINS ITS TIME: its clock has gone on meanwhile, and it comes back to where it would have been by now, over RETURNS IN. GOES ON FROM HERE: its clock has stood still, and from your place it goes to where that leg was going, in the time the leg had left |
| ALSO BLENDS | the steps' gates, and what their locks add, on the way to a stop whose N is lit (as velocities always do). Out unless pressed |
| REACHES | which parts of its tracks this stack moves |
| ALL STACKS | EACH TAKES OVER: as ever, whichever moves draws the set its way. ADDED TOGETHER: every stack adds what it does to the sound under all of them, so what is heard depends only on where the four stand. There a track's steps, effects, EQ bands and instrument, which cannot be added, are the first stack's that reaches them |

**Taking one over.** With the ring white, **press the encoder and turn it one click**, either way. The stack stays exactly where it is, for as long as you like, through STOP and RUN; the click itself moves nothing. Let go of the press and turn freely. The other stacks, the faders, the sequencer and everything else go on. **Press and turn again** and it goes back to its travel, smoothly, from where it is heard. Do it once more on the way and it stops there. One press does it once, however far you turn. If an ordinary turn has taken a stack (TAKES IT), the same gesture sends it back.

Pressing without turning is what it always was: short, the next mode; held for 0.45 s, the mute. So turn before then. With a track muted, a press brings the track back, and the next press can take its stack over. A travel that was stopped with STOP TRAVEL, or never set off, is not started by this.

With REJOINS ITS TIME, no end that went by meanwhile is run to. A loop that jumps back while its stack is returning is caught up with in the time that is left. Loading another module forgets who has what; nothing of it is saved in a module.

Stopped, a travel stands and waits. A change of tempo changes how fast the bars come, not where it is. Others on the network joining or moving the song do not move it.

It is worked out afresh from the song's position (or the samples played) a hundred times a second and never added up, and the set is brought there by the same code a hand's turn uses. None of it is on the sound's thread. A macro held up over a travel does what it does over a turn by hand. Checks: `Mini-J --stackcheck`.

**A unit under load.** `stress.sf000` has four stacks travelling at once, in ways that never line up. Load it from a stick and do the closed-box test with it. `/opt/mini-j/current/Mini-J --stackbench 5` renders five minutes of the same as fast as it can and says what it cost (stop the service first: `sudo systemctl stop minij`).

## Played from a phone, or another computer

The unit serves its own remote. On the same Wi-Fi, open **http://minij.local** on a phone, a tablet or a computer: the Mini-J itself, in 3D, with its lights as they are. Nothing is installed. (The first time, and where there is no Wi-Fi it knows, it has a network of its own: docs/UPDATES.md. If the name is not found, as on some Android phones, use the unit's address: `hostname -I` on the Pi says it.)

| | Fingers | Mouse | Keyboard |
|---|---|---|---|
| An encoder | slide up and down; tap it to press; hold it still to mute its track | drag, or the wheel; two clicks press; hold the second to mute | Q W E R press |
| A travelling stack | TAKE OVER and LET GO, under its knob | the same, or two clicks with the second dragged | |
| A fader | slide it | drag (SHIFT: finely) | |
| A key | as on the unit, two at once and all | click | 1 2 3 4 |
| RUN, next module | the buttons, or the two keys | the same | space, M |
| Look round it | drag beside it, two fingers to come closer, two taps to go back | drag, wheel, two clicks | 0 |

The module's name at the top opens the list of modules: pick one, or add one from a file on that device. It is taken in as one from a USB stick is, once the music is stopped. **Mini-J Remote** is the same as a Mac app, built beside Mini-J by `Build Mini-J.command`; module files can be dropped on its window.

Several can play at once, with the unit's own controls too. If a phone goes away with a key held, the key is let go. Anyone on the same network can play it, as with Link: `MINIJ_WEB=0` in `minij.service` takes the page away, `MINIJ_REMOTE=0` both. Nothing that comes this way can read a file, but for the box's own notes about its sound (**Updates**, **Save a report**). Anyone on the page can delete a module while the music is stopped (**Delete a module**, under the list; it asks once more). The last one cannot be deleted. An update sent this way goes in only if Mini-J's maker signed it. Anyone on the page can change its Wi-Fi settings while the music is stopped. Checks: `Mini-J --remotecheck`.

## Tracks

All four are the same: any engine on any of them, playing hits (one pitch, a decay) or notes (a pitch each step, a gate). The setting is PLAYS. The others duck under the first track that has KICK FORGE; with none, under track 1 if it plays hits; else under nothing. POCKET DEPTH at 0 leaves a track out of it.

## Clock

**Others on the network (Ableton Link).** A network cable from one Mini-J's LAN port to another's, or any number of them on a switch: they share the tempo, the bars, run and stop. A unit that comes changes nothing for one that plays; run pressed on it, it waits for the next bar everyone shares. The tempo set by hand on any one of them is everyone's. Each unit's mix is also a Link Audio channel, which Live 12.4 and later has as an input. Joined like this, a MIDI clock is ignored. `MINIJ_LINK=0` in the service turns it off. The installer sets the LAN port up so that a cable with no router works too. Checks: `Mini-J --linkcheck` (two whole instruments, listened to).

## Where its sound goes

On the page, tap the module's name, then **Sound output**. (In Mini-J Remote: click the name, Sound output.)

| | |
|---|---|
| Any that is plugged in | what it does unless told otherwise: the first USB interface it finds |
| An interface by name | that one, and which pair of its outputs. If it is not plugged in, any other is used and the page says so |
| Bluetooth headphones | put them in pairing mode, Look for headphones, choose them. Joined again by themselves after that; Forget lets them go. Their level is set here |

It is kept, and is the same after a restart. Changing it while it plays makes a gap.

Bluetooth is heard late, often by a fifth of a second: fine to listen to, no good for playing in time by ear. The unit's own timing, Link and Link Audio are not touched by it. If it breaks up, use the LAN port or a 5 GHz network for the page: the Pi's Wi-Fi and Bluetooth share an aerial. One ear going, then a stutter, is that link giving out. If they stop taking sound they are begun again, and joined again if need be, by themselves. Right after it has gone quiet, `/opt/mini-j/headphones` on the Pi prints what happened.

**No interface.** With no USB audio interface plugged in, the unit plays all the same and sends its mix to the network, for the mixer or Live. Plug one in and it takes it up; pull it out and it goes on without.

## The same box as the mixer

Hold all four keys for two seconds: it restarts as the mixer, and stays the mixer until they are held again. It needs a USB audio interface or DAC; the Mini-Js that play into it need none. Everyone goes to one network switch. It finds them by itself, up to eight, and one that is unplugged and comes back gets the channel it had.

| Control | Does |
|---|---|
| Fader | the player's level (four fifths up is as it comes; the top is 6 dB more) |
| Encoder, turned | FILTER (white): left takes the top off, right the bottom, the middle nothing. ECHO (blue). BASS (orange): left none of it, right twice it |
| Encoder, pressed | the next of the three |
| Encoder, held | that one back to where it does nothing |
| Key, tapped | mute on the next beat, and back |
| Key, held | only this player, for as long as it is held |
| 1 and 4 together | everyone starts on the next bar, or stops |
| 2 and 3 together | the next four players, when there are more than four |
| Ring | how loud the player is, 3 dB a light; what the encoder is set to while it is turned |
| Foot of the ring | the beat; red: muted |
| Key light | green: heard. Dim red: muted. Amber: alone. Blinking: the fader is not where the level is |

Everyone is held back by the same time, so they stay together. It starts at 20 ms and grows by 4 ms whenever a sound came too late, to 120 at most; the log says so (`held_ms`). It stays there until the next start.

`MINIJ_MIXER=1` in the service makes it the mixer whatever the keys say. Checks: `Mini-J --mixcheck`.

## MIDI clock

While it plays, it sends start, stop and clock to every MIDI port. If clock from another device arrives while it is stopped, it follows that instead: start, stop and tempo; and goes back to its own two seconds after the other's has gone. Notes on channels 1 to 4 play tracks 1 to 4. Its USB ports are hosts: two Mini-Js are joined with a USB MIDI interface on each and a MIDI cable.

## The closed-box test

Start it with the two outer keys and leave it playing for an hour with the lid on, then on the Pi: `/opt/mini-j/report.py`. It passes on an hour run, under 80 C, no late buffer, nothing wrong with the supply, no silence, and nothing lost on the wire. A line a second is kept in `~/.config/Mini-J/box/`, for the last 30 starts.

While you play, the line under the module's name on the web page (and in Mini-J Remote) says **no dropouts**, or how many there have been since that module came on, and turns orange for ten seconds at each new one. It counts a buffer that was not ready in time, or a sound interface that ran dry. Each can be a click. What Bluetooth headphones lose over the air is not seen by it.

## The sound's place on the Pi

One of the four cores is kept for the thread that makes the sound (`isolcpus=3 irqaffinity=0-2`, put in `/boot/firmware/cmdline.txt` by the installer; the file as it was is beside it as `cmdline.txt.before-minij`), and it goes before every other thread, Link's among them. Measured on a Pi 5 with no heatsink, `--stackbench`: four stacks travelling take 54% of the time on average and 70% at the longest, none late. A line of the log says what the thread was given (`rt`, `core`), how many buffers were late (`late`) and how many of those were its own work (`late_own`). `each_late` has every one of them: how long ago, the beat, which tracks were crossing between two instruments (`cross`: 1, 2, 4, 8), how many notes began in it, and the milliseconds spent on each track, the effects, the returns and the master. `stacks` and `faders` are where they stood. The load the page shows is an average: one buffer can be late with it at 40%. `Mini-J --roomsweep FILE.sf000` moves one control of the room at a time and times each buffer.

## Never tried on the real thing

A Pi 5 has run it, with no board and no interface, heard in Live over Link Audio. The rest is checked in simulation. To look at first, in this order:

- **The lights' data level.** The chain runs on 5 V and is fed 3.3 V. Some of this maker's lights take that and some ask for 3.5 V. If they flicker or show wrong colours, this is the likely cause.
- **Which way an encoder counts:** `kTurnSign` in `core.h`. **Which end of a fader is up:** `kFaderFlips`.
- **The light's current:** 5 mA a colour is assumed. The board's log line `light_ma` is worked out, not measured.
- **The update's last step** (the board writing over its own firmware) is compiled and read through, not run.
- **How much of the Pi the engine takes**, and so whether 128 samples a buffer is right (`MINIJ_BUFFER` in the service).

## Building

- Board: `box/build-board.sh`
- Pi: `SF000_MINI=1 ./build.sh` on the Pi itself, or cross-compiled with `box/pi/arm64.cmake`
