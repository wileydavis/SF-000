# Grid R4 contributor notes

Read START-HERE.md. Develop on topic branches from grid and review changes before merging. Keep main stable. Do not commit audio libraries, user sessions or model exports. Test with temporary sessions. R4 now uses the main library for interactive launches. The R3 isolation notes below are historical.

# Grid R3 evaluation notes

## Scope

Grid R3 builds on the separate Grid R2 project derived from SF-000 Build 178. It adds Kick Forge amplitude attack and retains the controller assignments and the existing private Grid folders. R1, R2 and R3 share edits. Preserve a copy before going back to an earlier release. Original SF-000 uses different paths.

## Automated checks

| Area | Linux workspace results |
| --- | --- |
| Native build | Linked the release executable for Linux x86-64 with JUCE 8.0.4. This is a source release for local compilation on macOS. |
| Grid interface | 90 checks passed, including AMP peak drags at zero and maximum, the 25 ms midpoint, snapshot capture and the AMP ATTACK macro tie. They exercise mouse hit testing, both banks, sequence editing, EQ and Groove, wide displays, Master, arrangement editing, insertion and return, independent chip masks, stack storage, search, favorites, Pockets map dragging, insert choices and return paths from the original five pages plus classic. The test also counts native 3D parts. |
| Mixer and macros | Verified the twelve mixer targets independently of audio rendering, assigned PBF4 targets and the drag distance in two layout sizes. In one 1728 × 1117 Linux software paint sample, six updates averaged 72.07 ms per full paint and 0.19 ms per clipped paint. The sampled track had zero pixels differing by more than four levels in any RGB channel. The log includes the exact numbers. This is a drawing microbenchmark. It excludes input dispatch, the physical controller, GPU presentation, audio buffering and Glide. |
| Controller handling | Simulated protocol checks passed, including rapid mixer and Master moves, mixed queues, pickup, role assignments, profile mismatches, button holds, disconnection and paced feedback. A fader-only burst can be consumed by the new 60 Hz display timer as well as the existing MIDI service. Mixed events wait for the normal MIDI service in their original order. The display timer does not increase LED or heartbeat rates. |
| Configuration | The configuration mapping check passed across 54 panels, 24,218 settings and 486 controls. |
| Other checks | MIDI suite, four focused original screen groups, seventeen targeted regression groups and five tests of the separate library copy passed. The scope and logs are in Verification. |
| Audio | The two-bar fixture at 132 BPM and 48 kHz generated eleven matching WAV files across repeat prints. Both R3 runs matched R2 on all eleven files. This is one fixture with tails, one partial lane mask, notes disabled on the second part and a half-bar morph. It cannot prove all possible voices or live gestures sound identical. |

## Kick Forge regression

The general fixture starts with the kick muted. **tests/check-forge-attack.py** therefore also unmutes it, selects Kick Forge, disables variation and Ground, and prints a dedicated six-bar sequence. It measures the first 20 ms and peak timing of twelve hits. The last snapshot omits the parameter after a 500 ms swell. Both hits return to the original fast onset. The included demo is this stereo kick stem at 48 kHz, converted to 16-bit PCM at constant gain. See **Verification/Attack-checks.txt** for measurements.

The optional `--reference` path accepts an R2 executable. Two further six-bar renders in R3, one with the field absent throughout and one with it explicitly set to zero, matched the complete R2 stereo kick stem byte for byte. The arrangement and following snapshots must be identical in this comparison. The existing snapshot crossfade can start in the last block before a part boundary and affect hits at the change.

## What remains unverified

No hardware, Apple SDK or Mac GPU was attached. The preview images show the native software renderer with the repository demo. They are not captures of the OpenGL stage or a personal library. Setup uses the original device panel. The online library, the original workbench for advanced operations and some file and graphical dialogs retain their native implementation. The updater does not install profiles.

R3 used focused tests on repository fixtures. No personal library was available. The complete historical regression suite has no clean end-to-end pass in this workspace. During R1, overlapping broad audio runs with shared analysis state reported six failures on Grid. The affected checks passed on isolated reruns. A legacy HTTP screen test could not run successfully on this host, where socket creation was refused. The R1 observations are included separately for context. No audio thresholds were changed.

The verification folder includes Two-bar-check.wav, the R3 fixture mix. The patch named SF-000-Grid.patch applies to the upstream Build 178 source. R2-to-R3.patch applies to the previous standalone Grid release. The ZIP already includes the updated sources. These patches are for review, not an extra install step.

## Rehearsal checklist

1. Close both instruments. Build R3, then run **Verify Grid.command** if you want the extended checks. When upgrading from R1 or R2, skip Copy Test Set. Start the app selected by Finder. Check GRID / R2 in the upper left, your existing private set and the Tools → Original Banks → < Grid return path. Quit from Banks and relaunch to check startup recovery.
2. Start on headphones at low gain. Confirm the selected interface, buffer, clock source and output pair. Check Cue on a second pair. Change the Drum Bus, compressor, return and final output in each workspace. Reopen the private set and check that changes were saved.
3. With Glide at Off, sweep an EF44 while the transport is stopped, repeat in playback, then move a PBF4 fader after pickup. Compare the 3D and flat displays. Restore your usual Glide. Match all twelve EF44 controls and both EN16s against the hardware. Test pickup, simultaneous turns, changing lanes while holding a control, releasing an effect, switching patterns and toggling a sequence from the controller. Check LED feedback and disconnect and reconnect with the transport stopped.
4. Expand each bank. Drag sample starts and ends, loop, warp, shape and motion points in both flat and 3D views. Check the EQ points and the Groove pocket against the pointer at your actual screen resolution and camera angle.
5. Put one snapshot in two parts with different switches. Cue both. Play from the beginning and from the second part. Edit a copy, save, reopen and print. Compare the arrangement by ear with the reference.
6. Record a full rehearsal. Watch for stuck notes, lost releases, missing preview sound, slowed playback, meter lag, CPU spikes or a recording gap while switching views. Recheck after sleep and an audio-device change. Do not rely on this build for a show until those checks pass.

## Implementation notes

- The new lane parameter `fg_attack` follows the existing Sample Shape entries to preserve older parameter indices. Snapshot load fills absent values from lane defaults. Historical Motion lookup excludes the new target from old target lists.
- The processor’s fixed storage for locks and song parameters now accommodates the complete lane parameter list. Audio rendering still uses its preallocated arrays.
- ForgeEngine reads the setting in milliseconds. Forge.h latches it at note-on, delays body decay and uses a smooth rise after saturation. Existing Ground tails remain independent. The original transient ramps remain in place at zero.
- Automated checks used a Linux software renderer and isolated test folders. Input latency and hardware audio need a Mac rehearsal.

## Developer entry points

- Source/GridEditors.inc contains the extended workspaces and fader refresh. Source/Grid.cpp adds an optional fader-only queue pass, with the original Grid input validation and soft takeover.
- Source/GridStudio.inc contains the layout, action dispatch, live displays and the Grid test.
- Source/StudioPanel.inc declares the additional Screen state.
- Source/Screen.cpp joins the existing event, analyzer, drawing and 3D paths to the new layout.
- Source/Main.cpp handles application identity, startup, private analysis, bridge opt-in, the Grid test and screenshot selection.
- Source/Session.cpp and Source/Recorder.cpp select the test data and recording locations.
- Verification/SF-000-Grid.patch captures the local differences from Build 178. Use a disposable checkout if reviewing the patch separately. The extracted source already includes it.
- Run the built executable with `--gridcheck`, `--cfgcheck` or `--miditest` for focused checks. To capture a native still, use `--shot /tmp/grid.png --studio both --scale 1 --page arrange --play 1`. Other views include perform, design, wide, shape, attack, motion, groove, modules, arrange, library, master, output and seq.
