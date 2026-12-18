// SF-000 reference tool. A small page that does the whole first workflow with a
// mouse, using only the public SDK (sdk/sf000.js):
//   choose a snapshot → hear it loop → edit → learn a macro → sweep it →
//   build a module → save to the library → export.
// It is a demonstration of the protocol, not the creator tool. Read it as an example.

import { SF000, stop as makeStop, requestId } from './sdk/sf000.js';

const $ = (id) => document.getElementById(id);
function h(tag, attrs, ...kids) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs || {})) {
    if (v === undefined || v === null || v === false) continue;
    if (k === 'class') e.className = v;
    else if (k === 'text') e.textContent = v;
    else if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else if (k === 'value') e.value = v;
    else if (k === 'checked' || k === 'disabled' || k === 'selected') e[k] = !!v;
    else e.setAttribute(k, v === true ? '' : v);
  }
  for (const kid of kids.flat()) if (kid !== null && kid !== undefined && kid !== false) e.append(kid.nodeType ? kid : document.createTextNode(String(kid)));
  return e;
}
const fmt = (v) => (typeof v === 'number' ? v.toFixed(3) : '');

const state = {
  sf: null, draft: null, library: null, selectedUid: null, catalog: null, lane: 'kick', tab: 'panel',
  module: null, audition: null, stack: 4, importPending: null, saveId: null,
};

function log(line) {
  const el = $('log');
  el.textContent = (new Date().toLocaleTimeString() + '  ' + line + '\n' + el.textContent).slice(0, 6000);
}
function showError(e, where) {
  const msg = e && e.code ? `${e.code}: ${e.message}` : String(e && e.message ? e.message : e);
  log((where ? where + ' — ' : '') + msg);
  const b = $('banner');
  b.textContent = msg; b.classList.remove('hidden');
  clearTimeout(showError.t); showError.t = setTimeout(() => b.classList.add('hidden'), 8000);
}
/** Run an async action, showing any error. */
function act(where, fn) { return async (...a) => { try { return await fn(...a); } catch (e) { showError(e, where); } }; }

// ---------------------------------------------------------------- library
async function loadLibrary() {
  state.library = await state.sf.library({ q: $('q').value.trim() || undefined, limit: 300 });
  const list = $('snapshots'); list.replaceChildren();
  for (const s of state.library.snapshots) {
    list.append(h('div', { class: 'item' + (s.uid === state.selectedUid ? ' sel' : ''), role: 'option', onclick: () => { state.selectedUid = s.uid; state.selectedName = s.name; renderLibrarySelection(); } },
      h('span', { text: s.name }), h('span', { class: 'muted', text: s.uid.slice(-6) })));
  }
  if (state.library.snapshotsTotal > state.library.snapshots.length) list.append(h('div', { class: 'item muted', text: `${state.library.snapshotsTotal - state.library.snapshots.length} more: filter to see them` }));
  const mc = $('moduleChoice'); const was = mc.value; mc.replaceChildren();
  mc.append(h('option', { value: 'new', text: 'A new, empty module' }));
  for (const m of state.library.modules) mc.append(h('option', { value: m.id, text: `A copy of ${m.name}${m.inChassis ? ' (in the chassis)' : ''}` }));
  if ([...mc.options].some((o) => o.value === was)) mc.value = was;
  // what can be exported as a file: everything the library holds by an id, and the selected snapshot
  const ep = $('exportPick'); const epWas = ep.value; ep.replaceChildren();
  const add = (kind, list, label) => { for (const x of list || []) ep.append(h('option', { value: kind + ':' + x.id, text: `${label}: ${x.name || x.id}` })); };
  add('module', state.library.modules, 'Module');
  add('arrangement', state.library.arrangements, 'Arrangement');
  add('macro', state.library.macros, 'Macro');
  add('stack', state.library.stackKnobs, 'Stack knob');
  add('palette', state.library.palettes, 'Palette');
  add('performance', state.library.performances, 'Performance');
  ep.append(h('option', { value: 'snapshot:', text: 'The snapshot selected above' }));
  if ([...ep.options].some((o) => o.value === epWas)) ep.value = epWas;
  $('exportLib').disabled = false;
  renderLibrarySelection();
}
function download(bytes, name) {
  const url = URL.createObjectURL(new Blob([bytes], { type: 'application/zip' }));
  const a = h('a', { href: url, download: (name || 'export').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '') + '.sf000' });
  document.body.append(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(url), 5000);
}
function renderLibrarySelection() {
  for (const it of $('snapshots').children) it.classList.toggle('sel', it.firstChild && it.firstChild.textContent === state.selectedName && !!state.selectedUid);
  $('open').disabled = !state.selectedUid || !!state.draft;
  $('stopAdd').disabled = !state.draft || !state.selectedUid;
}
async function loadRecoverable() {
  const { recoverable } = await state.sf.drafts();
  const el = $('recoverable'); el.replaceChildren();
  if (!recoverable.length || state.draft) return;
  el.append(h('h2', { text: 'Drafts kept for later' }));
  for (const d of recoverable) {
    el.append(h('div', { class: 'row' }, h('span', { text: `${d.sourceName} → ${d.moduleName}` }),
      h('button', { class: 'small', text: 'Recover', onclick: act('recover', async () => { setDraft(await state.sf.recoverDraft(d.id)); }) })));
  }
}

// ---------------------------------------------------------------- draft lifecycle
async function setDraft(draft) {
  state.draft = draft;
  state.catalog = null; state.module = null;
  const on = !!draft;
  for (const id of ['play', 'stop', 'save', 'export', 'closeDraft', 'closeKeep', 'stackKnob', 'stopClear']) $(id).disabled = !on;
  renderBadge();
  renderLibrarySelection();
  if (!on) { $('params').replaceChildren(); $('faders').replaceChildren(); $('stops').replaceChildren(); $('auditionSays').textContent = 'Open a draft to hear it.'; await loadRecoverable(); return; }
  $('recoverable').replaceChildren();
  $('snapName').value = (draft.info.source.name + ' EDIT').slice(0, 32);
  $('modName').value = draft.info.module.name;
  state.audition = draft.info.audition;
  renderAudition();
  await loadCatalog();      // first: the module's stops are shown by the catalog's lanes
  await loadModule();
}
function renderBadge() {
  const b = $('draftBadge'); const d = state.draft;
  if (!d) { b.textContent = 'no draft'; b.className = 'badge off'; return; }
  const st = d.info.state;
  b.textContent = `draft: ${d.info.source.name} · ${st} · rev ${d.rev}`;
  b.className = 'badge' + (st === 'ready' ? '' : st === 'preparing' ? ' warn' : ' bad');
}
// The catalog is read a lane at a time: one lane's is a couple of hundred entries, the whole rig's a couple of thousand.
async function loadCatalog() {
  if (!state.draft) return;
  const lane = state.lane;
  const cat = await state.draft.catalog({ lane });
  if (lane !== state.lane) return;       // another lane was chosen meanwhile
  state.catalog = cat;
  renderLanes(); renderParams(); renderStack();
}
async function loadModule() {
  if (!state.draft) return;
  state.module = await state.draft.getModule();
  renderModule(); renderStack();
}

// ---------------------------------------------------------------- audition
function renderAudition() {
  const a = state.audition; if (!a) return;
  $('routeCue').disabled = !a.routes.cue.available && !a.routes.phones.lit;
  $('routeCue').checked = a.route === 'cue'; $('routeMain').checked = a.route === 'main';
  $('play').classList.toggle('on', a.playing);
  let says;
  if (!a.playing) says = 'Stopped.';
  else if (a.audible) says = `Playing on ${a.route === 'main' ? 'outputs 1/2' : 'the cue outputs'} · ${a.clock === 'main' ? 'following the set' : 'on its own clock'} · ${a.tempo.toFixed(1)} bpm`;
  else says = 'Playing, but not audible: ' + (a.silentBecause || 'no route.');
  says += ` · rig load ${Math.round((a.load || 0) * 100)} % · gaps ${a.gaps}`;
  $('auditionSays').textContent = says;
}
async function audition(change) { state.audition = await state.draft.audition(change); renderAudition(); }

// ---------------------------------------------------------------- parameters
function renderLanes() {
  const el = $('lanes'); el.replaceChildren();
  for (const l of state.catalog.lanes) {
    el.append(h('button', { class: l.slug === state.lane ? 'on' : '', text: `${l.number} ${l.name}`, title: `${l.slug} · ${l.model}`, onclick: act('lane', async () => { state.lane = l.slug; renderLanes(); $('params').replaceChildren(); await loadCatalog(); }) }));
  }
}
function paramRow(p) {
  const valEl = h('span', { class: 'val', text: p.text || fmt(p.value) });
  const after = (r) => { if (r && r.result) { valEl.textContent = r.result.text || fmt(r.result.value); } renderBadge(); };
  let control;
  if (p.kind === 'list') {
    control = h('select', { onchange: act(p.id, async (ev) => after(await state.draft.setParameter(p.id, { choice: ev.target.value }, { binding: p.binding }))) },
      p.choices.map((c, i) => h('option', { value: c, text: c, selected: Math.round((p.value || 0) * Math.max(1, p.choices.length - 1)) === i })));
  } else if (p.kind === 'toggle' || p.kind === 'hold') {
    control = h('input', { type: 'checkbox', checked: (p.value || 0) >= 0.5, onchange: act(p.id, async (ev) => after(await state.draft.setParameter(p.id, ev.target.checked ? 1 : 0, { binding: p.binding }))) });
  } else {
    let g = null;
    control = h('input', { type: 'range', min: 0, max: 1, step: 0.001, value: p.value || 0,
      oninput: (ev) => { g = g || state.draft.turn(p.id, { binding: p.binding }); g.update(Number(ev.target.value)).then(after, (e) => showError(e, p.id)); },
      onchange: (ev) => { const gg = g || state.draft.turn(p.id, { binding: p.binding }); g = null; gg.end(Number(ev.target.value)).then(after, (e) => showError(e, p.id)); } });
  }
  return h('div', { class: 'param' + (p.can.macroLearn ? ' learn' : ''), title: p.id + (p.can.macroLearn ? '' : '\n' + (p.notLearnableReason || '')) },
    h('span', { class: 'name', title: (p.fullName || p.label || '') + '\n' + p.id }, p.label || p.id, h('small', { text: p.group || p.section || '' })), control, valEl);
}
async function renderParams() {
  const el = $('params'); el.replaceChildren();
  if (!state.catalog || !state.draft) return;
  const f = $('paramFilter').value.trim().toUpperCase();
  const mine = (p) => p.owner && p.owner.lane === state.lane && p.available && p.can.write && (!f || (p.label || '').toUpperCase().includes(f) || p.id.toUpperCase().includes(f));
  if (state.tab === 'steps') return renderSteps(el);
  const rows = state.catalog.parameters.filter((p) => mine(p) && (state.tab === 'panel' ? p.id.startsWith('ctl:') : p.id.startsWith('cfg:') && p.can.macroLearn));
  if (!rows.length) el.append(h('div', { class: 'muted', text: 'Nothing here for this lane.' }));
  for (const p of rows.slice(0, 120)) el.append(paramRow(p));
  if (rows.length > 120) el.append(h('div', { class: 'muted', text: `${rows.length - 120} more: use the filter.` }));
  el.append(h('div', { class: 'muted', text: '● a macro can learn it' }));
}
async function renderSteps(el) {
  const lane = state.lane;
  const pat = await state.draft.getPattern(lane);
  if (lane !== state.lane || state.tab !== 'steps') return;
  const n = Math.min(pat.velocity.length, 64);
  const dark = new Map((pat.pattern.rest || []).map((r) => [r[0], r]));
  const grid = h('div', { class: 'steps' });
  for (let i = 0; i < n; i++) {
    const bar = h('div', { class: 'bar' }); const mac = h('div', { class: 'macro' });
    const show = (v, played) => { bar.style.height = Math.round(v * 100) + '%'; mac.style.height = Math.round((played === undefined ? v : played) * 100) + '%'; };
    show(pat.velocity[i], pat.played[i]);
    const cell = h('div', { class: 'step' + (dark.has(i) ? ' holds' : ''), title: `step ${i + 1} (index ${i})` }, bar, mac, h('span', { class: 'n', text: String(i + 1) }));
    let g = null;
    const at = (ev) => { const r = cell.getBoundingClientRect(); let v = 1 - (ev.clientY - r.top) / r.height; v = Math.max(0, Math.min(1, v)); return v < 0.04 ? 0 : Math.round(v * 100) / 100; };
    cell.addEventListener('pointerdown', (ev) => { cell.setPointerCapture(ev.pointerId); g = state.draft.turnStep(lane, i); const v = at(ev); show(v); g.update(v).catch((e) => showError(e, 'step')); });
    cell.addEventListener('pointermove', (ev) => { if (!g) return; const v = at(ev); show(v); g.update(v).catch((e) => showError(e, 'step')); });
    cell.addEventListener('pointerup', (ev) => { if (!g) return; const gg = g; g = null; const v = at(ev); show(v); gg.end(v).then((r) => { if (r && r.result) show(r.result.value, r.result.played); renderBadge(); }, (e) => showError(e, 'step')); });
    grid.append(cell);
  }
  el.append(h('div', { class: 'muted', text: 'Drag a step up or down. Bar: its velocity. Green line: what is played with the macros. ♪: a dark step that holds a note.' }), grid);
}

// ---------------------------------------------------------------- macros
function renderModule() {
  const el = $('faders'); el.replaceChildren();
  const m = state.module; if (!m) return;
  const learning = state.draft.info.learning ? state.draft.info.learningFader : 0;
  const bar = $('learnBar');
  bar.classList.toggle('hidden', !learning);
  if (learning) bar.textContent = `Teaching fader ${learning}. It stands at full. Move the controls and steps to where the macro should take them, then Capture. Cancel puts everything back.`;
  const km = $('keepMacros'); km.replaceChildren('Also keep as separate macros:');
  for (const f of m.faders) {
    const macro = f.slots[f.activeSlot - 1] || { ties: [], name: '' };
    const isLearning = learning === f.fader;
    let g = null;
    const slider = h('input', { type: 'range', min: 0, max: 1, step: 0.001, value: f.value, disabled: isLearning,
      oninput: (ev) => { g = g || state.draft.turnFader(f.fader); g.update(Number(ev.target.value)).catch((e) => showError(e, 'fader')); },
      onchange: (ev) => { const gg = g || state.draft.turnFader(f.fader); g = null; gg.end(Number(ev.target.value)).then(() => { renderBadge(); if (state.tab === 'steps') renderParams(); }, (e) => showError(e, 'fader')); } });
    const slots = [1, 2, 3, 4].map((s) => h('button', { class: 'small' + (s === f.activeSlot ? ' on' : ''), text: String(s) + (f.slots[s - 1] && f.slots[s - 1].ties.length ? '•' : ''), disabled: !!learning, title: 'Bring this bank slot up',
      onclick: act('slot', async () => { await state.draft.activateMacroSlot(f.fader, s); await loadModule(); }) }));
    const card = h('div', { class: 'fader' + (isLearning ? ' learning' : '') },
      h('div', { class: 'head' }, h('strong', { text: 'F' + f.fader }),
        h('input', { type: 'text', value: macro.name || '', placeholder: 'macro name', maxlength: 24, disabled: !!learning, onchange: act('name', async (ev) => { await state.draft.setMacro(f.fader, { name: ev.target.value }); await loadModule(); }) }),
        slots),
      h('div', { class: 'row' }, slider,
        isLearning
          ? [h('button', { class: 'primary small', text: 'Capture', onclick: act('capture', async () => { await state.draft.learnCapture(); await afterLearn(); }) }),
             h('button', { class: 'small', text: 'Cancel', onclick: act('cancel', async () => { await state.draft.learnCancel(); await afterLearn(); }) })]
          : [h('button', { class: 'small', text: 'Learn', disabled: !!learning, title: 'Teach a new macro (replaces what this slot has)', onclick: act('learn', async () => { await state.draft.learnBegin(f.fader, { mode: 'new' }); await afterLearn(); }) }),
             h('button', { class: 'small', text: 'Extend', disabled: !!learning || !macro.ties.length, title: 'Teach it more, keeping what it has', onclick: act('learn', async () => { await state.draft.learnBegin(f.fader, { mode: 'extend' }); await afterLearn(); }) })]));
    // The ties under the place each belongs to (a lane by number and name, a return, the master), in the rig's order,
    // as the instrument's own macro editor lists them. Each row: the section of that place if it has one, and the name.
    const order = (t) => { const n = parseInt(t.place, 10); return Number.isFinite(n) ? n : ({ 'RETURN A': 100, 'RETURN B': 101, 'MASTER': 102 })[t.place] || 103; };
    const ties = macro.ties.map((t, i) => ({ t, i })).sort((a, b) => order(a.t) - order(b.t) || a.i - b.i).map((x) => x.t);
    let place = null;
    for (const t of ties) {
      if ((t.place || '') !== place) { place = t.place || ''; card.append(h('div', { class: 'place', text: place || 'Unknown place' })); }
      card.append(h('div', { class: 'tie', title: (t.fullName || t.label || '') + '\n' + t.target },
        h('span', { class: 't' }, t.section ? h('small', { class: 'sec', text: t.section + ' · ' }) : '', t.label || t.target, ' ', h('small', { text: t.reaches === false ? '(waits)' : t.clamped ? '(clamped)' : '' })),
        h('input', { type: 'number', min: -1, max: 1, step: 0.01, value: Math.round(t.amount * 100) / 100, disabled: !!learning, onchange: act('tie', async (ev) => { await state.draft.setMacroTie(f.fader, t.target, Number(ev.target.value)); await loadModule(); }) }),
        h('span', { class: 'muted', text: t.atFull !== undefined ? '→ ' + t.atFull.toFixed(2) : '' }),
        h('button', { class: 'small', text: '×', title: 'Remove this tie', disabled: !!learning, onclick: act('tie', async () => { await state.draft.removeMacroTie(f.fader, t.target); await loadModule(); }) })));
    }
    if (!macro.ties.length && !isLearning) card.append(h('div', { class: 'muted', text: 'No macro in this slot. Press Learn.' }));
    el.append(card);
    km.append(h('label', {}, h('input', { type: 'checkbox', 'data-fader': f.fader, disabled: !macro.ties.length }), ' F' + f.fader));
  }
}
async function afterLearn() { await state.draft.refresh(); renderBadge(); await loadModule(); await loadCatalog(); }

// ---------------------------------------------------------------- stacks
function laneName(slug) { const l = state.catalog && state.catalog.lanes.find((x) => x.slug === slug); return l ? `${l.number} ${l.name}` : slug; }
function renderStack() {
  const m = state.module; if (!m || !state.catalog) return;
  const pick = $('stackPick');
  if (!pick.options.length) for (const s of m.stacks) pick.append(h('option', { value: s.position, text: `Stack ${s.stack}` }));
  pick.value = String(state.stack);
  const s = m.stacks.find((x) => x.position === state.stack) || m.stacks[0];
  $('stackKnob').value = s.value;
  const el = $('stops'); el.replaceChildren();
  s.stops.forEach((st, i) => {
    const sc = st.scope; const whole = sc.lanes.length === state.catalog.lanes.length && sc.returns && sc.bus && sc.master;
    el.append(h('div', { class: 'stopRow' }, h('strong', { text: String(i + 1) }), h('span', { text: st.name || st.snapshotUid }),
      h('span', { class: 'muted', text: (whole ? 'whole rig' : [...sc.lanes.map(laneName), sc.returns && 'returns', sc.bus && 'drum bus', sc.master && 'master'].filter(Boolean).join(', ')) + (st.takeNotes ? ' · N' : '') + (st.blendInstrument ? ' · M' : '') })));
  });
  if (!s.stops.length) el.append(h('div', { class: 'muted', text: 'No stops. Select a snapshot in the library and add it.' }));
  const ln = $('stopLanes');
  if (!ln.children.length && state.catalog) for (const l of state.catalog.lanes) ln.append(h('label', {}, h('input', { type: 'checkbox', 'data-lane': l.slug }), ` ${l.number} ${l.name}`));
}
function currentStops() {
  const s = state.module.stacks.find((x) => x.position === state.stack);
  return s.stops.map((st) => {
    const whole = st.scope.lanes.length === state.catalog.lanes.length && st.scope.returns && st.scope.bus && st.scope.master;
    return whole ? { snapshotUid: st.snapshotUid, takeNotes: st.takeNotes, blendInstrument: st.blendInstrument } : { snapshotUid: st.snapshotUid, scope: st.scope, takeNotes: st.takeNotes, blendInstrument: st.blendInstrument };
  });
}

// ---------------------------------------------------------------- wiring
function wire() {
  let qt = null;
  $('q').addEventListener('input', () => { clearTimeout(qt); qt = setTimeout(act('library', loadLibrary), 200); });
  $('open').addEventListener('click', act('open draft', async () => {
    const mc = $('moduleChoice').value;
    $('open').disabled = true;
    try { await setDraft(await state.sf.openDraft({ snapshotUid: state.selectedUid, module: mc === 'new' ? 'new' : { from: mc, as: 'copy' } })); }
    finally { renderLibrarySelection(); }
  }));
  $('play').addEventListener('click', act('play', async () => {
    const a = state.audition;
    // A device with one output pair has no cue outputs: the route has to be chosen, and choosing it is the user's.
    if (a && a.route === 'none' && !$('routeMain').checked) { showError({ code: 'AUDIO_UNAVAILABLE', message: 'This device has no cue outputs. Choose “Main outputs 1/2” to hear the draft there, then press Play.' }); return; }
    await audition({ play: true });
  }));
  $('stop').addEventListener('click', act('stop', () => audition({ play: false })));
  $('routeCue').addEventListener('change', act('route', () => audition({ route: 'cue' })));
  $('routeMain').addEventListener('change', act('route', () => audition({ route: 'main' })));
  for (const t of document.querySelectorAll('.tab')) t.addEventListener('click', () => { state.tab = t.dataset.tab; for (const o of document.querySelectorAll('.tab')) o.classList.toggle('on', o === t); renderParams(); });
  $('paramFilter').addEventListener('input', () => renderParams());
  $('stackPick').addEventListener('change', (ev) => { state.stack = Number(ev.target.value); renderStack(); });
  let sg = null;
  $('stackKnob').addEventListener('input', (ev) => { sg = sg || state.draft.turnStackKnob(state.stack); sg.update(Number(ev.target.value)).catch((e) => showError(e, 'stack')); });
  $('stackKnob').addEventListener('change', (ev) => { const g = sg || state.draft.turnStackKnob(state.stack); sg = null; g.end(Number(ev.target.value)).then(() => { renderBadge(); loadCatalog(); }, (e) => showError(e, 'stack')); });
  $('stopAdd').addEventListener('click', act('add stop', async () => {
    const lanes = [...document.querySelectorAll('#stopLanes input:checked')].map((c) => c.dataset.lane);
    const st = makeStop(state.selectedUid, { lanes: lanes.length ? lanes : undefined, takeNotes: $('stopN').checked, blendInstrument: $('stopM').checked });
    await state.draft.setStackStops(state.stack, [...currentStops(), st]);
    await loadModule();
  }));
  $('stopClear').addEventListener('click', act('clear stack', async () => { await state.draft.setStackStops(state.stack, []); await loadModule(); }));
  $('save').addEventListener('click', act('save', async () => {
    const out = $('saveResult'); out.className = 'result'; out.textContent = 'Saving…';
    state.saveId = state.saveId || requestId();      // the same id if it is pressed again after a lost answer
    try {
      const keepMacros = [...document.querySelectorAll('#keepMacros input:checked')].map((c) => Number(c.dataset.fader));
      const r = await state.draft.save({
        snapshot: $('saveSnap').checked ? { name: $('snapName').value } : undefined,
        module: $('saveMod').checked ? { name: $('modName').value } : undefined,
        keepMacros, requestId: state.saveId });
      state.saveId = null;
      out.className = 'result ok';
      out.textContent = `Saved${r.persisted ? ' and written to disk' : ' (not yet written to disk)'}.\n` + JSON.stringify(r.saved, null, 1);
      await loadLibrary(); await state.draft.refresh(); renderBadge();
    } catch (e) {
      state.saveId = null;
      out.className = 'result bad';
      out.textContent = `${e.code}: ${e.message}` + (e.body && e.body.plan ? '\n' + e.body.plan.errors.map((x) => `· ${x.code} ${x.path || ''} ${x.message}`).join('\n') : '');
    }
  }));
  // A .sf000 is the .sf000.zip bundle under the name the Finder gives to the instrument: double-click it, or drop it on the instrument.
  $('export').addEventListener('click', act('export', async () => { download(await state.draft.export({ container: 'zip' }), $('modName').value || 'draft'); }));
  $('exportLib').addEventListener('click', act('export', async () => {
    const pick = $('exportPick'); const [kind, ...rest] = pick.value.split(':'); let id = rest.join(':');
    if (kind === 'snapshot') { if (!state.selectedUid) throw new Error('Select a snapshot in the list first.'); id = state.selectedUid; }
    const label = kind === 'snapshot' ? state.selectedName : pick.options[pick.selectedIndex].text.replace(/^[^:]+: /, '');
    download(await state.sf.exportLibrary([{ kind, id }], { container: 'zip' }), label);
  }));
  $('closeDraft').addEventListener('click', act('close', async () => { await state.draft.close(); await setDraft(null); }));
  $('closeKeep').addEventListener('click', act('close', async () => { await state.draft.close({ keep: true }); await setDraft(null); }));
  $('importFile').addEventListener('change', act('plan', async (ev) => {
    const file = ev.target.files[0]; const out = $('importPlan'); $('importGo').disabled = true; state.importPending = null;
    if (!file) { out.textContent = ''; return; }
    const payload = file.name.toLowerCase().endsWith('.json') ? JSON.parse(await file.text()) : await file.arrayBuffer();
    const plan = await state.sf.plan(payload);
    const count = (list, a) => list.filter((x) => x.action === a).length;
    out.className = 'result ' + (plan.ok ? 'ok' : 'bad');
    out.textContent = plan.ok
      ? `Can be imported: ${count(plan.snapshots, 'new')} new snapshots (${count(plan.snapshots, 'reuse')} here already), ${count(plan.objects, 'new')} new things (${count(plan.objects, 'reuse')} here already), ${count(plan.assets, 'copy')} audio files.`
      : 'Cannot be imported as it is:\n' + plan.errors.map((x) => `· ${x.code} ${x.path || ''} ${x.message}`).join('\n');
    if (plan.ok) { state.importPending = payload; $('importGo').disabled = false; }
  }));
  $('importGo').addEventListener('click', act('import', async () => {
    const r = await state.sf.importBundle(state.importPending);
    $('importPlan').textContent = `Imported${r.persisted ? ' and written to disk' : ''}: ${r.installed.length} things.`;
    $('importGo').disabled = true; state.importPending = null;
    await loadLibrary();
  }));
}

function onEvent(ev) {
  if (ev.type === 'hello' || ev.type === 'resync') { if (state.draft) state.draft.refresh().then(() => { renderBadge(); loadModule(); }).catch(() => {}); return; }
  if (ev.type === 'audition') { if (state.draft && ev.draftId === state.draft.id && ev.routes) { state.audition = ev; renderAudition(); if (ev.stoppedBecause) log(ev.stoppedBecause); } return; }
  log(ev.type + (ev.op ? ' ' + ev.op : '') + (ev.phase ? ' ' + ev.phase : '') + (ev.state ? ' · ' + ev.state : '') + (ev.reason ? ' · ' + ev.reason : ''));
  if (ev.type === 'draft.state' && state.draft && ev.draftId === state.draft.id) {
    if (ev.closed) return;
    state.draft.info.state = ev.state; state.draft.info.reason = ev.reason; renderBadge();
    if (ev.state === 'ready') { loadCatalog().catch(() => {}); loadModule().catch(() => {}); }
  }
  if (ev.type === 'library.changed') loadLibrary().catch(() => {});
}

async function main() {
  wire();
  try {
    state.sf = await SF000.connect();
  } catch (e) {
    $('conn').textContent = 'not connected'; $('conn').className = 'badge bad';
    showError(e);
    $('banner').textContent = (e.code === 'UNAUTHORIZED' ? 'This page is not paired with the instrument. ' : '') + e.message;
    clearTimeout(showError.t);
    return;
  }
  $('conn').textContent = 'connected';
  $('build').textContent = `SF-000 build ${state.sf.info.build} · API v${state.sf.info.apiVersion}`;
  state.sf.events(onEvent, { onState: (s) => { $('conn').textContent = s === 'open' ? 'connected' : s === 'unauthorized' ? 'not paired' : 'reconnecting'; $('conn').className = 'badge' + (s === 'open' ? '' : ' warn'); } });
  await loadLibrary();
  const d = await state.sf.attachDraft().catch((e) => { showError(e, 'attach'); return null; });
  await setDraft(d);
}
main().catch((e) => showError(e));
