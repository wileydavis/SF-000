# The SF-000 exchange format

`sf000.exchange`, version 1. First shipped in Build 175.

An exchange file carries things out of one SF-000 library and into another:
snapshots, kept macro and stack knobs, palettes, whole modules, arrangements
and performance descriptors, together with every snapshot, definition and
audio file they depend on. It is the only supported way for a tool to put
something into a library. A tool never edits `session.json`.

The payloads inside an exchange file are the native ones documented in
[`FORMAT.md`](../../FORMAT.md). The exchange format adds an envelope, a
dependency closure, identity rules and an all-or-nothing import. It does not
re-describe what a knob or a pattern means.

Machine-readable schema: [`schemas/exchange.schema.json`](../../schemas/exchange.schema.json).

## Two containers, three names

| Container | What it is | When to use it |
| --- | --- | --- |
| `name.sf000` | A zip with `bundle.sf000.json` at its root and each audio file at its library-relative path (`samples/<8 hex>/<name>`). | The file to keep, send and open. macOS opens this name with SF-000 (double-click, or `open name.sf000`). |
| `name.sf000.zip` | The same zip, byte for byte, under a name every other program recognises as a zip. | When something else needs to look inside it. Finder treats it as an archive, so it cannot be opened with SF-000 by double-click; drop it on the instrument instead. |
| `name.sf000.json` | The envelope alone. | Content with no audio files, or audio already in the destination library, or audio placed beside the file at the paths listed in `assets`. |

A reader decides which container it has from the content, not from the name:
a file that begins with the zip signature (`PK\x03\x04`) is the bundle,
anything else is read as the JSON envelope. Renaming between `.sf000` and
`.sf000.zip` changes nothing. A writer produces the envelope for a name ending
`.json` and the zip for any other name.

When a JSON envelope is read, the folder it is in is searched for its assets.
When a zip is read, it is checked (entry count, sizes, no absolute or `..`
paths) and unpacked to a temporary folder first.

## Bringing a file into the instrument

There are four ways in. All four run the same plan and the same all-or-nothing
install, and none of them loads anything or changes what is playing: the
content lands in the library (LIBRARY → MODULES, ARRANGEMENTS, the snapshot
list).

| Way | Instrument | What happens |
| --- | --- | --- |
| Drop the file on the instrument's window | running | The instrument reads it, shows what it holds and asks. **TAKE IT IN** installs it. The top bar then says what came in. |
| Double-click a `.sf000` in Finder, or `open name.sf000` | running or not | The same panel. If the instrument is not running it starts first. |
| The reference page: **Library files → Import** | running | The plan is shown on the page; **Import into the library** installs it. |
| `SF-000 --authoring import FILE` | not running | Installs it and prints the result ([CLI.md](CLI.md)). |

The panel shows the file's name and what would come in, by kind and name
(modules, macros, stack knobs, palettes, arrangements, performances), then
how many snapshots and audio files are new and how many the library already
has. Its other outcomes:

- **Everything is in the library already.** Nothing to do; one button.
- **The library has something under the same identity with different
  content.** The panel names what differs and offers **AS COPIES**: the
  incoming things get new identities and names and the library's own are left
  as they are (the `copy` conflict policy below). A second panel then shows
  that plan before anything is installed.
- **The file cannot be installed** (unsupported version or capability, a
  missing dependency or audio file, invalid content). The panel lists why;
  nothing is changed.

Several files dropped together are asked about one after another. A file
dropped while a panel is up waits its turn.

## Envelope

```json
{
  "format": "sf000.exchange",
  "version": 1,
  "bundleId": "urn:uuid:…",
  "producer": { "id": "sf000", "version": "0.1.0 8e3a8ce", "build": 175 },
  "requires": {
    "nativeSessionFormat": 1,
    "moduleLayout": 3,
    "capabilities": ["macro.panel-links.v1", "pattern.rest.v1"]
  },
  "roots": [ { "kind": "module", "id": "mod48xpf0llsgu01" } ],
  "sourceLibraryId": "1eb4bc52158a4973",
  "snapshotIds": { "1797531067769": "1eb4bc52158a4973-1a285336579" },
  "native": {
    "library": [ …snapshots… ],
    "modules": [ …modules… ],
    "keptKnobs": [ …kept macro and stack knobs… ],
    "stacks": [ …palettes… ],
    "arrangements": [ …arrangements… ],
    "defs": { "<print>": …definition… }
  },
  "performances": [ …performance descriptors… ],
  "assets": [
    { "file": "samples/634159b1/hit.wav", "sha256": "634159b1…", "bytes": 9704, "required": true }
  ],
  "ext": {}
}
```

| Field | Meaning |
| --- | --- |
| `format`, `version` | Must be `sf000.exchange` and `1`. A higher version is refused with `UNSUPPORTED_VERSION`. |
| `bundleId` | Identifies this file. Informational. |
| `producer` | Who wrote it. A tool writes its own `id` and `version`. |
| `requires.nativeSessionFormat` | The `FORMAT.md` version the payloads follow. |
| `requires.moduleLayout` | The sixteen-position module layout (3: positions 0–3 macro, 4–11 and 13–14 stack, 12 and 15 empty). |
| `requires.capabilities` | What the content uses. An import is refused with `UNSUPPORTED_CAPABILITY` if the build lacks any of them. See the table below. |
| `roots` | What was asked for. Everything else in the file is there because a root needs it. |
| `sourceLibraryId` | The library the file was exported from. Informational. |
| `snapshotIds` | Maps each snapshot number used inside this file to the snapshot's stable `uid`. Knobs, palettes and arrangement parts refer to snapshots by number; this table is what makes those numbers portable. |
| `native.library` | Snapshots, as `FORMAT.md` writes them. Each has an `id` (its number in this file) and a `uid`. |
| `native.modules` | `{ id, name, rev, knobs[16], motion }`. |
| `native.keptKnobs` | `{ id, kind: "macro" \| "stack", rev, knob }`. |
| `native.stacks` | Palettes (rack stacks): `{ id, name, kind, rev, snaps[], lanes[] }`. |
| `native.arrangements` | `{ id, name, rev, arrangement: { parts[] } }`. |
| `native.defs` | Definitions by print, for the prints the snapshots name. |
| `performances` | Performance descriptors (below). |
| `assets` | Every audio file the content names. `file` is the path inside a library; `sha256` and `bytes` identify the content; `missing: true` means the exporting library did not have the file. |
| `ext` | A tool's own data. Use a namespaced key (`"com.example.tool": { … }`). It is carried, not interpreted. |

Unknown fields on a module, kept knob, palette, arrangement or BREAK part are
kept by the instrument through open, save and export. Put tool data under
`ext` with a namespaced key. Unknown fields inside a snapshot follow the rules
in `FORMAT.md` (a snapshot's content is immutable; its `ext` and `name` are not
part of its identity).

### Capabilities

| Capability | The content uses |
| --- | --- |
| `macro.panel-links.v1` | Macro ties to panel controls (`links`). |
| `macro.config-links.v1` | Macro ties to CONFIG values (`cfg`, kinds 0–4). |
| `macro.step-velocity.v2` | Macro ties to step velocities (`cfg`, kind 5), including raising a dark step. |
| `macro.banks.v1` | More than one macro on a fader (`bank.slots`). |
| `stack.scopes.v1` | Per-stop scopes on a stack knob (`lanes`). |
| `stack.velocity-morph.v1` | A stop with N lit. |
| `stack.instrument-blend.v1` | A stop with M lit. |
| `pattern.rest.v1` | Dark steps that hold a note (`rest`). |
| `module.motion.v1` | MOTION on a module's knobs. |
| `arrangement.native.v1` | A native arrangement. |
| `performance.descriptor.v1` | A performance descriptor. |
| `macro.shapes.v1` | A tie, of any kind, with a `shape`: its range, its start, its curve or points (FORMAT.md, A shape). |
| `module.room.v1` | A module with a room of its own (`room`): SPACE's reverb, its settings, its impulse responses. |

A tool that builds a file should list exactly the capabilities its content
uses. The validator warns (`UNDECLARED_CAPABILITY`) when the content uses one
that is not listed.

## Identity

**Snapshots are immutable and identified by `uid`.** On import, for each
snapshot in the file:

| The destination library… | Result |
| --- | --- |
| does not have that `uid` | `new`: the snapshot is added and keeps its `uid`. It gets a new local number; every reference in the file is remapped. |
| has that `uid` with the same content | `reuse`: nothing is added. |
| has that `uid` with different content | `IDENTITY_CONFLICT`. With `onConflict: "copy"` the incoming snapshot is added under a new `uid`, and the references in this file point at the copy. |

"Same content" is decided after both are read and written back by the build,
ignoring the local number, the name, the time it was taken in and `ext`.

**Modules, kept knobs, palettes, arrangements and performances are mutable and
identified by `id`, with a revision `rev`.** An object with no `rev` is at
revision 1.

| The destination library… | `onConflict` | Result |
| --- | --- | --- |
| does not have that `id` | any | `new`: added with the file's `rev`. |
| has that `id` with the same content | any | `reuse`. |
| has that `id` with different content | `fail` (default) | `IDENTITY_CONFLICT`. |
| | `copy` | `copy`: added under a new `id`. |
| | `replace` | `update`, only if `expected[id]` equals the library's current `rev`; otherwise `REVISION_CONFLICT`. The stored `rev` becomes current + 1. |
| has that `id`, and it is the module in the chassis or the arrangement on the page | `replace` | `BUSY`. An import never changes what is loaded and playing. Import as a copy, or load another module first. |

## Dependencies

A file must contain, or the destination library must already hold, every
snapshot its knobs, palettes, arrangement parts and performances refer to.
Anything else is `MISSING_DEPENDENCY`, reported with the object's path and the
snapshot's `uid`.

A module's `room` (`FORMAT.md`, "A module's room") names audio too: the impulse
responses in `places`, and `samples`. They are in the file whether the module's
snapshots are new to the destination or not. In `assets`, `for` says in words
what each file is for, and an error about a file repeats it.

Every audio file a new snapshot, module or arrangement names must be in the bundle or
already in the destination library with the same content. Otherwise the import
fails with `MISSING_ASSET`. A bundled file whose bytes do not match its
`sha256`, or that is not in the `samples/<first 8 hex of its sha256>/` folder,
is also `MISSING_ASSET`; the plan's `assets` list shows it with
`"action": "corrupt"`.

## Import is all or nothing

1. **Plan.** The whole file is validated against the destination library:
   format, capabilities, snapshot identity, object identity, references, limits,
   arrangement part fields, assets. Planning changes nothing.
2. **Install.** Only if the plan has no errors: assets are copied, definitions
   and snapshots are added, objects are installed with their references
   remapped, and the library is saved once.

If any error is found, nothing is installed. The result always says which
happened:

```json
{
  "ok": true,
  "applied": true,
  "persisted": true,
  "errors": [], "warnings": [],
  "snapshots": [ { "uid": "…", "name": "…", "action": "new" } ],
  "objects":   [ { "kind": "module", "id": "…", "name": "…", "action": "new" } ],
  "assets":    [ { "file": "samples/…", "action": "copy" } ],
  "installed": [ { "kind": "module", "id": "…", "rev": 1, "action": "new" } ],
  "resolved":  [ { "uid": "…", "id": 1797531067769 } ],
  "definitions": { "new": 0, "reused": 34 },
  "library": { "id": "…", "changes": 9 }
}
```

`applied` means the library in memory changed. `persisted` means the save to
disk completed. A response with `applied: true, persisted: false` is a
`PERSISTENCE_FAILED` condition: the library holds the content but the disk
does not yet. Importing the same file again is safe: everything already
installed is `reuse`.

## Diagnostics

Each error and warning is `{ code, message, path, details }`.

| Code | Meaning |
| --- | --- |
| `UNSUPPORTED_VERSION` | Not `sf000.exchange` version 1, or a newer native format. |
| `UNSUPPORTED_CAPABILITY` | The file requires something this build does not do. |
| `INVALID_TARGET` | A malformed object or field. `path` says where. |
| `MISSING_DEPENDENCY` | A referenced snapshot is neither in the file nor in the library. |
| `MISSING_ASSET` | A needed audio file is absent or does not match its hash. |
| `IDENTITY_CONFLICT` | Same `uid` or `id`, different content. |
| `REVISION_CONFLICT` | `replace` without the library's current revision in `expected`. |
| `BUSY` | The target is loaded (module in the chassis, arrangement on the page). |
| `QUEUE_FULL` | More than 4096 snapshots, 1024 objects or 4096 assets in one file. |
| `PERSISTENCE_FAILED` | Installed in memory; the save did not complete. |

## Arrangement parts

Validated before install, with the part's index in `path`:

| Field | Accepted |
| --- | --- |
| `snap` | A snapshot number resolvable through `snapshotIds`. Absent on a BREAK. |
| `bars` | 1–256. |
| `morph` | 0, 0.25, 0.5, 1, 2, 4, 8, 16, 32, 64, 128 or 256 bars. |
| `lanes` | Part scope mask. Absent means the whole rig. Do not put stack N/M bits here. |
| `notes` | Boolean, default true. |
| `fill` | 0, 1, 2 or 4 quarter-bars. |
| `transIn`, `transHit` | 0, 1 or 2; with 2, `inFile` / `hitFile` must be an asset. |
| `inDb`, `hitDb` | −24 to +12. |
| `break` | 1–64 quarter-bars; a BREAK has no `snap`. |

At most 64 parts.

## Performance descriptors

A performance descriptor names a starting context. The instrument stores and
carries it; no import applies it to the running set.

```json
{
  "id": "perf-warehouse",
  "name": "WAREHOUSE SET",
  "rev": 1,
  "moduleId": "mod48xpf0llsgu01",
  "arrangementId": "arrai1fz2okq8m6e",
  "initialSnapshotUid": "1eb4bc52158a4973-1a285336579",
  "context": { "bpm": 132 },
  "ext": {}
}
```

Exporting a performance exports the module, arrangement and snapshot it names.

## What is not in version 1

- An arrangement is exchanged, validated and installed. It is not edited
  through a live draft.
- Local MOTION curves travel inside their snapshot. There is no separate
  curve object.
