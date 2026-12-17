// Teach a macro on the running instrument, from Node 18+ (no packages needed).
//
//   node learn_macro.mjs ["SNAPSHOT NAME"] [--route main]
//
// The same steps as learn_macro.py, with the JavaScript SDK.
import { readFileSync } from 'node:fs';
import { homedir, platform } from 'node:os';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
const { SF000, stop } = await import(join(here, '..', 'sdk', 'js', 'sf000.js'));

const bridgeFile = platform() === 'darwin'
  ? join(homedir(), 'Library', 'Application Support', 'SF-000', 'authoring', 'bridge.json')
  : join(process.env.XDG_CONFIG_HOME || join(homedir(), '.config'), 'SF-000', 'authoring', 'bridge.json');
const bridge = JSON.parse(readFileSync(process.env.SF000_BRIDGE_FILE || bridgeFile, 'utf8'));
const sf = await SF000.connect({ baseUrl: `http://127.0.0.1:${bridge.port}`, secret: bridge.nativeSecret });

const args = process.argv.slice(2);
let route;
if (args.includes('--route')) { const i = args.indexOf('--route'); route = args[i + 1]; args.splice(i, 2); }
const lib = await sf.library({ q: args[0], limit: 5 });
if (!lib.snapshots.length) throw new Error('No such snapshot in the library.');
const snap = lib.snapshots[lib.snapshots.length - 1];
console.log('source:', snap.name, snap.uid);

const draft = await sf.openDraft({ snapshotUid: snap.uid, module: { from: 'new', name: 'SCRIPTED JS' } });
try {
  const au = await draft.audition(route ? { play: true, route } : { play: true });
  if (!au.audible) console.log('playing, but not audible:', au.silentBecause);

  const cat = await draft.catalog({ lane: 'bass' });
  const filter = cat.parameters.find((p) => p.id === 'ctl:bass.filter');
  await draft.learnBegin(2);
  // A drag: values sent as fast as the instrument answers, the last one always applied.
  const g = draft.turn(filter.id, { binding: filter.binding });
  for (let i = 1; i <= 20; i++) g.update(Math.min(1, filter.value + 0.3 * (i / 20)));
  await g.end(Math.min(1, filter.value + 0.3));
  await draft.setStepVelocity('closed_hat', 6, 0.8);
  const macro = (await draft.learnCapture()).result;
  console.log('learned:', macro.ties.map((t) => [t.target, Number(t.amount.toFixed(2))]));

  // A stack knob: the source, then only its closed hat again with N (a no-op musically; it shows the call).
  await draft.setStackStops(4, [stop(snap.uid), stop(snap.uid, { lanes: ['closed_hat'], takeNotes: true })]);

  const saved = await draft.save({ module: { name: 'SCRIPTED JS' } });
  console.log('saved:', saved.saved, 'written to disk:', saved.persisted);
} finally {
  await draft.close();
}
