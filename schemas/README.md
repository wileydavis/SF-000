# Schemas

JSON Schema (draft 2020-12) for the authoring platform.

| File | Describes |
| --- | --- |
| `exchange.schema.json` | An exchange file's envelope (`sf000.exchange` 1). |
| `catalog.schema.json` | The parameter catalog (`sf000.catalog` 1). |
| `protocol.schema.json` | Bridge API v1: request and response bodies, every draft operation with its arguments, events, `bridge.json`, the tool manifest. Entries are under `$defs`; validate against `#/$defs/commandRequest`, `#/$defs/event`, and so on. |

The schemas check shape. The instrument's own validation
(`SF-000 --authoring validate`, `POST /api/v1/library/plan`, and the answers
to draft operations) is authoritative for everything else: identities,
references, bindings, what a macro can learn.

Checked against real output in this build: the six fixtures and the exported
catalog validate; `protocol.schema.json` is checked for well-formedness and
against sample requests.
