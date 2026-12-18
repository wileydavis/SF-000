# authoring/

Everything shipped for tools that work with an SF-000 library. Documentation
is in [`docs/authoring/`](../docs/authoring/README.md).

| Folder | What it is |
| --- | --- |
| `web/` | The reference tool: `index.html`, `app.js`, `app.css`. Built into the instrument and served at `http://127.0.0.1:<port>/`. No build step, no dependencies. |
| `sdk/js/` | `sf000.js` (ES module, browser and Node 18+) and `sf000.d.ts` (TypeScript declarations). Built into the instrument and served at `/sdk/sf000.js` and `/sdk/sf000.d.ts`. |
| `sdk/python/` | `sf000.py`: offline builder and validator, and a bridge client. Standard library only. Also a command: `python3 sf000.py inspect\|validate\|pack`. |
| `examples/` | `build_module.py`, `build_arrangement.py` (offline); `learn_macro.py`, `learn_macro.mjs` (against the running instrument). |
| `fixtures/` | Six example exchange files, six that are wrong on purpose, the catalog they were made against, and `expected.json`. See below. |

There is nothing to install. The JS SDK is a single file with no imports.
The Python SDK is a single file with no third-party packages. To use the
TypeScript declarations, copy `sf000.js` and `sf000.d.ts` into your project.

## Fixtures

Made by the instrument itself (`SF-000 --authoring fixtures authoring/fixtures`)
from its own sounds, so they are free to redistribute. Their library id and
snapshot uids are fixed (`f1c7a5e5f1c7a5e5-…`). They keep the `.sf000.zip` name; each is the same
bundle a `.sf000` is and can be dropped on the instrument's window as it is.

| File | Shows |
| --- | --- |
| `01-filter-macro.sf000.zip` | One macro with one clearly audible action: fader 1 turns the bass lane's FILTER down (`ctl:bass.filter`, −0.40). Snapshot FX BASE. |
| `02-config-motion-macro.sf000.zip` | A macro on a CONFIG value: fader 1 raises MOTION 1's AMOUNT on the bass (`cfg:lane:bass:0:m1_depth`, +0.40). The snapshot sets MOTION 1's wave (SINE), rate (1/4) and target (CUTOFF) with no amount. |
| `03-velocity-macro.sf000.zip` | A macro on step velocities: brings in the dark closed-hat step 6 (+0.80) and takes out the lit step 10 (−0.75). Steps count from 0. |
| `04-full-module.sf000.zip` | A whole module: four macros on each of the four faders (all sixteen bank slots), three stack knobs with stops scoped by lane, N and M examples, a returns-and-bus scope, and MOTION on fader 1. Three snapshots. |
| `05-arrangement.sf000.zip` | An arrangement: a repeated snapshot, a part scoped to two lanes, a BREAK of three quarter-bars, a fill, a part that takes no notes, and a part with its own hit file (an audio asset in the bundle). |
| `06-performance.sf000.zip` | A performance descriptor naming fixture 04's module, fixture 05's arrangement and a first snapshot, with a context. |
| `neg-missing-dependency.sf000.zip` | Fixture 04 without one of the snapshots its stacks use. |
| `neg-conflicting-snapshot.sf000.zip` | Fixture 01 with the snapshot's content changed under the same uid. |
| `neg-conflicting-module.sf000.zip` | Fixture 01 with the module changed under the same id. |
| `neg-missing-asset.sf000.zip` | Fixture 05 without its audio file. |
| `neg-unsupported-capability.sf000.zip` | Fixture 01 requiring a capability no build has. |
| `neg-bad-arrangement.sf000.zip` | Fixture 05 with an invalid morph length, fill and BREAK. |
| `catalog.json` | The catalog of the rig the fixtures were made on. |
| `expected.json` | What the instrument answers for each file (`ok` and error codes), into an empty library and into one that already holds fixtures 01–06. |

The conflict fixtures import cleanly into an empty library: a conflict needs
something to conflict with. `expected.json` records both cases.

Try them:

```sh
SF=…/SF-000.app/Contents/MacOS/SF-000
mkdir /tmp/sf-try
for f in authoring/fixtures/0*.zip; do $SF --authoring import "$f" --library /tmp/sf-try; done
$SF --authoring validate authoring/fixtures/neg-conflicting-snapshot.sf000.zip --library /tmp/sf-try   # exit 2, IDENTITY_CONFLICT
python3 authoring/sdk/python/sf000.py inspect authoring/fixtures/04-full-module.sf000.zip
```
