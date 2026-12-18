# The `--authoring` command line

Available from Build 175. These commands work on a library folder without the
instrument's window. Each prints one JSON document on standard output.

On macOS the binary is inside the app bundle:

```sh
SF=/Users/wiley/Developer/SF-000/build/SF000_artefacts/Release/SF-000.app/Contents/MacOS/SF-000
```

On Linux it is `build/SF000_artefacts/Release/SF-000`.

`--library DIR` chooses the library folder (the one that holds
`session.json`). Without it, the instrument's own library is used.

## Commands

| Command | Reads | Writes | Purpose |
| --- | --- | --- | --- |
| `--authoring catalog [--out FILE]` | library | `FILE` only | The parameter catalog for the rig as the library last saved it ([CATALOG.md](CATALOG.md)). |
| `--authoring list` | library | nothing | What the library holds: snapshots, modules, kept macros and stack knobs, palettes, arrangements, performances, each with its stable identity. |
| `--authoring validate FILE` | library, `FILE` | nothing | The import plan for an exchange file: what would be added, reused, copied or refused. |
| `--authoring export OUT --root KIND:ID …` | library | `OUT` only | Writes an exchange file: the zip bundle with audio for a name ending `.sf000` or `.sf000.zip`, the envelope alone for a name ending `.sf000.json`. |
| `--authoring import FILE` | library, `FILE` | **library** | Installs an exchange file, all or nothing. |
| `--authoring bridge` | — | nothing | Prints where the running instrument's bridge is listening. |
| `--authoring open` | — | nothing | Opens the reference tool in the browser, paired with the running instrument. |
| `--authoring fixtures DIR` | — | `DIR` only | Regenerates the example files of `authoring/fixtures/`. |

Options for `validate` and `import`:

- `--on-conflict fail|copy|replace` (default `fail`)
- `--expect ID=REV` (repeatable): the revision you believe the library holds,
  required by `replace`.

Roots for `export`: `snapshot:<uid>`, `macro:<id>`, `stack:<id>`,
`palette:<id>`, `module:<id>` (or `module:@chassis`), `arrangement:<id>` (or
`arrangement:@page`), `performance:<id>`. Use `list` to find identities.

## Exit status

| Status | Meaning |
| --- | --- |
| 0 | Done. |
| 1 | Not a command, or missing arguments. Usage is printed. |
| 2 | The file is not valid, or its plan has errors. Nothing was installed. |
| 3 | The library is open in a running SF-000 (import), or no running bridge was found (`bridge`). |
| 4 | A file could not be read or written, or the import was installed but could not be saved. |

## Reading while the instrument runs

`catalog`, `list`, `validate` and `export` never write to the library. They
read `session.json` as it was last saved, so edits the running instrument has
not saved yet are not seen. To work with the live state, use the bridge.

## One writer

A library has one writer at a time. The running instrument holds a lock on
its library. `import` takes the same lock for as long as it writes and exits
with status 3 if the instrument has it:

```json
{ "ok": false, "errors": [ { "code": "BUSY", "message": "This library is open in a running SF-000. …" } ] }
```

Import into a running instrument through its bridge instead
(`POST /api/v1/library/import`, see [PROTOCOL.md](PROTOCOL.md)).

## Examples

```sh
# What is in my library?
$SF --authoring list | python3 -m json.tool | less

# Export a module with everything it needs
$SF --authoring export ~/Desktop/warehouse.sf000 --root module:mod48xpf0llsgu01

# Check a file against a library without changing anything
$SF --authoring validate ~/Desktop/warehouse.sf000 --library ~/sf-test-library

# Install it into a library that is not open
$SF --authoring import ~/Desktop/warehouse.sf000 --library ~/sf-test-library

# Hand it to the instrument that is running (macOS): the instrument asks, then installs
open ~/Desktop/warehouse.sf000

# Export the catalog for offline tools
$SF --authoring catalog --out ~/Desktop/sf000-catalog.json
```

## A bridge without audio hardware

For developing a tool on a machine with no audio device, or in automated
tests:

```sh
$SF --bridgeserve 600 --library /tmp/sf-dev-library [--port 47800]
```

It runs the instrument's engine, session, second rig and bridge for the given
number of seconds with a simulated audio device, on a library in the given
folder (created with a short loop and two snapshots if empty). It prints the
bridge URL, the path of its `bridge.json` and a launch URL. Nothing is
audible. The reference page's own test (`tests/authoring/page_test.py`) and
the measurements in [RESULTS.md](RESULTS.md) use it. Point the SDK examples at
it with `SF000_BRIDGE_FILE=/tmp/sf-dev-library/authoring/bridge.json`.
