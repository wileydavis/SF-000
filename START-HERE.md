# SF-000 Grid R3

**Native rehearsal build for Apple silicon** · Derived from [SF-000 Build 178](https://github.com/wileydavis/SF-000/tree/5f4bdd0b94ea3ee0abe07fb499119f089dc105e1)

This source tree builds a second application named **SF-000 Grid**. Keep the original application installed. Close one before opening the other because they can address the same audio device and Grid hardware. Use the original for shows until the new build has passed a rehearsal on your Mac.

## Updating from Grid R1 or R2

1. Quit both instruments. Keep the old app until you have rehearsed with R3. Unzip this archive in a **new folder**.
2. Run **Build Grid.command**. If Finder will not open it, use `bash "Build Grid.command"` from Terminal in the extracted folder.
3. Open the app selected in Finder. The upper left reads **GRID / R3**. It opens in Grid even if you quit in Banks. **Skip Copy Test Set.command**. This app picks up your existing private Grid set, settings and recordings. All Grid releases share that set. Back it up if you want a frozen R2 copy. Older builds cannot reproduce a nonzero Kick Forge attack. The original SF-000 has its own separate set.

## Kick Forge Attack

In **Design**, select a lane using **Kick Forge**. Open **3 Shape → AMP**. Turn **Attack** or drag the white dot at the top of the yellow rise horizontally. Hold Shift for fine movement. The lower white point controls Decay or Gate. Expand the lane for a larger graph.

- **0 ms** preserves the original sound. A snapshot without this setting returns to zero when you recall its sound.
- **10 ms** rounds off the front. **65 ms** gives a softer bass pulse. **220–500 ms** swells into the note.
- The sweep has extra precision near zero. Halfway is **25 ms**. The graph uses knob travel for the horizontal scale.
- The new value applies to the next hit. Pitch fall and impact start on the beat. Attack fades in the complete hit, including a sampled impact and its feed to Ground. The body then runs through Hold and Decay. Motion’s note envelope has a separate Attack.
- At 132 BPM a quarter note lasts about 455 ms. Use half notes or leave an empty beat after each hit to hear the full 500 ms swell. A new kick cuts short the previous hit.
- For a playable macro, set Attack to zero, select a PBF4 slot in **Modules**, press **Learn**, drag the peak to 65 ms and press **Keep**. Pull the fader down to restore the sharp transient. This uses the existing hardware map.

Listen to **Verification/SF-000-Grid-R3-Attack.wav**. The six bars have two hits each at 0, 10, 65, 220 and 500 ms, then a legacy snapshot with no Attack value. The first note in each bar is one sixteenth after the change so you can hear the kick clear of the snapshot crossfade.

## First Grid install only

1. Unzip the folder somewhere outside your SF-000 checkout. Use a normal writable folder, such as a new folder under Documents.
2. On an Apple silicon Mac, install the Xcode command line tools and CMake 3.22 or later if needed. The Terminal commands are `xcode-select --install` and, with Homebrew, `brew install cmake`. Git and Python 3 come with the command line tools.
3. Quit SF-000 and any running copy of Grid. Double-click **Build Grid.command**. If Finder does not run the script, open Terminal in the extracted folder and use `bash "Build Grid.command"`. The first build fetches JUCE 8.0.4 from GitHub, applies the repository's CoreAudio patch, compiles locally and runs the Grid interface checks. Finder selects the new app when the build passes.
4. **Before the first launch**, choose a fresh set or a copy. For a fresh set, open the selected app. For a copy, run **Copy Test Set.command** first, then open the app. A copy needs space for all clips and samples.
5. The app is in `build-grid/SF000_artefacts/Release/SF-000 Grid.app`. It can stay there. Use Setup in Grid to select your audio interface, sample rate, buffer, headphone pair and controller ports. Start with low monitor gain. Check the original Grid profiles before changing any controller configuration.

If the original library lives on another drive, connect it before copying. The copy script reads the original library selection from places.json. To select a source explicitly, use `bash "Copy Test Set.command" "/path/to/folder containing session.json"`. Only a fresh Grid data folder is accepted. If you have already launched Grid, quit it, preserve its entire private folder elsewhere under a different name and run the copy script again. The script never merges sets or writes back.

## What stays separate

| Item | Grid behavior |
| --- | --- |
| App | SF-000 Grid.app with the separate identifier `fm.strangefrequencies.sf000.gridstudio`. The app does not register to open .sf000 documents by default. |
| Source and build | Separate project folder, local JUCE checkout and build-grid output. No installer replaces the original. |
| Settings and library | `~/Library/Application Support/SF-000 Grid/`. Library redirects in Setup are disabled in this edition. |
| Recordings | `~/Music/SF-000 Grid/`. Explicit exports still go to the location you choose. Give test exports their own folder. |
| Optional copy | Reads session.json, clips and samples. Copies regular files only, rebases managed media paths and removes saved lane input and output routes from the copy. Existing external sample references can still be read. |
| Online and authoring | No production login, library identity, upload history or device preferences are copied. Leave online sync unconfigured for rehearsals. The authoring bridge starts only with SF000_GRID_BRIDGE=1. |
| Running processes | Grid checks the original application's JUCE lock before opening devices. It releases that lock immediately. The original can still start while Grid is running. Grid uses a private analysis bus. |
| Rollback | Quit Grid and reopen the original. No migration or restore is required. F6 changes the screen within Grid and keeps its private session. |

Avoid symlinks, manually redirected folders and sharing exported files between sets during evaluation. This separation is a safeguard for ordinary use. It does not sandbox arbitrary command-line tools, exported files, hardware setup or a deliberately shared online account.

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

## Working in R3

- **Mixer and PBF4**. Cap positions follow the target, including during a glide. A mouse drag covers one track travel. Shift-drag makes the movement five times finer. The physical PBF4 faders still use pickup. A fader that has yet to catch its target is different from a delayed screen update. GLIDE still controls audible travel where assigned. For a response comparison set it to Off temporarily.
- **Design**. Empty inserts suggest drive and dynamics, color and movement, or time effects in signal order. Any effect fits any slot. Choose All Effects or click an installed effect name to change it. Empty removes it. The graphical sample, envelope, wavetable and motion editors still use the instrument’s native controls. Expand the active side for detail.
- **Sequencer**. Each bank has its own Nudge, Note Rec and Live Input keys. Use the top REC key for a set recording. Note Rec records the selected lane’s notes.
- **Snapshot browser**. Open Library → Open Full Library. Press Search, type a name and hit Return. While the search field has focus, typing letters and spaces edits the query. Clear removes it. Click a card to inspect, Cue to audition, then choose which parts to recall or add. Each preview shows the stored sequence for each lane, with longer patterns grouped into columns. It is independent of whether a playable cue clip was recorded. Favorites and archive status are saved with the set. Existing arrangement references keep working after archive.
- **Module rack**. Open Modules → Open Module Rack. Four columns correspond to the four PBF4 faders. Each has four selectable slots. Stack numbers match the instrument’s saved knob IDs. Select a slot, Learn, turn a control in Design and Keep or Drop. A stack can be saved as a reusable stack or as a whole control. Saved Controls → Stacks appends to a selected stack. Loading a saved knob requires an empty destination of the same kind.
- **Arrangement**. Full Arrangement shows the whole piece in proportion to bars. Press a timeline segment or part number to select without cueing. Press its name to audition. Each row has its own lane, return, bus, master and note switches. Follow pages along with playback. Use + Snapshot to insert after the selected part and come back to the timeline. Copy Before or After opens the deck in Edit. Drop discards the copy. Keep captures a new chip. Save a variant with Copy Current. In the left column, select an entry and press Open Selection to load it.
- **Pockets and Tools**. Pockets keeps the 28-band maps with drag editing for Home and Width. Hold and Yield are draggable at the right. Tools combines cue-stack navigation, Take Cue, armed transitions and camera controls. The top transport, Master and recording controls stay available in every expanded Grid editor.
- **Original views**. The online library, advanced rack operations, original drag-and-drop workbench and classic view remain accessible through Tools. Device setup, file dialogs and some detailed editors retain their native presentation. Grid profiles, MIDI assignments, library paths and feedback rates stay as they were.

## Check it before relying on it

**Verify Grid.command** runs additional offline checks and renders a disposable two-part arrangement twice. Run it with both applications closed. See [VERIFY.md](VERIFY.md) for what was tested here, outstanding failures and Mac checks.

The original README, controller documentation and history are included for reference. Use the instructions on this page to build and run Grid. In particular, the original app name and storage paths in older documents do not apply to this edition.
