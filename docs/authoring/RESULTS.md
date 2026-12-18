# Results, limits and what was not tested

Builds 175 to 178. This page says what was measured, where, and how far each of the
acceptance tests was taken. Read the "Not tested" column before relying on
anything on stage.

## Where this was tested

Everything below was run on **Linux, in a two-core container with no audio
hardware**. The audio device is simulated: the test calls the engine's render
at wall-clock pace and reads what it produces. The second rig is a real
second process, as on the Mac.

**Nothing here has been run on macOS, and nothing has been heard by a
person.** The macOS-specific parts (shared memory between the two processes,
the realtime render thread, CoreAudio output routing) are the same code paths
the instrument's existing snapshot CUE has used since the cue rig was
introduced, but the authoring additions have not executed on that platform.

## Checks that pass

| Check | Count | What it exercises |
| --- | --- | --- |
| `--test`: exchangeTest | 23 | Export closure, plan, import into a fresh library, re-export equality, reopen equality, every refusal leaving the library untouched, unknown-field preservation. |
| `--test`: authoringTest | 35 | The catalog against the engine's own learnability test; every draft operation; Learn begin / capture / sweep at 0, 0.5, 1 / cancel; bank switching; stack scopes by name; capture under the macros; whole-rig checkpoint and restore. |
| `--bridgetest` | 46 | The complete workflow over HTTP with a real second-rig process (table below). |
| `--authoring fixtures` | 28 | Each fixture planned into an empty library, imported, re-planned as a no-op; negative fixtures refused with the expected codes. |
| `tests/authoring/page_test.py` | 18 | The reference page in headless Chrome 158 under its Content-Security-Policy. |
| SDK examples | 4 | `build_module.py` and `build_arrangement.py` outputs validated and imported by the instrument and exported back intact; `learn_macro.py` and `learn_macro.mjs` against a running bridge. |
| JSON Schemas | 3 | The fixtures and the exported catalog validate; the protocol schema accepts and rejects sample requests. |
| The instrument's existing suite | all | Screen, stage, MIDI and engine checks, with sample-accurate render comparison against the previous build: unchanged. |

## Acceptance tests from the handoff

| Test | Status | Evidence | Not tested |
| --- | --- | --- | --- |
| Cold offline launch | **Passed in Chrome on Linux.** | `page_test.py`: the page loads, browses, auditions, learns, saves, reloads and exports with zero requests to any other origin (asserted). The page and SDK are compiled into the instrument. | Safari, Firefox. Launch from the SETUP key on macOS. |
| Local-only with old Online settings | **Not built**, by decision. | The owner chose not to gate ONLINE. The bridge and exchange never call the network; ONLINE behaves as before. | — |
| Real sound under edits | **Passed (measured).** | `--bridgetest`: closing the bass filter through `setParameter` lowers the high-band share of the draft's rendered audio by more than 1 dB (typically 15 dB); a macro sweep 0 → 1 raises it again. The audio comes from the second rig, never a clip. | By ear. |
| Main/source isolation | **Passed.** | `--bridgetest`: after open, edits, Learn, cancel, save and a killed rig, the main engine's control values, library size before save, loaded module and transport are unchanged. The source snapshot is never written (snapshots are immutable by uid). | A main set *playing* during these (tested only stopped and via the clock-following path of the existing cue). |
| Learn endpoints | **Passed.** | authoringTest: panel, CONFIG and velocity ties behave at 0, 0.5 and 1; `capture` stores the sound under the macro, so reloading does not apply the endpoint twice. `--bridgetest` repeats it over HTTP and checks the saved snapshot's value. | — |
| Dark-step semantics | **Passed.** | authoringTest: an explicit positive velocity lights a dark step with its note, octave and gate; a macro raises a dark step without changing the stored pattern; zero puts a step at rest keeping its note. Learn restores the pattern around a velocity-to-rest endpoint. | Lock restoration specifically (locks are cleared by the native put-out and restored by Learn's pattern restore; not asserted separately). |
| Fill → Filter switching | **Passed.** | authoringTest: bringing a bank slot up zeroes the outgoing macro's contribution and applies the incoming one at the fader's position; `getMacro` on another slot does not activate it. | — |
| Target context changes | **Passed.** | authoringTest and `--bridgetest`: a `setParameter` carrying a binding for another model answers `TARGET_CONTEXT_CHANGED` and moves nothing. | A model actually changed between catalog read and a queued edit in a live session (the check is the same comparison). |
| Complete module | **Passed.** | exchangeTest and fixture 04: sixteen bank slots, native positions, per-stop scopes, N/M, module MOTION survive export, import into a fresh library, save and reopen. The Python-built module round-trips through the instrument with its `ext` intact. | Local MOTION beyond what a snapshot carries (it is snapshot content and travels with it). |
| Closed-hat scope | **Passed.** | authoringTest: a stop scoped to `closed_hat` compiles to that lane's mask bit, which is the lane the mixer numbers 3. | — |
| Native arrangement | **Passed for exchange.** | exchangeTest and fixture 05: part order, repeated snapshots, scopes, notes, BREAK, morph units, fills, a transition file, unknown fields survive. The arrangement on the page is exported as it stands. | Live arrangement drafting and audition from an arbitrary part are not in v1. |
| Identity conflicts | **Passed.** | exchangeTest, fixtures: same uid with different content refused; identical re-import is a no-op; replace needs the current revision. | — |
| Fresh-library portability | **Passed.** | exchangeTest, fixtures: a `.sf000.zip` imports into an empty library with remapped numbers and its audio; a `.json` without audio is refused with `MISSING_ASSET`. | — |
| Metadata retention | **Passed.** | exchangeTest: unknown wrapper fields on modules, kept knobs, arrangements and BREAKs, and an octave-only dormant step, survive save and reopen. | Unknown fields nested inside knobs (kept by the existing native rules; not re-asserted). |
| Commit retry/crash | **Passed for retry; partly for crash.** | `--bridgetest`: the same `requestId` returns the stored result and creates nothing twice. A draft's save results are written beside the draft, so a recovered draft answers a retried save from the record. | A crash *between* the library write and the result being recorded has not been simulated. An import (not a draft save) retried after a restart is re-evaluated; it is a no-op by content. |
| Device transitions | **Not tested.** | The rate-change path restarts the second rig; `--bridgetest` kills the rig and verifies the draft is suspended, restored by replay and intact, which is the same recovery path. | 44.1/48 kHz switches, buffer changes, sleep/wake, Babyface ↔ AirPods on real hardware. |
| Gesture flood / slow subscriber | **Bounded by design; lightly tested.** | Each gesture keeps only its newest value in the draft history; a listener's queue is capped at 256 events and then told to resync; pending rig requests are capped at 256; connections at 24. 200 consecutive values measured below. | A deliberate flood from several connections; memory under a stalled subscriber. |
| Multiple clients | **Passed.** | `--bridgetest`: a second client reads but cannot write or take over while the owner is active; after ten seconds of silence it takes over and the old lease answers `LEASE_EXPIRED`. A second draft is refused. The instrument's own CUE falls back to its clip while a draft holds the rig. | — |
| Browser/access boundary | **Passed.** | `--bridgetest`: wrong `Host`, foreign `Origin`, `Origin: null`, no token, reused launch secret, a page's token without `Origin`, the native secret from a page, and three path-traversal forms are all refused. `bridge.json` is mode 0600. | A real DNS-rebinding attempt from a browser. Symlink escape from a tool folder (the check exists; not exercised). |
| Hardware absent | **Passed.** | Every check above runs with no controller attached. `hardwareDraftControl` is reported `false`. | — |

## Measurements

Linux container, 2 cores, simulated 48 kHz device with 256-frame buffers,
the test harness sharing those cores with the instrument and the second rig.
Ranges are across three runs. Treat them as pessimistic for a quiet machine;
no figure has been taken on a Mac. `tests/authoring/measure.py` reproduces
them.

| Operation | Result |
| --- | --- |
| `setParameter` over HTTP, keep-alive, 200 consecutive values | median 5.8–7.1 ms, 95th percentile 9.7–11.5 ms, longest 19 ms |
| `getParameter` over HTTP, 100 calls | median 5.1–5.9 ms, 95th percentile 8.4–11 ms |
| Time from a change's answer until the rig has rendered a block containing it (`heardRev`) | median 4.7–5.5 ms, 95th percentile 8.9–9.3 ms |
| Rig answer time measured inside the instrument, about 600 operations a run | mean 3.7–4.7 ms; longest 91–156 ms (a whole-rig restore) |
| Open a draft, second rig already running | 0.35–1.0 s end to end; 65–130 ms of it in the rig |
| `learnBegin` (includes a whole-rig checkpoint) | 26–37 ms |
| `learnCapture` | 3–8 ms |
| `learnCancel` (includes a whole-rig restore; audio pauses for it) | 86–115 ms |
| Save a snapshot, a module and a performance descriptor, written to disk (about ten snapshots in the library) | 0.56–0.74 s |
| Library list (9 snapshots) | under 1 ms |
| Whole catalog, main rig, with values | 2,270 parameters, 1.2 MB, 1.5 s |
| Whole catalog, draft rig | 1.5–2.3 s |
| One lane of the catalog, draft rig (`?lane=bass`) | 198 parameters, 111 KB, 0.17 s |

Audio latency of an edit is not included above. The second rig renders about
two device buffers plus 256 frames ahead of the main clock: at 48 kHz with
512-frame buffers that is about 27 ms, before the device's own output
latency. An edit is heard that much after `heardRev` reaches it.

In this container the second rig's render load read 0.4–0.7 of real time and
the main engine counted a few late draft buffers ("gaps") per minute. That is
two processes and a test harness on two cores, and says nothing about a Mac.
SETUP's CUE line reports the second rig's load on the real machine.

**Not measured:** CPU and memory on a representative large library; any
figure on macOS; main-set underruns with and without an active draft. The
main audio callback's contact with a draft is unchanged from the existing
cue: it reads a block of shared memory and never waits.

## Files dropped on or opened with the instrument (build 176)

| Part | Status | Evidence | Not tested |
| --- | --- | --- | --- |
| Reading a bundle by content | **Passed.** | exchangeTest: the same zip under `.sf000` reads identically; the CLI and the Python SDK read and write `.sf000`. | — |
| What the panel says | **Passed.** | exchangeTest: text and outcome for a new file, a file already in the library, a file in conflict (copies offered) and an unsupported file. | — |
| A drop reaches the import path | **Passed.** | `--uitest`: `.sf000` and `.sf000.zip` names dropped on the screen are handed over one by one; an audio file dropped at the same place is not. | A real drag from Finder. |
| The panel, end to end | **Run once by hand on Linux.** | The instrument started with a `.sf000` argument under a virtual display: the panel appeared, a synthetic click on TAKE IT IN installed the module and three snapshots, the top bar reported it, and `session.json` held them. | Not an automated check. Not run on macOS. |
| Opening from Finder | **Not tested.** | The path list macOS passes is parsed by a tested function (quoted paths with spaces, several files). The association is declared with CMake's `DOCUMENT_EXTENSIONS`. | Whether Finder associates `.sf000` with the built app, double-click with the app closed, double-click with it running. None of this exists on Linux: JUCE does not pass files between instances there. |
| Library export from the page | **Passed.** | `page_test.py`: a module exported as `page-module.sf000` and given back to the page plans as already present. | Safari, Firefox. |

## Known limits

- **Catalog size.** Since build 178 the catalog lists all four MOTIONs of every
  lane (about 2,900 entries, up from 2,270) and gathering them costs more: measured here over HTTP on the main rig, one
  lane (`?lane=bass`, about 260 entries) in 0.28 to 0.43 s and the whole
  catalog in 4.1 s. It is
  built on the instrument's interface thread (main rig) or blocks the draft
  rig's command queue (draft). Ask for one lane (`?lane=bass`): a couple of
  hundred entries. The reference page does.
- **A save writes the session file on the interface thread.** With a large
  library the instrument's screen may pause briefly during a save or import.
  Audio is not on that thread.
- **Draft open copies state as JSON** between two processes. With a module
  that refers to many snapshots, opening takes longer.
- **Whole-rig restore pauses the draft's audio** (Learn cancel, `restore`, a
  rolled-back batch): about 0.1 s here.
- **A draft replay after a rig restart** re-applies every recorded change in
  order. Long drafts take proportionally longer to come back. Gesture values
  are stored once per gesture, not per value.
- **Binding is a name, not a counter.** A model changed away and back between
  a catalog read and an edit is not detected (the meaning is the same again).
- **Checkpoints are in the rig's memory**: at most eight, lost when the rig
  restarts (the draft's content is not; it is replayed).
- **One audio route for cue and draft.** While a draft is open the
  instrument's snapshot CUE plays recorded clips.
- **Events have no history.** A client re-reads state on `hello` and
  `resync`.

## Capabilities reported `false`

From `GET /api/v1/capabilities`, `features`:

| Feature | Why |
| --- | --- |
| `multipleDrafts`, `multipleWriters` | One draft, one writer: the agreed scope. |
| `events.replay` | Replaced by re-reading state. |
| `assets.upload` | New audio enters a library through an exchange file. |
| `arrangement.draft` | Arrangements are exchanged and validated, not edited live. |
| `motion.curveEdit` | MOTION sources, rates, targets and amounts are CONFIG values and are editable; there is no separate curve object to edit. |
| `hardwareDraftControl` | Controllers write to the main engine before any routing point; isolating them was out of scope. |
| `offlineRender` | The existing print path pauses main audio; it is not exposed. |
| `lanAccess` | Loopback only. |

## Changes from the proposed API shapes

| Proposed | Delivered | Why |
| --- | --- | --- |
| WebSocket for events and gestures | An NDJSON stream over `GET /events`; gestures as ordinary requests on a kept-alive connection | Readable with a standard library in any language; bearer header works (a browser WebSocket cannot send one); far less code at the security boundary. Measured cost: about 6 ms per value. |
| Accepted / applied / rendered / persisted acknowledgements | Answers are sent after *applied*, with readback; `heardRev` reports *rendered*; `persisted` on saves | There is no queue in which a command can be accepted and not applied. |
| Write-ahead log, event replay, operation recovery endpoint | Draft document = starting state + ordered changes, replayed on recovery; `requestId` idempotency with `GET operations/{id}` | One client at a time makes replay of the document sufficient. |
| Binding generation counter | `binding` string naming the model or effect | Needs no state and says what it means. |
| OpenAPI document | JSON Schemas for every body plus `PROTOCOL.md` | The API is small; the schemas are the machine-readable contract. |
| Lease per draft and separate audition lease | One lease covers the draft and its audition | One draft, one rig. |
| Local-only enforcement gate | Not built | Owner's decision. |
