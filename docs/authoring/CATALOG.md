# The parameter catalog

`sf000.catalog`, version 1. First shipped in Build 175.

The catalog lists everything in a rig that a tool can read or set: every
panel control and every CONFIG value, with what it is, who owns it, what it
may do and where it stands. It is generated from the engine's own control
table and CONFIG pages at the moment you ask, so it describes the instrument
as it actually is, including which model each lane is playing.

Get it from the bridge (`GET /api/v1/catalog`, or per draft
`GET /api/v1/drafts/{id}/catalog`) or offline (`SF-000 --authoring catalog`).

Schema: [`schemas/catalog.schema.json`](../../schemas/catalog.schema.json).

## Top level

| Field | Meaning |
| --- | --- |
| `producer` | `{ app, build, commit }`. |
| `fingerprint` | A hash of every id, kind, binding, choice list and learn permission. It does not include values. If it has not changed, a cached catalog is still correct. |
| `lanes` | The eleven lanes in mixer order. `number` is what the mixer and the scope chips show (1 kick … 11 voice). `slug` is what you use in ids and scopes. `model`, `models`, `inserts`, `binding`, `patternLength`, `playsNotes`. |
| `effects` | Insert effect names. |
| `modulePositions` | The module's sixteen native positions: `{ position, kind: "macro" \| "stack" \| "none", fader?, stack?, bankSlots? }`. |
| `scope` | The names a scope can contain: lane slugs, `returns`, `bus`, `master`; and the stack-stop keys `takeNotes` (N) and `blendInstrument` (M). |
| `stepVelocity` | How step velocity targets are addressed. |
| `limits` | Pattern steps, arrangement parts, stack stops, insert slots, accepted arrangement morph lengths and fill lengths. |
| `parameters` | The list. |

## Target ids

| Form | Addresses |
| --- | --- |
| `ctl:<control id>` | A control in the engine's table: `ctl:bass.sy_cutoff`, `ctl:kick.send_a`, `ctl:ret.dub_time`, `ctl:bus.drive`. |
| `cfg:<place>:<lane or ->:<slot>:<id>` | A CONFIG value. `<place>` is `lane` (the lane's instrument), `insert` (slot 1–3), `return` (slot 0 DUB, 1 SPACE), `bus` or `master`. Example: `cfg:lane:kick:0:vel_sens`, `cfg:insert:bass:2:mix`. |
| `step:<lane>:<step>:velocity` | One step's velocity. `<step>` counts from 0. |

Use lane slugs. Never compute lane bit positions or storage indices: the
storage order is not the mixer order.

## A parameter

```json
{
  "id": "ctl:kick.sy_cutoff",
  "domain": "panel.model",
  "owner": { "lane": "kick", "model": "KICK FORGE" },
  "native": { "control": "kick.sy_cutoff", "index": 2 },
  "label": "IMPACT",
  "place": "1 KICK",
  "fullName": "1 KICK · IMPACT",
  "kind": "knob",
  "default": 0.5,
  "binding": "kick=KICK FORGE",
  "available": true,
  "can": { "write": true, "macroLearn": true, "stackMorph": true },
  "persistence": "snapshot",
  "timing": "continuous.glides",
  "value": 0.5, "text": "50", "base": 0.5, "motion": 0.0
}
```

| Field | Meaning |
| --- | --- |
| `id` | The target id to use in commands. |
| `domain` | `panel.model` (the eight sound knobs, which belong to the lane's current model), `panel.lane` (DECAY/GATE, DENSITY, FILTER, LEVEL), `send`, `eq`, `insert`, `generator`, `mixer`, `pocket`, `groove`, `fill`, `return`, `bus`, `master`, `transport`, `moduleMotion`, `moduleKnob`, `config`. |
| `owner` | Lane slug, model, insert slot and effect, or return, as applicable. |
| `native` | The exact serialized binding: for a control, its id and table index; for a CONFIG value, the `k/l/s/fx/id` a macro tie stores. |
| `label`, `group` | What the instrument calls it **now**. A lane has four MOTIONs; all four are listed whichever one the instrument's CONFIG page is showing (build 178; before that only the shown pair was). A MOTION's route is named by its number under the MOTION's group: `ROUTE 3 TARGET`, and its amount by where it goes: `ROUTE 3 TO PITCH SPREAD`, or `ROUTE 3 AMOUNT (NO TARGET)` while its target is OFF. That name changes when the target is changed; the id (`m4_r3_amt`) does not. `label` is the short name printed under the knob. It is not unique: every lane has a FILTER, and a lane's CONFIG has an ATTACK in more than one group. |
| `place`, `section`, `fullName` | Names for people (build 177). `place` is where it belongs: a lane by its number and name (`7 BASS`), `RETURN A`, `RETURN B`, `MASTER`, `THE RIG`, `THE MODULE`. `section` is what of that place it is part of, when it is part of something: `EQ`, `INSERT 2 DELAY`, `GENERATOR`, `POCKET`, `GROOVE`, `DRUM BUS`, `CONFIG · MOTION 1`. `fullName` joins the three (`7 BASS · CONFIG · MOTION 1 · AMOUNT`) and is unambiguous on its own. **Show `fullName`, or `label` under a `place` heading, wherever parameters from more than one place are listed together** (a macro's ties, a search result). Never show the target id as a name. |
| `kind` | `knob`, `bipolar` (centre is neutral), `list`, `toggle`, `hold`. |
| `choices` | For a list: its choices in order. Set a list with `"choice": "NAME"` or `"choice": index`. Do not compute fractions. |
| `default`, `value` | Normalized 0–1 travel. |
| `text` | The instrument's own formatting of the current value. |
| `base`, `motion` | For morphable controls: the value under the macros and stacks, and what MOTION is adding now. |
| `macro` | For learnable CONFIG values: what the macros are adding now. |
| `binding` | The context this meaning depends on (below). |
| `available`, `unavailableReason` | False when nothing is at that place now (an empty insert cell, the other SPACE model's knob). |
| `can.write` | It can be set. |
| `can.macroLearn` | A macro can be taught it or tied to it. `notLearnableReason` says why not. |
| `can.stackMorph` | A stack knob moves it between stops. |
| `persistence` | `snapshot`, `module` or `session`. |
| `timing` | `continuous`, `continuous.glides` (follows GLIDE), `stepped`, or `structural` (a CONFIG menu or switch: can change what other parameters exist). |

Values are normalized travel. The catalog does not invent physical units. Use
`text` for display.

## Bindings: the same id can mean different things

A lane's eight sound knobs keep their control ids when the lane's model
changes. `ctl:kick.sy_cutoff` is CUTOFF while the kick plays SYNTH and IMPACT
while it plays KICK FORGE. Snapshots and macros store the id, so a native
panel tie follows the *position*, not the meaning. That is the instrument's
behaviour and the catalog reports it; it does not hide it.

`binding` names the context a parameter's meaning depends on:

| Target | Binding |
| --- | --- |
| A model's sound knob, a lane's CONFIG | `<lane>=<MODEL>` |
| An insert's knob or CONFIG | `<lane>.<slot>=<EFFECT>` |
| SPACE's knobs and CONFIG | `space=<MODEL>` |
| Lane strip controls | `<lane>` |

Send the `binding` you read with a `setParameter` command. If the context has
changed since, the command fails with `TARGET_CONTEXT_CHANGED` instead of
moving whatever now sits at that position.

## What a macro can learn

`can.macroLearn` is true for:

- a lane's sound knobs, sends and EQ, pocket and GROOVE knobs, the returns'
  and the drum bus's knobs (`ctl:` targets);
- CONFIG values that turn and are not already a panel knob (`cfg:` targets);
- step velocities (`step:` targets).

It is false for menus, switches, keys, model and file choices, the master,
tempo, and the module's own faders and MOTION. A CONFIG value that is also on
the panel (`alsoOnPanel: true`) is learned through its `ctl:` target.

A macro tie is a signed offset in normalized travel, added to the value under
it and clamped to the control's range. It is not an absolute destination: the
same macro over a different snapshot ends somewhere else. `getMacro` reports
each tie's `base`, `atFull` and `clamped` for the current sound.

## Scopes

A stack stop or a recall takes part of the rig. Say which part by name:

```json
{
  "snapshotUid": "1eb4bc52158a4973-1a285336579",
  "scope": { "lanes": ["closed_hat"], "returns": false, "bus": false, "master": false },
  "takeNotes": true,
  "blendInstrument": false
}
```

Leave `scope` out for the whole rig. `takeNotes` is N; `blendInstrument` is M.
Both are off unless you set them. The instrument compiles this to its own
mask and reads it back the same way.

A tool that writes exchange files with the instrument closed has to write
the native mask itself. The catalog gives what it needs: each lane's
`scopeBit`, and under `scope.bits` the bits for `returns`, `bus`, `master`,
`takeNotes` and `blendInstrument`; `scope.whole` is the mask for the whole
rig. The Python SDK's `Catalog.scope_mask()` and `scope_names()` do the
arithmetic. Do not hard-code these numbers; read them from the catalog.

## Step velocity

`step:<lane>:<step>:velocity`, steps from 0 to 127.

- A value at or above 0.005 on a dark step lights it, keeping the note,
  octave, gate and ratchet it holds.
- A value below 0.005 puts a lit step at rest: it keeps its note, octave, gate
  and ratchet, its velocity returns to the default, and its locks are cleared.
- A macro tie to a step's velocity can raise a dark step from nothing without
  changing the stored pattern.
