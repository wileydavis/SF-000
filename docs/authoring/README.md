# SF-000 authoring platform

Everything a separate tool needs to work with an SF-000 library, without
reading the instrument's source and without touching `session.json`.

The instrument is meant to stay stable. Tools for building macros, modules,
stacks and arrangements are meant to be written, replaced and thrown away
independently of it. This folder is the contract between the two.

| Document | What it covers | Since |
| --- | --- | --- |
| [QUICKSTART.md](QUICKSTART.md) | Start the instrument, open the reference page, learn a macro, save, export; keep things as `.sf000` files and bring them back by drop or double-click. | Build 175; files, 176 |
| [INTEGRATION.md](INTEGRATION.md) | The short contract for a new tool: connect, browse, draft, audition, Learn, build a module, save, recover. | Build 175 |
| [PROTOCOL.md](PROTOCOL.md) | The local bridge: HTTP endpoints, the event stream, draft commands, errors. | Build 175 |
| [CATALOG.md](CATALOG.md) | The parameter catalog: target ids, bindings, what a macro can learn, scopes. | Build 175 |
| [EXCHANGE.md](EXCHANGE.md) | The exchange file format, its file names, the ways a file gets into the instrument, and import rules. | Build 175; `.sf000`, drop and open, 176 |
| [CLI.md](CLI.md) | `SF-000 --authoring …` commands and exit codes. | Build 175 |
| [RESULTS.md](RESULTS.md) | What was measured, known limits, capabilities left off. | Build 175 |

Machine-readable contracts are in [`schemas/`](../../schemas). SDKs and the
reference client are in [`authoring/`](../../authoring).

## Versions

| Contract | Version |
| --- | --- |
| Exchange format | `sf000.exchange` 1 |
| Catalog | `sf000.catalog` 1 |
| Bridge API | `v1` |
| Native session format | see `FORMAT.md` |

## The rules a tool can rely on

1. A tool never writes to a library folder. It changes a library only through
   the bridge of a running instrument or through `--authoring import` on a
   library that is not open. A tool that only produces files needs neither:
   the user drops the `.sf000` on the instrument or double-clicks it, and the
   instrument asks before installing.
2. An import is validated completely before anything is installed. If any
   part is refused, nothing is installed.
3. A snapshot's content never changes under its `uid`.
4. An import never changes the module in the chassis, the arrangement on the
   page, or anything that is sounding.
5. Lanes are addressed by slug (`closed_hat`), never by number or bit.
6. Unknown fields under `ext` are carried through open, save and export.
