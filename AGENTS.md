# Working on both instruments

Start each task from the latest tested main. Check open pull requests and local changes before editing. Use separate worktrees for concurrent sessions and one branch per task (`codex/<topic>` or `claude/<topic>`). Coordinate changes to the same files before starting. Keep commits focused and avoid rewriting another contributor's history.

Open a pull request with the base revision, musical intent, changed behavior, test results, remaining Mac or hardware checks, and rollback steps. Leave main for versions Wiley has tested and approved. Never commit personal recordings, snapshots, training tracks, exported models, device state or credentials. Review the staged diff and filenames before pushing.

## Shared direction

[Rabbit Hole](https://github.com/wileydavis/RabbitHole) stays standalone for live input, exploration and offline learning. [SF-000](https://github.com/wileydavis/SF-000) remains independently playable. The proposed integration will share playback code and load versioned models locally. Keep training outside the instrument and all disk access off the audio callback.

First integration test to build: train on copies of a few four-bar snapshot stems, save a model revision and a performance path, then train a second revision. Reopen the first set offline and verify it resolves the original revision, seed, routing, path and compatible engine. Report missing assets explicitly. Retain a reference render for comparison.

## SF-000 handoff

Baseline is Build 178 (5f4bdd0b). Read README.md and DECISIONS.md first. Preserve controller positions and existing snapshot recall. Keep experimental UI work isolated until tested. Check the Grid redesign against current main before applying older patches.

On macOS run `./build.sh` and launch the Release app per README.md. With a test library, check transport at 132 BPM, fader response with Grid and mouse, macro configuration labels, EQ and groove views, snapshot preview and recall, arrangement timing and master output. For audio changes record the device, sample rate, buffer and any glitches. Verify the previous tested build can still open a backup before migrating saved data.
