# Integration contract for a new tool

The short version of everything a tool needs. Details are in
[PROTOCOL.md](PROTOCOL.md), [CATALOG.md](CATALOG.md) and
[EXCHANGE.md](EXCHANGE.md). The reference page (`authoring/web/app.js`, about
400 lines) does all of it and is meant to be read.

A tool is a folder of static files served by the instrument, or any program
on the same computer. It talks to the instrument only through the bridge. It
never opens the library folder.

## 1. Start and connect

| | |
| --- | --- |
| Where | `http://127.0.0.1:<port>/` (port in `bridge.json`, normally 47800). |
| A page | Served from `<data folder>/authoring/tools/<id>/` with a `sf000-tool.json`. Opened with `#k=<launch secret>`. |
| | `import { SF000 } from '/sdk/sf000.js'; const sf = await SF000.connect();` |
| A program | Reads `nativeSecret` from `bridge.json`. `sf000.Bridge.connect()` in Python; `SF000.connect({ baseUrl, secret })` in Node. |
| Then | `const caps = await sf.capabilities()` and check `caps.apiVersion === 1` and the `features` you need. |

Open the event stream once: `sf.events(onEvent)`. On `hello` and `resync`,
re-read whatever you show.

## 2. Browse sources

```js
const lib = await sf.library({ q: 'ACID', limit: 100 });
// lib.snapshots[] { uid, name }   lib.modules[] { id, name, rev, inChassis }
// lib.macros[]  lib.stackKnobs[]  lib.palettes[]  lib.arrangements[]  lib.performances[]
```

Identify snapshots by `uid` and everything else by `id`. Names are for
people.

## 3. Open a draft

```js
const draft = await sf.openDraft({ snapshotUid, module: 'new' });
// or module: { from: '@chassis' | moduleId, as: 'copy' | 'same', name }
```

One draft at a time (`BUSY` otherwise; `sf.attachDraft()` re-attaches after a
reload or takes over an abandoned one). The draft is a copy in a second
engine. Nothing you do to it reaches the set.

Read what can be edited, a lane at a time:

```js
const cat = await draft.catalog({ lane: 'bass' });
// cat.lanes[] (all eleven, mixer order)   cat.parameters[] (this lane's)
// each parameter: id, label, kind, choices, value, text, binding, can.{write,macroLearn,stackMorph}
```

## 4. Audition

```js
const au = await draft.audition({ play: true });
if (!au.audible) {
  // au.silentBecause explains. On a two-output device ask the user, then:
  await draft.audition({ route: 'main' });
}
```

Never choose `main` without the user: it adds the draft to what the audience
hears. Show `au.route`, `au.audible` and `au.clock`. `audition` events arrive
twice a second while playing.

## 5. Edit

```js
await draft.setParameter('ctl:bass.sy_cutoff', 0.42, { binding: p.binding });
await draft.setParameter('cfg:lane:bass:0:m1_src', { choice: 'SINE' });
await draft.setStepVelocity('closed_hat', 6, 0.8);         // step from 0

const g = draft.turn('ctl:bass.filter', { binding });      // a drag
slider.oninput  = () => g.update(+slider.value);
slider.onchange = () => g.end(+slider.value);
```

Every answer carries the value read back and the draft's `rev`. Send
`binding` so a stale target fails with `TARGET_CONTEXT_CHANGED` instead of
moving something else. Reload the lane's catalog after a structural change
(a model, an effect, a CONFIG menu).

## 6. Learn, capture, scrub

```js
await draft.learnBegin(1, { slot: 1, mode: 'new' });    // fader 1 goes to full
await draft.setParameter('ctl:bass.filter', 0.2);       // show the endpoint; you hear it
await draft.setStepVelocity('closed_hat', 6, 0.8);
const macro = (await draft.learnCapture()).result;      // ties: target, amount, base, atFull, clamped
await draft.setFader(1, 0.5);                           // scrub; or draft.turnFader(1)
// or: await draft.learnCancel();                       // everything back as before learnBegin
```

While learning, edits a macro cannot learn answer `NOT_LEARNABLE`. Show
`macro.ties` to the user before saving; adjust with `setMacroTie` /
`removeMacroTie`.

## 7. Build the module

```js
await draft.activateMacroSlot(2, 3);                    // fader 2, bank slot 3 (then learnBegin(2, { slot: 3 }))
await draft.setMacro(2, { name: 'FILL', depth: 1 });
await draft.setStackStops(4, [                          // position 4 = stack knob 1 (catalog.modulePositions)
  stop(uidA),
  stop(uidB, { lanes: ['closed_hat'], takeNotes: true }),
  stop(uidC, { lanes: ['bass'], blendInstrument: true }),
]);                                                     // the SDK adds the snapshots to the draft first
const view = await draft.getModule();                   // faders × slots, stacks × stops, by name
```

Scopes are lane slugs plus `returns`, `bus`, `master`. N and M are explicit
and default to off.

## 8. Save and export

```js
const r = await draft.save({
  snapshot: { name: 'ACID BASE' },          // the sound under the macros, as a new snapshot
  module: { name: 'WAREHOUSE' },            // the module, under the draft's module id
  keepMacros: [1],                          // also as separate macros
  performance: { name: 'WAREHOUSE SET', context: { bpm: 132 } },   // optional descriptor
  requestId,                                // reuse it if you retry
});
// r.saved { snapshotUid, moduleId, moduleRev, macroIds, performanceId }   r.persisted

const zip = await draft.export({ container: 'zip' });   // ArrayBuffer: the zip bundle (save it as name.sf000), without saving
```

All or nothing. On refusal the error is the first problem and
`err.body.plan.errors` has all of them. Tell the user "saved" only when
`persisted` is true. Saving does not load anything into the instrument.

Library files, without a draft: `sf.exportLibrary(roots, { container })`,
`sf.plan(bundle)`, `sf.importBundle(bundle, { onConflict }, requestId)`.

## 9. Recover and cancel

| Situation | What to do |
| --- | --- |
| Page reloaded | `await sf.attachDraft()`. |
| Event `draft.state` with `state: "suspended"` | Show `reason`. Commands will answer `AUDIO_UNAVAILABLE`. Wait for `state: "ready"`; then re-read. The draft's content is restored by the bridge. Audition is stopped; offer Play again. |
| Request timed out | Re-read (`draft.refresh()`, `getModule`). For `save` / `importBundle`, retry with the same `requestId`. |
| `serverEpoch` changed (instrument restarted) | Pair again. `sf.drafts()` lists `recoverable`; `sf.recoverDraft(id)`. |
| User abandons | `draft.close()` discards. `draft.close({ keep: true })` leaves it recoverable. |
| `LEASE_EXPIRED` | Another client took the draft over. Stop writing. |

## Offline tools

With the instrument closed, a tool works on files:

1. `SF-000 --authoring export … ` and `--authoring catalog --out …` give it
   snapshots and a catalog.
2. `authoring/sdk/python/sf000.py` builds modules, stacks, arrangements and
   performances by name (`BundleBuilder`), validates structure and packs a
   `.sf000` bundle.
3. `SF-000 --authoring validate` is the authoritative check;
   `--authoring import` installs into a library that is not open.

An offline tool cannot make a snapshot from nothing or hear anything. Sound
and Learn need the bridge.

## What a tool must not assume

- That a control id means the same thing after a model change. Use `binding`.
- That a macro tie is an absolute destination. It is an offset from the
  sound under it; show `base` and `atFull`.
- That lane numbers are storage order. Use slugs.
- That an HTTP 200 on `save` means written to disk. Read `persisted`.
- That events are complete. Re-read on `hello` and `resync`.
- That features listed as `false` in `capabilities` exist.
