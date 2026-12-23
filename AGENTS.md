# Jumbo-J (SF-000)

Read START-HERE.md and DECISIONS.md, then "Development coordination" below. Check concurrent edits (fetch first) and do not overwrite another checkout. Include base revision, tests, hardware checks and rollback steps in the handoff.

Normal R4 launches share the SF-000 session. Never exercise migration tests on personal data. Do not commit sessions, model files or media. Keep the audio callback free of locks, allocation and disk access. Preserve lane ordering, normal bypass and compatibility with Build 178. Run --gridcheck and tests/rabbit-dsp.cpp. Measure real-time behavior with Grid controllers and audio hardware separately.

## Development coordination

Set by Wiley on Dec 22, 2026. There are two active branches, one per agent.

**`main`: Claude.** The whole instrument: UI, layout, hardware integration, sequencer, arrangements, snapshots, performance, the existing sound engines and general architecture. Grid is the instrument now: `grid` (R9.1, 435e68d) was merged into `main` at 47d7c2e with a regular merge, and `grid` is retired. `main` before the merge was Build 178, 5f4bdd0.

**`codex/rabbit-hole`: ChatGPT/Codex.** Rabbit Hole as a native Jumbo-J lane engine. It began from Grid R9.1 (435e68d); its first milestone is 0d4e22d (several input lanes at once, each with its own audio, rhythm, pitch and envelope amounts, pre/post-insert routing, snapshot persistence, Motion destinations).

How the two meet:

- Codex merges `main` into `codex/rabbit-hole` from time to time. `main` is never rebased or force-pushed, so that merge stays a plain one.
- Rabbit Hole milestones go into `main` only after Wiley has tested and approved them. Until then nobody but its owner merges `codex/rabbit-hole` into `main`, deletes it, rebases it or changes it.
- Rabbit Hole's ground, where work on `main` makes no unnecessary change: `Source/Rabbit.h`, `Source/RabbitInputs.h`, `Source/RabbitPanel.inc`, `Source/RabbitActions.inc`; the RH parts of `Engine.cpp`, `Engine.h`, `Session.cpp`, `Session.h`, `GridStudio.inc`, `StudioPanel.inc` and `Screen.cpp`; the RH parameter definitions in `suite/modules/Lane.cpp`.
- When work on `main` has to change shared architecture that RH stands on, it is made, and written down under "For the other branch" below (newest first) with the commit, so the next merge of `main` can account for it. Codex does the same there for anything in a milestone that `main` must know before it is merged.
- Both keep: parameter IDs as they are (`Source/names.lock`), snapshots and the shared library readable by what wrote them and by Build 178, and RH's place as a native lane engine.

### For the other branch

- **Dec 23, from RH (merged main R9.2 at 91a2b60).** Normal startup passes the already validated main session to Session under the existing writer lock. Preserve the refusal to save on a failed shared load. The read-only --library-check command reports the active session path and snapshot count. The organizer defaults to ALL, which also clears search, time, use and map filters. Archived snapshots remain separate. The FILE button reveals the active session. No change to the library path or format.

- **Dec 22, from `main` (R9.2).** `Source/Stage.cpp` (the underglow's reach and level), `Source/Jumbo.inc` (its arc on the flat screen), `Source/Main.cpp` (the window title's R9.2, and one screen check's count), `assets/icon.png`, `tools/jumbo-icon.py`, README.md. Nothing of RH's, no parameter, nothing a snapshot holds.
- **Dec 22, from `main` (the merge, 47d7c2e).** The merge's tree is 435e68d's, file for file: nothing in the source differs from what `codex/rabbit-hole` began from. What follows it on `main` so far is this file, START-HERE.md and DECISIONS.md only. The app is still built by `Build Grid.command` into `build-grid/` as "SF-000 Grid" with the bundle ID `fm.strangefrequencies.sf000.gridstudio`, on the shared SF-000 library; none of that was renamed in the merge. A library written by this tree adds keys to what Build 178 writes and changes none (`rh_*` and `fg_attack` on each lane's setup, `gridRhProfiles1`, `jumboPins`); Build 178 plays such a file as it plays its own; if it saves it, it keeps the two top-level keys and drops the lane keys (`rh_*`, `fg_attack`).
