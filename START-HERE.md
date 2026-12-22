# Jumbo-J R9.2 (SF-000)

**Dec 22: this is `main` now.** Grid R9.1 was merged into `main` (47d7c2e) and the `grid` branch is retired; `main` before it was Build 178 (5f4bdd0). Rabbit Hole is developed on `codex/rabbit-hole` by ChatGPT/Codex: see "Development coordination" in AGENTS.md.

R7 (Dec 21, Claude) is R6 at b6e2897 with the fixes of the audit of that day: DECISIONS.md, 900 to 915. It keeps the existing app identity and shared library. Back up your current session before rehearsing.

R8 (Dec 21, Claude) adds to it: DECISIONS.md, 923 to 934. **MODULES**, **ARRANGE** and **LIBRARY** on the top bar are pages of the whole instrument now, each with the same snapshot organizer; press the lit key again for the deck. Every knob has a faint light under it in its side's colour, as far round as the knob is turned; a knob gliding pulses slowly with a white dot where it will stop; GLIDE taken on an EN16's first encoder shows on that bank's screen EN16.

R9 (DECISIONS.md, 938 to 943): a lane's panel opens and shuts with the deck sliding over it, drawn by the stage (in 3D; on the flat screen it is simply there). A lane's CONFIG on the expanded panel is drawn at the deck's size: SETUP, SOURCE, SHAPE and MOTION as keys, the deck's knobs with each one's value under it, and the lane's three inserts as a row of cards under it (MORE on a card puts the rest of that insert up in the page's place).

R9.2 (DECISIONS.md, 950 and 951): the knobs' underglow is fainter and thinner and stays close to the knob; the app has a Jumbo-J icon.

R9.1 (DECISIONS.md, 944): on the expanded panel SYNTH's display and SAMPLE's are the whole width of the panel (each was a third of it).

R8.1 mends two things in SYNTH (DECISIONS.md, 935 and 936): in MONO a hit that lands while the note before still sounds no longer clicks, and UNISON turns smoothly between its whole numbers (the next copy comes in gradually).

What changed for the hands in R7: the EQ's dots drag again in every view; KILL follows one rule (below); names are spelt out everywhere but on knobs; a module that restarts mid-set no longer moves the mix; the flat view paints in about a third of the time.

- Click the lane title and arrow to slide its editor out. Click the same spot to close it, or press F1. **BOTH** shows both lanes. The header menu holds the analyzer views, device settings, Tools, stage controls and full panic.
- Choose **PIN 1** through **PIN 4** in the wide editor. Pick a lane knob or eligible configuration parameter. Pins belong to the session by lane and engine. Choosing Restore default removes that override.
- Each outboard LED row shows 16 sixteenths. Dim repeats show how shorter patterns cycle across 16 bars. The underlying Grid format still holds up to 128 distinct steps. Click any LED to toggle its step. Clicking a dim repeat edits the original step.
- In **SEQ**, scroll over the four-row LED bank to reach later steps. Clicking a step brings its page to the EN16. Press an empty encoder to add a step, press a lit one to select it, double-tap to clear, drag vertically for velocity, or Shift-click a later step to tie. The bright glow follows playback on both displays.
- A sustained bass can pulse even in solo. The kick still drives the bass lane’s **POCKET**. To audition without kick ducking, open **BASS → SETUP** and turn **DEPTH** in the POCKET group to zero. The separate master **PKTS** controls spectral masking.
- **MODULES**, **ARRANGE** and **LIBRARY** open their pages; press the lit key again (or GRID, or Escape) for the deck. Each page has the snapshot organizer: SORT (newest, energy, bright, like the chosen one), SHOW (the newest 24, favorites, all, archive), FIND by name, TAKE (which lanes and parts of the rig a snapshot is taken for), and the snapshots with CUE, FAV and **+**. On MODULES **+** puts a snapshot on the chosen stack; on ARRANGE, after the chosen part.
- **MASTER** opens output details. **DRUM BUS** opens the drum bus. **KILL** takes out whatever would sound on after the transport stops. While the rig runs it clears the delays, reverbs, convolution, galaxy, resonator and both returns; hold it to pass dry audio through those inserts and suppress the returns, release to accept new input. With the rig stopped it silences everything: voices in their release, echoes still to come, Rabbit Hole and every effect. While the rig runs it leaves playback, instrument voices, Rabbit Hole and the master chain alone.
- Check physical LED colors, PBF4 tap and hold, the GPU stage and KILL under load on rehearsal hardware before a show. To retry the preceding R6 build, close Grid and run `git worktree add --detach ../Grid-R6 e933b06`, then build in that folder. Switching builds does not restore earlier session contents.

Grid includes a native stereo lane source based on Rabbit Hole 0.5's live Cloud and Passage. All audio stays inside SF-000. No loopback devices, standalone process or MIDI clock configuration are needed.

## Install and update on Mac

Quit SF-000 and Grid. Use Xcode command line tools, CMake 3.22+ and a writable checkout of the main branch (grid was merged into it on Dec 22 and is retired). Run `bash "Build Grid.command"` in that checkout. The first build downloads JUCE 8.0.4. Finder selects the app after offline checks. For updates in the same clean checkout, run `git pull --ff-only` and rebuild.

**R6 opens the main SF-000 library and saves directly into it.** It follows the active SF-000 library setting including external locations. The session, snapshots, samples and clips are shared. Grid keeps device, controller and recording preferences separate. Keep only one instrument open. Close the application before switching versions. Finish pending library moves in main first.

Before its first normal launch in each library, Grid verifies a one-time copy of session.json named session-before-grid-r4.json in that directory. This is a session backup only. Keep your usual media backups. If the shared file or drive is missing, launch stops. To restore, close both applications, preserve the current session file and copy the backup to session.json. This rolls back subsequent session edits.

The old private Grid session and clips stay in the SF-000 Grid support folder. Grid does not merge them. Keep R3 available for accessing any work saved only there. Do not run the old copy script. Build 178 cannot play a Rabbit Hole voice and can replace the working state if you open and save there. Capture a Grid snapshot before switching back.

## First sound

1. Play a short, repeating sound on lane 3. Select a different, unused destination such as lane 4. In Design (F2), choose **Setup → Model → Rabbit Hole** or **RH** in that lane’s header. Selecting an ordinary model restores the underlying instrument. Opening the editor leaves the sound alone.
2. Select **03** under Source. This replaces lane 4's audible instrument, keeping its original voice available with Bypass. Lower lane 3's mixer fader to hear just the derived layer. Leave lane 3's sequencer running.
3. Choose **Broken** if an old snapshot shows R4. Select the destination in Perform or Design. The square Evolution pad moves from input through eight generations horizontally. Move vertically through Air, Bloom, Drift, Roll and Lock. Start at **03 / Bloom**. Mix blends this with the input. The ring shows the last four bars of output peaks and the moving dot follows Motion.
4. Move **Continuity** independently of the pad. Start at Origin to hear the pad mix, move to 50 for Cloud and reach 100 for Return. Choose a rhythm and set Gravity for Return depth. Auto 16 performs one sweep. Origin (button) resets both Evolution and Continuity.
5. After four bars press **Freeze** to generate a playable map from the input. Use **Sustain** on Air and Bloom at low Continuity to blend grains into sustained voices. **Branch** generates a new map from four bars of processed sound. Wait four bars after changing a sound if you want only the new sound. Back revisits the previous bank. Live releases the freeze. Import uses audio from a file. Keep a source lane selected for playback.
6. Turn on Seq Gate if you want the destination pattern to articulate the layer. In Perform use LANE to access normal controls and RH to return. In Design close the RH editor to reach Motion. Pick RH EVOLUTION and RH VARIANT for the pad, RH CONTINUITY for the passage and RH SUSTAIN for frozen Air/Bloom. Other targets are model X/Y, gravity, level and mix. R4 is a compatibility mode for old patches. Use a new rhythm to enable R5 processing and Motion.

## Reference models and snapshots

Choose a corner A–D. **Train** accepts one or more reference audio files, with Auto BPM, SF BPM or Free timing. Load accepts a standalone v0.5 reference JSON. Export saves a model. Model Morph blends the four corners for live Cloud memory and the Model rhythm. Freeze and Branch generate voices using the selected letter. Apply regenerates the frozen bank with that letter. Keep and Pass provide preference feedback. A profile change does not regenerate previously rendered voices automatically.

Snapshots save routing, gate, both pads, rhythm, continuous controls, shared models and the frozen bank reference. Include the source lane to recall its live sound. All RH lanes share the four model slots, so recalling them affects other lanes as well. Back history and Store 01–04 are temporary. The Auto 16 transport position is not saved. Keep the library's rh-banks directory with session.json. Each generated bank at 132 BPM uses about 80 MB on disk and stays in RAM once opened until quit. First recall and saving can pause the display. Rehearse with banks loaded before a show.

## Checks and rollback

Run the build script for `--gridcheck` and compile tests/rabbit-dsp.cpp with C++17. On Mac check training, freeze, device changes, Motion, physical Grid feedback and CPU at your show buffer size. ZONA hardware binding is pending. See the R5 worktree instructions above for rollback. Keep a backup of the shared session before opening an older build. R4 cannot read R5 frozen states.

## Kick Forge Attack

In **Design**, select a lane using **Kick Forge**. Open **3 Shape → AMP**. Turn **Attack** or drag the white dot at the top of the yellow rise horizontally. Hold Shift for fine movement. The lower white point controls Decay or Gate. Expand the lane for a larger graph.

- **0 ms** preserves the original sound. A snapshot without this setting returns to zero when you recall its sound.
- **10 ms** rounds off the front. **65 ms** gives a softer bass pulse. **220–500 ms** swells into the note.
- The sweep has extra precision near zero. Halfway is **25 ms**. The graph uses knob travel for the horizontal scale.
- The new value applies to the next hit. Pitch fall and impact start on the beat. Attack fades in the complete hit, including a sampled impact and its feed to Ground. The body then runs through Hold and Decay. Motion’s note envelope has a separate Attack.
- At 132 BPM a quarter note lasts about 455 ms. Use half notes or leave an empty beat after each hit to hear the full 500 ms swell. A new kick cuts short the previous hit.
- For a playable macro, set Attack to zero, select a PBF4 slot in **Modules**, press **Learn**, drag the peak to 65 ms and press **Keep**. Pull the fader down to restore the sharp transient. This uses the existing hardware map.

Listen to **Verification/SF-000-Grid-R3-Attack.wav**. The six bars have two hits each at 0, 10, 65, 220 and 500 ms, then a legacy snapshot with no Attack value. The first note in each bar is one sixteenth after the change so you can hear the kick clear of the snapshot crossfade.

## Play

| Control | What to expect |
| --- | --- |
| F1 · Perform | Three EF44s over EN16, PBF4, EN16. The hand boundary is between Perc and Bass. Select a lane with its name. Press again with focus to enter its sequencer. The twelfth strip is final output. |
| Sequencer | Tap a step to select and light it. Tap twice to clear. Drag for velocity. Shift-click a later step to tie. Page and length keys are below the EN16. Perform shows the selected step's pitch, octave, velocity, gate, ratchet, lock and sequence mute. |
| PBF4 | Upper controls address the first four stacks. Four faders each have four numbered macro slots. Tap a performance button to advance its slot. Hold for the live effect. When sequencing, the last two buttons also serve Note and Octave. |
| F2 · Design | Open either bank's Setup, Source, Shape or Motion page. WIDE moves the hardware over and widens the native editor. BOTH or Escape returns to two columns. Use the three inserts beneath each lane or alongside an expanded editor. |
| EQ and Groove | Select EQ, GRV or both from the View menu. Pinning keeps the analyzers on the chosen bank while the other is in use. The three tone knobs edit EQ bands 1, 4 and 7. Master has its own EQ. |
| F3 · Modules | Left: the module as the PBF4 has it, four stack knobs and four faders with four macros each. Take a stack by its knob (it turns as on the deck) or press an empty one; press a macro to choose it. Middle: the stack's stops with their switches, CUE, < > and TAKE OUT, or a macro's targets with LEARN and draggable signed depths. SAVED holds reusable knobs and stacks. Right: the organizer. |
| F4 · Arrange | The arrangement in rows of 64 bars, each part as long as it lasts with its snapshot's picture. Press a part to choose it; the panel under the rows sets its length, how it enters, fill, lead, hit and its own switches. Copy Before or Copy After enters Edit. Keep creates a new snapshot for that part. Right: the organizer. |
| Chip switches | 1–11 select lanes. R includes returns, B the drum bus, K the master, N notes. Stack chips also have M for blending models and samples. |
| Master · O | Open final output from any workspace. Access Mix, Drum Bus, Compressor, Dub, Space, Finish, Trim and Pockets. Opening or closing a panel does not bypass the signal path. |
| Record and Capture | REC begins a take. Hold it for just over 0.7 seconds to finish. Capture creates a snapshot. A capture while stopped can lack audible preview material. |
| Library | Choose a snapshot, listen on Cue, choose what it contributes, then recall it, add it to the arrangement or append it to the selected stack. Full Library opens the Grid browser with search, favorite and archive filters, and velocity maps. |
| Tools · B or F6 | Open the tools and editors from Grid. Original views are grouped in the lower right. On those screens, use the cyan **< GRID** button at the top left or F6 to get back. On a Mac with media keys use Fn + F6. |
| 3D | Toggle the native stage. If startup fails, leave it off for the next launch. The included screenshots use the native flat renderer, without a GPU capture. |

## Working in Grid

- **Mixer and PBF4**. Cap positions follow the target, including during a glide. A mouse drag covers one track travel. Shift-drag makes the movement five times finer. The physical PBF4 faders still use pickup. A fader that has yet to catch its target is different from a delayed screen update. GLIDE still controls audible travel where assigned. For a response comparison set it to Off temporarily.
- **Design**. Empty inserts suggest drive and dynamics, color and movement, or time effects in signal order. Any effect fits any slot. Choose All Effects or click an installed effect name to change it. Empty removes it. The graphical sample, envelope, wavetable and motion editors still use the instrument’s native controls. Expand the active side for detail.
- **Sequencer**. Each bank has its own Nudge, Note Rec and Live Input keys. Use the top REC key for a set recording. Note Rec records the selected lane’s notes.
- **Library**. Press LIBRARY. Left: which snapshots are shown, by when they were taken, where they are used, and their square on the map of energy by brightness. Right: the chosen snapshot, its sound's measures, where it is used, and CUE, RECALL, FAVORITE, ARCHIVE. Press the FIND key, type a name and hit Return. While the search field has focus, typing letters and spaces edits the query. Clear removes it. Click a card to inspect, Cue to audition, then choose which parts to recall or add. Each preview shows the stored sequence for each lane, with longer patterns grouped into columns. It is independent of whether a playable cue clip was recorded. Favorites and archive status are saved with the set. Existing arrangement references keep working after archive.
- **Module rack**. Press MODULES. Four columns correspond to the four PBF4 faders. Each has four selectable slots. Stack numbers match the instrument’s saved knob IDs. Select a slot, Learn, turn a control in Design and Keep or Drop. A stack can be saved as a reusable stack or as a whole control. Saved Controls → Stacks appends to a selected stack. Loading a saved knob requires an empty destination of the same kind.
- **Arrangement**. Full Arrangement shows the whole piece in proportion to bars. Press a timeline segment or part number to select without cueing. Press its name to audition. Each row has its own lane, return, bus, master and note switches. Follow pages along with playback. Use a snapshot's + in the organizer to insert it after the selected part. Copy Before or After opens the deck in Edit. Drop discards the copy. Keep captures a new chip. Save a variant with Copy Current. Under SAVED, select an entry and press LOAD.
- **Pockets and Tools**. Pockets keeps the 28-band maps with drag editing for Home and Width. Hold and Yield are draggable at the right. Tools combines cue-stack navigation, Take Cue, armed transitions and camera controls. The top transport, Master and recording controls stay available in every expanded Grid editor.
- **Original views**. The online library, advanced rack operations, original drag-and-drop workbench and classic view remain accessible through Tools. Device setup, file dialogs and some detailed editors retain their native presentation. Grid profiles, MIDI assignments, library paths and feedback rates stay as they were.
