# The bridge protocol

Bridge API `v1`. First shipped in Build 175.

The running instrument serves a small HTTP service on this computer only. A
tool uses it to browse the library, open a **draft**, hear it on the
instrument's own engine, edit it, teach macros, and save the result into the
library. Nothing a tool does through the bridge changes the set that is
playing.

SDKs wrap everything here: `authoring/sdk/js/sf000.js` (browser and Node) and
`authoring/sdk/python/sf000.py`. This document is the contract they implement.

- [Transport and access](#transport-and-access)
- [Envelopes and errors](#envelopes-and-errors)
- [Endpoints](#endpoints)
- [Drafts](#drafts)
- [Draft operations](#draft-operations)
- [Learn](#learn)
- [Audition](#audition)
- [Saving](#saving)
- [Events](#events)
- [Revisions, retries and recovery](#revisions-retries-and-recovery)
- [What version 1 does not do](#what-version-1-does-not-do)

## Transport and access

| | |
| --- | --- |
| Address | `http://127.0.0.1:<port>/`. The port is 47800 if free, otherwise the next free one up to 47809, otherwise any free port. The running instrument writes the actual port to `bridge.json`. |
| Binding | Loopback only (IPv4 `127.0.0.1`). There is no LAN access. |
| Requests | HTTP/1.1, JSON bodies with `Content-Length` (no chunked requests). Keep-alive is supported. Up to 64 MB per request. |
| Methods | `GET`, `POST`, `DELETE`. `GET` never changes anything. |
| Pages | The reference tool at `/`, the JS SDK at `/sdk/sf000.js`, installed tools at `/tools/<id>/`. |

`bridge.json` is in the instrument's data folder, readable only by the user:

- macOS: `~/Library/Application Support/SF-000/authoring/bridge.json`
- Linux: `~/.config/SF-000/authoring/bridge.json`

```json
{ "port": 47800, "url": "http://127.0.0.1:47800/", "serverEpoch": "…", "build": 175, "apiVersion": 1, "nativeSecret": "…", "pid": 1234 }
```

It is removed when the instrument quits. `SF-000 --authoring bridge` prints the
port and URL.

### Pairing

Every call except `GET /api/v1/info` and `POST /api/v1/pair` needs a session
token: `Authorization: Bearer <token>`.

There are two ways to get one.

**A page in a browser.** The instrument opens the page with a one-use launch
secret in the URL fragment: `http://127.0.0.1:47800/#k=<secret>`. The page
posts it to `/api/v1/pair` and removes it from the address bar. A launch
secret works once and expires after 60 seconds. The JS SDK does this in
`SF000.connect()` and keeps the token in `sessionStorage` (this tab only; gone
when the tab closes), so a reload stays connected. To open the page: press
**OPEN TOOLS** in SETUP, or have a paired program call `POST /api/v1/launch`.

**A program on this computer.** It reads `nativeSecret` from `bridge.json`
and posts it to `/api/v1/pair` (without an `Origin` header). The Python SDK
does this in `Bridge.connect()`.

```http
POST /api/v1/pair
{ "secret": "<launch secret or nativeSecret>" }

200 { "ok": true, "token": "…", "kind": "browser" | "native", "serverEpoch": "…", "apiVersion": 1 }
```

Tokens belong to one run of the instrument. After a restart, pair again.

### What the bridge checks on every request

| Check | Refusal |
| --- | --- |
| `Host` is exactly `127.0.0.1:<port>` or `localhost:<port>` | 403 `FORBIDDEN` |
| `Origin`, if present, is exactly `http://127.0.0.1:<port>` or `http://localhost:<port>` (so `null` and every other site are refused) | 403 `FORBIDDEN` |
| A request with a browser token that is not `GET` carries an `Origin` | 403 `FORBIDDEN` |
| The bearer token was issued by this run | 401 `UNAUTHORIZED` |
| `nativeSecret` is not accepted from a request that has an `Origin` | 401 `UNAUTHORIZED` |

There are no CORS headers and no cookies. Pages are served with a
Content-Security-Policy of `default-src 'self'` (no inline scripts or styles,
no remote code) and may not be framed. Static paths cannot leave their
folder; symlinks out of a tool's folder are not followed.

The bridge has no commands for the filesystem, a shell, code evaluation, or
the instrument's ONLINE settings.

### Installing a tool

A tool is a folder of static files. Put it at
`<data folder>/authoring/tools/<id>/` with a manifest `sf000-tool.json`:

```json
{ "id": "module-creator", "name": "Module creator", "version": "0.1.0", "entry": "index.html", "apiVersion": 1 }
```

It is served at `/tools/<id>/`. It imports the SDK from `/sdk/sf000.js`. To
launch it paired, a program calls `POST /api/v1/launch` and opens
`http://127.0.0.1:<port>/tools/<id>/#k=<secret>` (take the secret from the
returned URL's fragment). The manifest marks the folder as a tool; the bridge
does not otherwise interpret it.

## Envelopes and errors

Success:

```json
{ "ok": true, "result": { … } }
```

Failure (HTTP status 4xx or 5xx):

```json
{ "ok": false, "error": { "code": "NOT_LEARNABLE", "message": "…", "path": "target", "details": …, "recoverable": true } }
```

`message` is written to be shown to a person. `path` names the field at
fault. `recoverable: false` means retrying cannot help (an unsupported
operation or version).

| Code | HTTP | Meaning |
| --- | --- | --- |
| `UNAUTHORIZED` | 401 | No token, or not one this run issued. |
| `FORBIDDEN` | 403 | Wrong `Host` or `Origin`. |
| `NOT_FOUND` | 404 | No such endpoint, page, draft or operation id. |
| `UNSUPPORTED_VERSION` | 400 | A format or API version this build does not speak. |
| `UNSUPPORTED_CAPABILITY` | 400 | An operation or exchange capability this build does not have. |
| `INVALID_TARGET` | 400 | A malformed request, unknown target id, or value out of range. |
| `TARGET_CONTEXT_CHANGED` | 409 | The target's `binding` is no longer what the caller read (model or effect changed). Nothing moved. |
| `NOT_LEARNABLE` | 422 | A macro cannot be taught or tied to this target. |
| `MISSING_DEPENDENCY` | 422 | A snapshot or module that is referred to is not there. |
| `MISSING_ASSET` | 422 | A needed audio file is absent or corrupt. |
| `IDENTITY_CONFLICT` | 409 | Same `uid` or `id`, different content. |
| `REVISION_CONFLICT` | 409 | `expectedRevision` (draft) or an object's expected `rev` (library) is stale. |
| `LEASE_EXPIRED` | 403 | The draft's lease is not this caller's (it was taken over or reopened). |
| `BUSY` | 409 / 504 | Something else holds what you asked for: another draft, a macro being taught, a module in the chassis. With 504: the instrument did not answer in time; read state before retrying. |
| `QUEUE_FULL` | 429 | A limit was reached (batch size, checkpoints, pending requests). |
| `AUDIO_UNAVAILABLE` | 503 | The draft's rig is not running, or there is no route. The draft document is kept. |
| `PERSISTENCE_FAILED` | 500 | Installed in memory; the write to disk did not complete. |

## Endpoints

All under `/api/v1/`.

| Method | Path | Purpose |
| --- | --- | --- |
| GET | `info` | No token needed. `{ app, build, apiVersion, serverEpoch }`. |
| POST | `pair` | No token needed. Exchange a secret for a token. |
| POST | `launch` | Native token only. `{ url }`: the reference page with a fresh launch secret. |
| GET | `capabilities` | What this build does and does not do, operations, limits. |
| GET | `catalog` | The catalog of the **main rig** as it stands. Query: `lane`, `domain`, `learnable=1`, `values=0`. Ask for one lane at a time: the whole catalog is about 2,300 entries and over 1 MB, and is built on the instrument's interface thread. |
| GET | `library` | What the library holds. Query: `q` (name contains), `offset`, `limit` for snapshots. |
| POST | `library/export` | `{ roots, container: "json" \| "zip" }` → bundle JSON, or zip bytes. |
| POST | `library/plan` | `{ bundle, options }`, or the zip bytes as `application/zip` (options in the query: `onConflict`). Returns the plan; changes nothing. Always HTTP 200; read `ok`. |
| POST | `library/import` | Same body plus `requestId`. Installs all or nothing. |
| GET | `operations/{requestId}` | The stored result of a save or import (the last 64). 404: it was not done. |
| GET | `drafts` | `{ active, recoverable }`. |
| POST | `drafts` | Open a draft, or `{ recover: id }`. |
| GET | `drafts/{id}` | The draft's state. |
| DELETE | `drafts/{id}` | Close. `?keep=1` leaves it recoverable. |
| POST | `drafts/{id}/takeover` | Take the lease of a draft whose owner has been silent for 10 s. |
| GET | `drafts/{id}/catalog` | The catalog of the **draft's rig**. Same query as `catalog`. |
| POST | `drafts/{id}/commands` | One operation, or a batch. |
| POST | `drafts/{id}/snapshots` | `{ uids: […] }`: copy snapshots from the library into the draft. |
| GET / POST | `drafts/{id}/audition` | Read, or change `{ play, route, restart }`. |
| POST | `drafts/{id}/save` | Save into the library. |
| POST | `drafts/{id}/export` | `{ roots?, container }` → the draft as an exchange file, without saving. |
| GET | `events` | The event stream. |

Calls on a draft carry its lease: header `X-SF-Lease: <lease>` (or `lease` in
the JSON body).

The exchange format and import options are in [EXCHANGE.md](EXCHANGE.md).

## Drafts

A draft is a working copy of **one source snapshot** and **one module**, held
in a second engine (the instrument's cue rig, a separate process). The main
set does not hear it, share state with it, or wait for it.

```http
POST /api/v1/drafts
{ "source": { "snapshotUid": "1eb4…-1a2853…" }, "module": "new" }
```

`module` chooses what the draft's module starts as:

| Value | The draft's module |
| --- | --- |
| `"new"` or `{ "from": "new", "name": "…" }` | A new, empty module. |
| `{ "from": "@chassis" }` | A copy of the module loaded in the instrument, as it stands. |
| `{ "from": "<module id>" }` | A copy of that module. |
| `{ "from": …, "as": "same" }` | That module itself. Saving replaces it in the library (and is refused while it is loaded in the instrument). |

A copy gets its own id at open, so saving it never touches the original.

The draft's rig starts from the instrument's present state (mixer, returns,
tempo), loads the draft's module with every fader and stack knob at rest, and
recalls the source snapshot completely. What you hear is the snapshot.

The draft holds only the snapshots it needs: the source and those its module
refers to. Add more with `POST drafts/{id}/snapshots`.

Response:

```json
{ "ok": true, "result": {
    "id": "draft-9f2c…", "lease": "…", "state": "ready", "rev": 0, "serverEpoch": "…",
    "source": { "snapshotUid": "…", "name": "SNAP 008" },
    "module": { "id": "mod…", "name": "NEW MODULE", "from": "new" },
    "learning": false, "commands": 0, "libraryId": "…",
    "audition": { … } } }
```

| `state` | Meaning |
| --- | --- |
| `preparing` | Being loaded into the rig (at open, or being restored). Commands answer `AUDIO_UNAVAILABLE`. |
| `ready` | Commands are accepted. |
| `suspended` | The rig is not running. `reason` says why. The draft document is kept and is restored automatically when the rig is back. |

**One draft at a time.** A second `POST drafts` answers `BUSY` with
`details.draftId`. **One writer.** The lease returned at open identifies the
writer. Anyone paired may read (`GET drafts/{id}`, events).

While a draft is open, the instrument's own snapshot CUE plays the snapshot's
recorded clip instead of the rig. SETUP says so.

Closing: `DELETE drafts/{id}` discards the draft. `?keep=1` keeps its
document on disk; it then appears in `GET drafts` under `recoverable` and can
be reopened with `{ "recover": "<id>" }`. Neither saves anything into the
library.

If the draft's owner sends nothing and has no event stream open for 20
seconds, the draft stops sounding and its route is released. It stays open.

## Draft operations

```http
POST /api/v1/drafts/{id}/commands
{ "op": "setParameter", "args": { "target": "ctl:bass.sy_cutoff", "value": 0.42, "binding": "bass=SYNTH" } }

200 { "ok": true, "changed": true, "result": { …the parameter, read back… }, "rev": 7, "rigRev": 7, "heardRev": 6 }
```

Every operation is refused whole or done whole. Each is performed by the
same native function the instrument's own panel uses, so the result is what
the instrument would have produced.

Optional fields beside `op` and `args`:

- `expectedRevision`: refuse with `REVISION_CONFLICT` unless the draft is at
  this `rev`.
- `gesture`: see [Gestures](#gestures).

Target ids, bindings and scopes are defined in [CATALOG.md](CATALOG.md).

### Reading

| `op` | `args` | Result |
| --- | --- | --- |
| `getCatalog` | `lane?`, `domain?`, `learnable?`, `values?` | The draft rig's catalog (also `GET drafts/{id}/catalog`). |
| `getParameter` | `target` | One parameter with its value; for a step: `{ lit, value, macro, played, note, octave }`. |
| `getPattern` | `lane` | `{ pattern (native), velocity[], played[] }`. |
| `getMacro` | `fader`, `slot?` | `{ fader, slot, active, name, depth, value, ties[] }`. |
| `getModule` | | Faders with their four slots, stack knobs with their stops by name, plus the native sixteen knobs and MOTION. |
| `getSnapshots` | | The snapshots the draft holds. |
| `learnState` | | `{ learning, fader?, slot?, moves? }`. |
| `status` | | `{ playing, rendering, rigRev, heardRev, tempo, rate, learning }`. |

A tie in `getMacro`:

```json
{ "index": 0, "target": "ctl:bass.sy_cutoff", "label": "CUTOFF", "place": "7 BASS", "fullName": "7 BASS · CUTOFF",
  "lane": "bass", "binding": "bass=SYNTH", "amount": 0.6, "base": 0.25, "atFull": 0.85, "clamped": false }
```

Every tie carries `label`, `place`, `fullName` and, where it applies,
`section`, with the same meaning as in the catalog ([CATALOG.md](CATALOG.md)):
`3 CLOSED HAT · STEPS · STEP 7 VELOCITY`, `7 BASS · CONFIG · MOTION 1 · AMOUNT`,
`7 BASS · INSERT 2 DELAY · TIME`. A macro commonly ties the same `label` on
several lanes (six FILTERs), so list ties under their `place`, or by
`fullName`. A tie that is waiting for an effect or model that is not there
now is named as far as it can be: its place, and its id in capitals.

`amount` is a signed offset in normalized travel at the fader's full turn.
`base` is the value under it now, `atFull` where the full turn puts it, and
`clamped` whether the control's range cuts it short. For a CONFIG or step tie,
`reaches: false` means what it was taught on is not there now (another effect
or model); it waits.

### Values

| `op` | `args` | Notes |
| --- | --- | --- |
| `setParameter` | `target`, `value` (0–1) or `choice` (name or index), `binding?`, `outsideLearn?` | Works for `ctl:`, `cfg:` and `step:` targets. |
| `setStepVelocity` | `lane`, `step` (from 0), `value` (0–1) | At or above 0.005 a dark step is lit with the note it holds. Below, a lit step is put at rest. |
| `setPattern` | `lane`, `pattern` (native) | A whole pattern. Refused during Learn. |
| `setFader` | `fader` (1–4), `value` | Sweeps the active macro. Refused for the fader being taught. |
| `setStackKnob` | `position`, `value` | Sweeps a stack knob. |
| `recall` | `snapshotUid`, `scope?`, `notes?` | Recall a snapshot the draft holds. Refused during Learn. |

### Macros

| `op` | `args` | Notes |
| --- | --- | --- |
| `learnBegin` | `fader`, `slot?` (1–4), `mode?` (`new` \| `extend`) | See [Learn](#learn). |
| `learnCapture` | | |
| `learnCancel` | | |
| `activateMacroSlot` | `fader`, `slot` | Brings a bank slot up. The outgoing macro's contribution goes to zero; the incoming macro acts at the fader's unchanged position. Reading a slot with `getMacro` does not activate it. |
| `setMacro` | `fader`, `name?`, `depth?` | The active macro's name and depth. |
| `setMacroTie` | `fader`, `target`, `amount` (−1…1, not 0), `shape`? | Changes a tie's amount, or adds the tie. `shape` (FORMAT.md, A shape) says how it goes there; left out, a tie keeps the one it has, and `null` makes it a plain line. `NOT_LEARNABLE` if a macro cannot reach the target. |
| `removeMacroTie` | `fader`, `target` | |
| `clearMacro` | `fader` | |

### Stacks

| `op` | `args` | Notes |
| --- | --- | --- |
| `setStackStops` | `position`, `stops[]`, `name?` | Replaces the knob's stops. Each stop: `{ snapshotUid, scope?, takeNotes?, blendInstrument? }`. Up to 16. The snapshots must be in the draft. |

N (`takeNotes`) and M (`blendInstrument`) are off unless you set them. With N
on, the knob fades step velocities on the way and adopts the stop's pattern on
arrival, as the instrument does. With M on, each scoped lane's instrument
(model, sample, remaining CONFIG) blends. The bridge does not interpolate
anything the engine does not.

### Checkpoints and capture

| `op` | `args` | Notes |
| --- | --- | --- |
| `checkpoint` | `name` | Keeps the whole rig under a name. Up to 8. Refused during Learn. |
| `restore` | `name` | Puts the whole rig back. |
| `dropCheckpoint` | `name` | |
| `capture` | `name?`, `asHeard?` | Takes the draft's sound as a new snapshot inside the draft. By default the four faders are put down for the capture and back, so the snapshot holds the sound **under** the macros. `asHeard: true` captures what is heard, as the panel's take does. |

### Batches

```json
{ "batch": [ { "op": "setMacro", "args": { "fader": 2, "name": "FILTER" } },
             { "op": "setMacroTie", "args": { "fader": 2, "target": "ctl:bass.filter", "amount": -0.4 } } ] }
```

Up to 256 operations, run in order. Outside Learn a batch is atomic: if one
is refused, the rig is put back as it was before the batch and the answer has
`rolledBack: true`. During Learn a batch cannot be atomic; the answer says
`atomic: false` and stops at the first refusal.

### Gestures

A slider drag sends many values for one target. Mark them as one gesture:

```json
{ "op": "setParameter", "args": { "target": "ctl:bass.sy_cutoff", "value": 0.41 },
  "gesture": { "id": "g7f3a", "seq": 12 } }
```

- `seq` increases with each value. A value whose `seq` is not greater than
  the last one taken for that gesture is discarded (`{ ok: true, discarded: true }`).
- Send the next value when the previous request has answered, always sending
  the newest. The SDKs' `turn()` does this. This gives natural back-pressure
  and the last value always wins.
- Put `"end": true` on the final value.
- Consecutive values of one gesture on one target count as one entry in the
  draft's history.

## Learn

Learn follows the instrument's own procedure. Capture and preview are
separate steps.

| Step | Call | What happens |
| --- | --- | --- |
| Begin | `learnBegin { fader, slot?, mode }` | The bridge checkpoints the whole rig. The fader goes to full and stays there. `mode: "new"` empties the slot's macro first; `"extend"` keeps it. |
| Show | `setParameter`, `setStepVelocity` | Move learnable targets to where the macro's full turn should take them. You hear each change. |
| Capture | `learnCapture` | The instrument turns what moved into ties (signed offsets from where each stood, divided by the macro's depth) and restores the sound underneath. The fader is still at full, so the sound does not change. Nothing is saved to the library. |
| Preview | `setFader { fader, value }` | Sweep 0 → 1 and listen. |
| Cancel | `learnCancel` | The whole rig is restored from the checkpoint taken at Begin, including anything a plain Learn cancel would not undo. |

During Learn:

- An edit a macro cannot learn (a menu, a switch, a pattern, a model choice)
  is refused with `NOT_LEARNABLE`, so that what is captured is what was heard.
  To change the underlying sound deliberately, send `"outsideLearn": true`
  with `setParameter`; a cancel will undo it with everything else.
- The fader being taught cannot be moved (`BUSY`).
- `capture`, `recall`, `setPattern` and `checkpoint` are refused (`BUSY` /
  `NOT_LEARNABLE`).
- Only what you set is learned. MOTION, the playhead and readbacks are not.

A step-velocity endpoint of zero puts the step at rest while you listen;
Capture restores the stored pattern and records a negative tie instead.

## Audition

```http
POST /api/v1/drafts/{id}/audition
{ "play": true, "route": "main" }
```

| Field | Values |
| --- | --- |
| `play` | `true` loops the draft. `false` stops it. |
| `route` | `cue`: the instrument's cue outputs (3/4), stereo, beside the set. `main`: outputs 1/2, stereo, added to whatever the set is playing. `none`. |
| `restart` | `true` with `play`: start the loop from its beginning. |

Result:

```json
{ "playing": true, "route": "main", "audible": true, "heard": true,
  "routes": { "cue": { "available": false, "is": "…" }, "main": { "available": true, "is": "…" }, "phones": { "lit": false, "is": "…" } },
  "clock": "own", "mainRunning": false, "tempo": 132.0, "sampleRate": 48000,
  "rigRev": 7, "heardRev": 7, "load": 0.21, "gaps": 0,
  "answerMs": { "last": 3.1, "mean": 4.6, "most": 91.2, "count": 586 }, "openMs": 131 }
```

- `route: "cue"` is only available when the audio device has outputs 3/4 open
  (or the instrument's PHONES is lit). On a two-output device (laptop
  speakers, AirPods) choose `main`. The bridge never chooses `main` for you:
  it changes what the listener hears, so the tool must ask.
- `playing` with `audible: false` means the draft is running with nowhere to
  go; `silentBecause` says why.
- `main` is a monitoring choice owned by the draft. It is released when the
  draft closes or its owner goes silent. It does not touch mixer gains or
  anything stored.
- `phones` reports the instrument's own PHONES split (set left, cue right).
  It is switched on the instrument, not through the bridge.
- `clock`: with the main set running the draft follows its clock and tempo,
  on the same bar. With the set stopped the draft runs on its own clock.
- `heard`: the main engine is currently receiving the draft's frames.
- `rigRev` / `heardRev`: the number of changes applied to the rig, and the
  number that had been applied when the most recent audio block was rendered.
  When `heardRev >= rigRev` of a command's answer, that command is in the
  sound.
- `answerMs`: how long the rig has taken to answer operations (last, mean,
  longest), measured in the instrument. `openMs`: how long the rig took to
  load the draft.
- `load`: the rig's render time as a fraction of real time. `gaps`: main
  buffers for which the draft's audio was not ready (they were silence; the
  main audio never waits).

Authoring audition never falls back to a recorded clip. If the rig is not
there you get `AUDIO_UNAVAILABLE`, not old audio.

Latency: the rig renders about two device buffers plus 256 frames ahead (at
48 kHz with 512-frame buffers, about 27 ms) plus the device's own output
latency. Edits are not sample-immediate. Measured figures are in
[RESULTS.md](RESULTS.md).

## Saving

```http
POST /api/v1/drafts/{id}/save
{ "requestId": "req-3f…",
  "snapshot": { "name": "ACID FILTER BASE" },
  "module": { "name": "WAREHOUSE" },
  "keepMacros": [ 1, { "fader": 2, "name": "FILL" } ] }
```

| Field | Effect |
| --- | --- |
| `snapshot` | `true` or `{ name?, asHeard? }`: capture the draft's sound as a new snapshot (see `capture`) and add it to the library. |
| `module` | `true` or `{ name? }`: write the draft's module to the library under its own id. New if the library does not have that id; otherwise it replaces the library's, provided the library's revision is still the one this draft last read or wrote (`REVISION_CONFLICT` if someone changed it since; `BUSY` if that module is loaded in the instrument). |
| `keepMacros` | Faders whose active macro is also kept in the library as a separate macro. |
| `performance` | `{ id?, name, context?, ext? }`: also write a performance descriptor naming the saved module and its first snapshot (the new snapshot, or the draft's source). Needs `module`. With an `id` the library already has, it replaces that descriptor. |
| `requestId` | Makes the save safe to retry. The same id returns the stored result with `repeated: true` and creates nothing twice. |

The draft's rig builds an exchange bundle; the library takes it through the
same validated import as any file ([EXCHANGE.md](EXCHANGE.md)). Either
everything asked for is installed, or nothing is.

```json
{ "ok": true, "applied": true, "persisted": true,
  "saved": { "snapshotUid": "…", "moduleId": "mod…", "moduleRev": 1, "macroIds": [ "knob…" ], "performanceId": "perf-…" },
  "plan": { … } }
```

`applied`: the library in memory has it. `persisted`: it has been written to
disk. If `persisted` is false there is a `warning`; do not tell the user it is
saved to disk. On refusal: `ok: false`, `error` is the first problem and
`plan.errors` lists all of them.

Saving never loads the module into the instrument, recalls the snapshot, or
changes what is playing. The user loads the module on the instrument.

## Events

```http
GET /api/v1/events
Authorization: Bearer <token>
```

The response stays open and sends one JSON object per line
(`application/x-ndjson`). Read it with `fetch()` and a stream reader in a
browser, or by reading lines in any other client.

| `type` | When | Fields |
| --- | --- | --- |
| `hello` | First line. | `serverEpoch`, `seq` |
| `ping` | Every 2 s when idle. | |
| `draft.state` | The draft became ready, suspended, was taken over or closed. | `draftId`, `state`, `reason?`, `rev`, `closed?`, `takenOver?` |
| `draft.changed` | An operation changed the draft. | `draftId`, `rev`, `op` |
| `learn` | | `phase`: `began` \| `captured` \| `cancelled`, `fader?` |
| `audition` | The audition changed; twice a second while playing. | the audition object, `stoppedBecause?` |
| `library.changed` | A save or import was installed. | `saved?` |
| `resync` | This listener was too slow and events were dropped. | |

Every event has an increasing `seq`. There is **no replay**. After `hello`
(on every connection) and after `resync`, read the state you depend on again
(`GET drafts/{id}`, `getModule`). Audition events do not change `rev`.

## Revisions, retries and recovery

| Counter | Scope | Use |
| --- | --- | --- |
| `serverEpoch` | One run of the instrument. | If it changes, tokens and leases are gone; pair again and look for a recoverable draft. |
| Draft `rev` | One draft. | Increases with every change. Send `expectedRevision` to guard an edit. |
| `rigRev` / `heardRev` | The draft's rig. | Whether a change has reached the sound. Reset when the rig restarts. |
| Object `rev` | A module, kept knob, palette, arrangement in the library. | Guards replacement ([EXCHANGE.md](EXCHANGE.md)). |
| `binding` | A target's context. | Guards `setParameter` against a changed model or effect. |

**An answer is authoritative.** A command's HTTP response is sent after the
rig has applied it, with the value read back. There is no "accepted but not
yet applied" state to track.

**A lost answer.** If a request times out (504) or the connection drops, the
operation may or may not have happened. For edits: read the state again
(`getParameter`, `getModule`). For `save` and `library/import`: retry with the
same `requestId`, or ask `GET operations/{requestId}`.

**The rig stops** (crash, sample-rate change, cue rig switched off in SETUP).
The draft goes to `suspended`; commands answer `AUDIO_UNAVAILABLE`. The
bridge keeps the draft document: the state it began from and every change
since. When the rig is running again the bridge gives it the draft back and
replays the changes; the draft returns to `ready`. Sound does not restart by
itself. Snapshots captured in the draft keep their uids across a replay.

**The instrument quits.** An open draft's document is on disk (written within
two seconds of each change). After a restart it is listed under
`recoverable`. Recovering it replays it. Nothing starts playing.

**The owner disappears.** After 10 seconds of silence another paired client
may `takeover`. The old lease then answers `LEASE_EXPIRED`. A Learn in
progress stays in progress; the new owner captures or cancels it.

**The library changes under a draft.** A draft holds copies. Saving checks
the module's revision; snapshot uids cannot conflict.

## What version 1 does not do

`GET capabilities` reports each of these as `false` under `features`.

| Feature | Status |
| --- | --- |
| `multipleDrafts`, `multipleWriters` | One draft, one writer. |
| `events.replay` | No event history. Re-read after `hello` / `resync`. |
| `assets.upload` | A draft uses audio already in the library. New audio arrives by importing an exchange file. |
| `arrangement.draft` | Arrangements are exchanged, validated and imported, not edited live. |
| `motion.curveEdit` | MOTION curves are not edited through the bridge. Their amounts and rates are ordinary CONFIG values; curves travel inside snapshots. |
| `hardwareDraftControl` | Controllers always play the main set. The draft is edited through the bridge only. |
| `offlineRender` | No background audio rendering through the bridge. |
| `lanAccess` | Loopback only. |
