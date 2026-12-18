# Quickstart

From a fresh pull to a saved module in a few minutes. Build 175 or later.

## 1. Build and start the instrument

```sh
cd /Users/wiley/Developer/SF-000 && git pull && ./build.sh && open build/SF000_artefacts/Release/SF-000.app
```

The bridge starts with the instrument. It listens on this computer only.
(To run without it: `SF000_NO_BRIDGE=1`.)

## 2. Open the reference tool

In the instrument: **SETUP**, the **CUE** row, **OPEN TOOLS** (at the right).

Your browser opens `http://127.0.0.1:47800/`. The page is served by the
instrument itself; nothing is loaded from the Internet. The badge at the top
says **connected**.

From a terminal instead:

```sh
SF=/Users/wiley/Developer/SF-000/build/SF000_artefacts/Release/SF-000.app/Contents/MacOS/SF-000
$SF --authoring open          # opens the same page, paired, in your browser
$SF --authoring bridge        # only prints where the bridge is
```

## 3. Choose a snapshot and open a draft

1. Under **1. Choose a snapshot**, click a snapshot. Filter by name if the
   list is long.
2. **Module**: leave it on *A new, empty module*, or pick a copy of one you
   have.
3. Press **Open draft**. The badge shows `draft: <name> · ready`.

The draft is a copy in a second engine. The set you are playing is not
touched, and stays untouched through everything below.

## 4. Hear it

1. If your audio device has only one output pair (laptop speakers, AirPods),
   select **Main outputs 1/2**. With an interface that has outputs 3/4, leave
   it on **Cue outputs 3/4**.
2. Press **Play**. The snapshot loops. The line under the buttons says what
   is audible and why not if it is not.

If the instrument's clock is running, the draft follows it. If it is stopped,
the draft runs on its own.

## 5. Edit and teach a macro

1. Under **3. Edit**, pick a lane. Move a slider on the **Panel** tab: you
   hear it. The dot (●) marks what a macro can learn.
2. Under **4. Macros**, press **Learn** on fader **F1**. The fader goes to
   full and the card is outlined.
3. Move the controls to where the macro's full turn should take them: panel
   sliders, **CONFIG a macro can learn**, or drag steps on the **Step
   velocity** tab (drag a dark step up to bring it in).
4. Press **Capture**. The macro's ties are listed under the fader with their
   amounts, grouped under the lane (or return, or master) each belongs to:
   **7 BASS** then `FILTER`, **3 CLOSED HAT** then `STEPS · STEP 7 VELOCITY`,
   `CONFIG · MOTION 1 · AMOUNT`. Hover a row for its full name and target id.
5. Drag the fader from 0 to 1 and listen. Edit an amount, or remove a tie
   with ×.
6. **Cancel** instead of Capture puts everything back as it was before Learn.

More macros: press bank slot **2**, **3** or **4** on the fader, then
**Learn** again. Switching slots drops the outgoing macro's contribution and
the incoming one acts at the fader's position.

Stack knobs: pick a stack, select a snapshot in the library list, tick the
lanes it should take (none ticked means the whole rig) and N / M, press **Add
the selected snapshot as a stop**. Sweep the knob with the slider.

## 6. Save, reopen, export

1. Under **5. Save**, name the snapshot and the module. Tick a fader to keep
   its macro as a separate macro too.
2. Press **Save to the library**. The result says what was saved and whether
   it has been written to disk.
3. On the instrument: **LIBRARY → MODULES**. The module is there. Put it
   **INTO THE CHASSIS** to play it. The new snapshot is in the library list.
4. Quit and restart the instrument: both are still there.
5. **Export draft as .sf000** downloads the module with every snapshot
   and audio file it needs.
6. **Close draft** when done. **Close and keep for later** leaves it
   recoverable; it is listed on this page next time.

## 7. Keep things as files, and bring them back

Anything in the library can be a file kept anywhere: a folder per project, a
drive, a message to someone.

**Out.** On the page, under **Library files**: pick a module, arrangement,
macro, stack knob, palette or performance (or select a snapshot in the list
and pick "The snapshot selected above") and press **Export as .sf000**. The
file holds that thing, every snapshot it needs and every audio file those
snapshots use.

**In.** Any of these, whichever is nearest to hand:

- Drag the file from Finder onto the instrument's window. The instrument
  shows what the file holds and asks; press **TAKE IT IN**.
- Double-click the `.sf000` file. SF-000 starts if it is not running, then
  asks the same way.
- On the page: **Library files → Import**, choose the file, read the plan,
  press **Import into the library**.

Importing never loads anything and never changes what is playing. A module
that came in is under **LIBRARY → MODULES**; put it **INTO THE CHASSIS** to
play it. An arrangement is under **LIBRARY → ARRANGEMENTS**.

If the library already has the same thing, nothing is added twice. If it has
something by the same identity with different content, the instrument says
so and offers **AS COPIES**.

## 8. The same from a script

Python (standard library only):

```sh
cd /Users/wiley/Developer/SF-000/authoring/examples
python3 learn_macro.py "SNAP 008" --route main
```

Node 18 or later:

```sh
node learn_macro.mjs "SNAP 008" --route main
```

Both read `~/Library/Application Support/SF-000/authoring/bridge.json` to
find and pair with the running instrument.

## 9. With the instrument closed

```sh
$SF --authoring list                                   # what the library holds
$SF --authoring catalog --out ~/Desktop/catalog.json   # every target, by name
$SF --authoring export ~/Desktop/mine.sf000 --root module:<id from list>

cd /Users/wiley/Developer/SF-000/authoring/examples
python3 build_module.py ~/Desktop/mine.sf000 ~/Desktop/catalog.json ~/Desktop/built.sf000
$SF --authoring validate ~/Desktop/built.sf000     # the instrument's own check; changes nothing
$SF --authoring import   ~/Desktop/built.sf000     # installs it (the instrument must not be running)
# or, with the instrument running: drop built.sf000 on its window
```

With no arguments the example scripts use the fixtures in
`authoring/fixtures/`.

## If something does not work

| What you see | What it means |
| --- | --- |
| The page says *not paired* | It was opened without a launch secret (a bookmark, or after the instrument restarted). Press OPEN TOOLS again. |
| *Playing, but not audible* | No route. Select **Main outputs 1/2**. |
| `AUDIO_UNAVAILABLE` / draft *suspended* | The second rig is not running (it is restarted automatically; SETUP's CUE line says what it is doing). The draft is kept and comes back by itself. |
| `BUSY` when saving a module | That module is loaded in the instrument. Open the draft as a copy (the default), or load another module on the instrument first. |
| `NOT_LEARNABLE` during Learn | A macro cannot learn that control (a menu or switch). Finish or cancel Learn first. |
| Exit status 3 from `--authoring import` | The library is open in the running instrument. Import through the page, or quit the instrument. |

Next: [INTEGRATION.md](INTEGRATION.md) for writing your own tool,
[PROTOCOL.md](PROTOCOL.md) for every call.
