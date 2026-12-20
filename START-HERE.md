# SF-000 Grid R4 · Rabbit Hole

Grid R4 is a rehearsal build on the grid branch. It adds a native stereo lane source based on Rabbit Hole 0.5's live Cloud and Passage. All audio stays inside SF-000. No loopback devices, standalone process or MIDI clock configuration are needed.

## Install and update on Mac

Quit SF-000 and Grid. Use Xcode command line tools, CMake 3.22+ and a writable checkout of the grid branch. Run `bash "Build Grid.command"` in that checkout. The first build downloads JUCE 8.0.4. Finder selects the app after offline checks. For updates in the same clean checkout, run `git pull --ff-only` and rebuild.

**R4 opens the main SF-000 library and saves directly into it.** It follows the active SF-000 library setting including external locations. The session, snapshots, samples and clips are shared. Grid keeps device, controller and recording preferences separate. Keep only one instrument open. Close the application before switching versions. Finish pending library moves in main first.

Before its first normal launch in each library, Grid verifies a one-time copy of session.json named session-before-grid-r4.json in that directory. This is a session backup only. Keep your usual media backups. If the shared file or drive is missing, launch stops. To restore, close both applications, preserve the current session file and copy the backup to session.json. This rolls back subsequent session edits.

The old private Grid session and clips stay in the SF-000 Grid support folder. R4 does not merge them. Keep R3 available for accessing any work saved only there. Do not run the old copy script. Build 178 cannot play a Rabbit Hole voice and can replace the working state if you open and save there. Capture a Grid snapshot before switching back.

## First sound

1. Play a short, repeating sound on lane 3. Select a different, unused destination such as lane 4. In Design (F2), choose **Setup → Model → Rabbit Hole** or **RH** in that lane’s header. Selecting an ordinary model restores the underlying instrument. Opening the editor leaves the sound alone.
2. Select **03** under Source. This replaces lane 4's audible instrument, keeping its original voice available with Bypass. Lower lane 3's mixer fader to hear just the derived layer. Leave lane 3's sequencer running.
3. In **Passage**, move horizontally from the original through Cloud at the centre to a rhythmic Return on the right. Vertical movement changes spectral emphasis and the relative timing of the four bands. Gravity controls Return depth. The clock follows SF's internal beat position over four bars. The centre cloud builds over a 4096-sample analysis window.
4. **Model Morph** blends four profiles. Start at the upper left for Atmosphere. Move toward the other corners, then try the right half of Passage to hear rhythm changes. The two pads remember independent positions. In the centre cloud, profiles with similar sustain will sound similar.
5. Turn on **Seq Gate** to articulate the wet layer with its own sequencer. Add steps on the destination. With the gate off, no steps are required. EQ, inserts, mix, sends and master remain available. Press Config to return to ordinary editing.
6. Capture a snapshot. Source, gate, both pad positions, gravity and level follow destination lane selection in snapshot recall and arrangements. Include the source lane too if you want to recall the sound feeding it. Holding **NEW** in the top bar resets the track and clears RH assignments.

Multiple destination lanes may share an input. The tap follows the source inserts and EQ, before its fader, mute and solo. A lane feeding another cannot become an RH destination. Bypass its dependents first. Turning on Bypass restores the destination's previous instrument, which may already be playing. Start with low levels.

## Reference models

The four built-in rhythm patterns are starting points. The Atmosphere corner uses full spectral memory. To replace a corner, select A (upper left), B (upper right), C (lower left) or D (lower right) and choose a Rabbit Hole 0.5 reference export such as preferences.json. Use Export Model after training on reference audio. Grid reads sustain measurements and the optional 4 × 64 rhythm grid. Beatless profiles get a fallback pulse. Vote-only exports have no reference and are rejected.

Corner contents are shared across RH lanes and saved in the working session. Snapshots store coordinates, so changing a corner changes the result of older snapshots. Keep the original exports. There is no in-Grid training, model revision pinning, generation history, full standalone edit-map search, freeze, gesture recording or ZONA binding in this build. Switching sources or bypass can interrupt sound. Test on your system before performing.

## Checks

The Mac build command runs --gridcheck. For an independent DSP check run `c++ -std=c++17 -O3 tests/rabbit-dsp.cpp -o /tmp/rh-test && /tmp/rh-test`. For hardware rehearsal verify transport restart, muted source, mixed dry and wet lanes, profile changes, session reopen, and audio load with multiple active lanes.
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
| F2 · Design | Open either bank's Setup, Source, Shape or Motion page. Expand moves the hardware over and widens the native editor. Restore or Escape returns to two columns. Use the three inserts beneath each lane or alongside an expanded editor. |
| EQ and Groove | Select EQ, Groove or Both. Pin Bank keeps the analyzers on the chosen bank while the other is in use. The three tone knobs edit EQ bands 1, 4 and 7. Master has its own EQ. |
| F3 · Modules | Choose a fader slot, press Learn, move controls and choose Keep or Drop. Drag a signed amount to change it. Select a stack, add a snapshot and edit its individual switches. Full Editor opens the Grid rack. Signed depths are draggable. Saved Controls holds reusable knobs and stacks. |
| F4 · Arrange | The part list and inspector sit together at the left. Add a snapshot, set its switches and insert it after the selection. Each instance has its own switches. Press a name to cue. Drag bars or morph. Copy Before or Copy After enters Edit. Keep creates a new snapshot for that part. |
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
- **Snapshot browser**. Open Library → Open Full Library. Press Search, type a name and hit Return. While the search field has focus, typing letters and spaces edits the query. Clear removes it. Click a card to inspect, Cue to audition, then choose which parts to recall or add. Each preview shows the stored sequence for each lane, with longer patterns grouped into columns. It is independent of whether a playable cue clip was recorded. Favorites and archive status are saved with the set. Existing arrangement references keep working after archive.
- **Module rack**. Open Modules → Open Module Rack. Four columns correspond to the four PBF4 faders. Each has four selectable slots. Stack numbers match the instrument’s saved knob IDs. Select a slot, Learn, turn a control in Design and Keep or Drop. A stack can be saved as a reusable stack or as a whole control. Saved Controls → Stacks appends to a selected stack. Loading a saved knob requires an empty destination of the same kind.
- **Arrangement**. Full Arrangement shows the whole piece in proportion to bars. Press a timeline segment or part number to select without cueing. Press its name to audition. Each row has its own lane, return, bus, master and note switches. Follow pages along with playback. Use + Snapshot to insert after the selected part and come back to the timeline. Copy Before or After opens the deck in Edit. Drop discards the copy. Keep captures a new chip. Save a variant with Copy Current. In the left column, select an entry and press Open Selection to load it.
- **Pockets and Tools**. Pockets keeps the 28-band maps with drag editing for Home and Width. Hold and Yield are draggable at the right. Tools combines cue-stack navigation, Take Cue, armed transitions and camera controls. The top transport, Master and recording controls stay available in every expanded Grid editor.
- **Original views**. The online library, advanced rack operations, original drag-and-drop workbench and classic view remain accessible through Tools. Device setup, file dialogs and some detailed editors retain their native presentation. Grid profiles, MIDI assignments, library paths and feedback rates stay as they were.
