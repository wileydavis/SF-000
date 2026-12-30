// SF-000 authoring SDK for JavaScript. Bridge API v1.
//
// A plain ES module with no dependencies. It runs in a browser page served by
// the instrument (same origin) and in Node 18+ (pass baseUrl and a secret).
// Protocol: docs/authoring/PROTOCOL.md. Types: sf000.d.ts.

export const API_VERSION = 1;

/** An error answered by the bridge: { code, message, path?, details?, recoverable }. */
export class SF000Error extends Error {
  constructor(error, status) {
    super((error && error.message) || 'SF-000 request failed');
    this.name = 'SF000Error';
    this.code = (error && error.code) || 'UNKNOWN';
    this.path = error && error.path;
    this.details = error && error.details;
    this.recoverable = !error || error.recoverable !== false;
    this.status = status || 0;
    this.body = null;
  }
}

const hasSession = () => { try { return typeof sessionStorage !== 'undefined' && !!sessionStorage; } catch { return false; } };
const keep = (k, v) => { if (hasSession()) { try { v == null ? sessionStorage.removeItem(k) : sessionStorage.setItem(k, v); } catch { /* private mode */ } } };
const kept = (k) => { if (!hasSession()) return null; try { return sessionStorage.getItem(k); } catch { return null; } };

/** A scope by name. lanes: lane slugs. Leave everything out for the whole rig. */
export function scope(lanes, { returns = false, bus = false, master = false } = {}) {
  return { lanes: [...(lanes || [])], returns, bus, master };
}

/** A stack stop. */
export function stop(snapshotUid, { lanes, returns, bus, master, takeNotes = false, blendInstrument = false } = {}) {
  const s = { snapshotUid, takeNotes, blendInstrument };
  if (lanes || returns || bus || master) s.scope = scope(lanes, { returns, bus, master });
  return s;
}

/** A new request id, for operations that are safe to retry (save, import). */
export function requestId() {
  const a = new Uint8Array(12);
  (globalThis.crypto || {}).getRandomValues ? globalThis.crypto.getRandomValues(a) : a.forEach((_, i) => { a[i] = Math.floor(Math.random() * 256); });
  return 'req-' + Array.from(a, (b) => b.toString(16).padStart(2, '0')).join('');
}

export class SF000 {
  constructor(baseUrl, token, info) {
    this.baseUrl = baseUrl.replace(/\/$/, '');
    this.token = token;
    this.info = info || {};
    this.serverEpoch = this.info.serverEpoch;
  }

  /**
   * Connect. In a page opened from the instrument, call with no arguments:
   * the one-use secret is taken from the URL fragment (#k=…), exchanged for a
   * session token and removed from the address bar. The token is kept for
   * this tab only (sessionStorage), so a reload stays connected.
   * In Node or another program, pass { baseUrl, secret }.
   */
  static async connect({ baseUrl, secret, fetch: f } = {}) {
    const base = (baseUrl || (typeof location !== 'undefined' ? location.origin : '')).replace(/\/$/, '');
    if (!base) throw new SF000Error({ code: 'INVALID_TARGET', message: 'connect() needs a baseUrl outside a browser.' });
    const doFetch = f || globalThis.fetch.bind(globalThis);
    const info = await (await doFetch(base + '/api/v1/info')).json();
    if (info.apiVersion !== API_VERSION) throw new SF000Error({ code: 'UNSUPPORTED_VERSION', message: `This SDK speaks API ${API_VERSION}; the instrument speaks ${info.apiVersion}.`, recoverable: false });
    const tokenKey = 'sf000.token.' + base;
    let fromHash = null;
    if (!secret && typeof location !== 'undefined' && location.hash) {
      const m = /[#&]k=([0-9a-f]+)/.exec(location.hash);
      if (m) {
        fromHash = m[1];
        // Remove the secret from the address bar and the history entry at once.
        try { history.replaceState(null, '', location.pathname + location.search); } catch { /* not a page */ }
      }
    }
    let token = null;
    const use = secret || fromHash;
    if (use) {
      const r = await doFetch(base + '/api/v1/pair', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ secret: use }) });
      const j = await r.json();
      if (!r.ok || !j.ok) throw new SF000Error(j.error, r.status);
      token = j.token;
      keep(tokenKey, JSON.stringify({ token, serverEpoch: j.serverEpoch }));
    } else {
      const was = kept(tokenKey);
      if (was) { try { const k = JSON.parse(was); if (k.serverEpoch === info.serverEpoch) token = k.token; } catch { /* stale */ } }
      if (!token) { keep(tokenKey, null); throw new SF000Error({ code: 'UNAUTHORIZED', message: 'Not paired. Open this tool from the instrument (SETUP, TOOLS) so it is given a launch secret.' }, 401); }
    }
    const sf = new SF000(base, token, info);
    sf._fetch = doFetch;
    sf._tokenKey = tokenKey;
    return sf;
  }

  /** Low-level call. Resolves with the parsed JSON body; rejects with SF000Error. */
  async request(method, path, body, { lease, raw = false, query } = {}) {
    const headers = { Authorization: 'Bearer ' + this.token };
    if (lease) headers['X-SF-Lease'] = lease;
    let payload;
    const isBinary = body && (body instanceof ArrayBuffer || ArrayBuffer.isView(body) || (typeof Blob !== 'undefined' && body instanceof Blob));
    if (isBinary) { headers['Content-Type'] = 'application/zip'; payload = body; }
    else if (body !== undefined) { headers['Content-Type'] = 'application/json'; payload = JSON.stringify(body); }
    let url = this.baseUrl + '/api/v1/' + path;
    if (query) {
      const q = Object.entries(query).filter(([, v]) => v !== undefined && v !== null && v !== '').map(([k, v]) => encodeURIComponent(k) + '=' + encodeURIComponent(v)).join('&');
      if (q) url += '?' + q;
    }
    const r = await (this._fetch || fetch)(url, { method, headers, body: payload });
    if (r.status === 401) keep(this._tokenKey, null);
    if (raw && r.ok && !(r.headers.get('content-type') || '').startsWith('application/json')) return r.arrayBuffer();
    let j;
    try { j = await r.json(); } catch { throw new SF000Error({ code: 'UNKNOWN', message: 'The instrument answered with something that is not JSON (HTTP ' + r.status + ').' }, r.status); }
    if (!r.ok || j.ok === false) {
      const first = j.error || (Array.isArray(j.errors) && j.errors[0]) || { code: 'UNKNOWN', message: 'HTTP ' + r.status };
      const e = new SF000Error(first, r.status);
      e.body = j;
      throw e;
    }
    return j;
  }

  async capabilities() { return (await this.request('GET', 'capabilities')).result; }
  /** The catalog of the rig as it stands. filter: { lane, domain, learnable, values }. */
  async catalog(filter = {}) {
    return (await this.request('GET', 'catalog', undefined, { query: { lane: filter.lane, domain: filter.domain, learnable: filter.learnable ? 1 : undefined, values: filter.values === false ? 0 : undefined } })).result;
  }
  /** What the library holds. { q, offset, limit } filter and page the snapshots. */
  async library({ q, offset, limit } = {}) { return (await this.request('GET', 'library', undefined, { query: { q, offset, limit } })).result; }

  /** Export from the library. roots: [{ kind, id }]. container 'json' returns the bundle object; 'zip' returns an ArrayBuffer. */
  async exportLibrary(roots, { container = 'json' } = {}) {
    const r = await this.request('POST', 'library/export', { roots, container }, { raw: container === 'zip' });
    return container === 'zip' ? r : r.result;
  }
  /** What importing would do, without doing it. bundle: an exchange object, or zip bytes. */
  async plan(bundle, options = {}) {
    const bin = bundle instanceof ArrayBuffer || ArrayBuffer.isView(bundle) || (typeof Blob !== 'undefined' && bundle instanceof Blob);
    return bin ? this.request('POST', 'library/plan', bundle, { query: { onConflict: options.onConflict } })
               : this.request('POST', 'library/plan', { bundle, options });
  }
  /** Import, all or nothing. Safe to retry with the same id. Rejects with the first error; err.body is the whole plan. */
  async importBundle(bundle, options = {}, id = requestId()) {
    const bin = bundle instanceof ArrayBuffer || ArrayBuffer.isView(bundle) || (typeof Blob !== 'undefined' && bundle instanceof Blob);
    return bin ? this.request('POST', 'library/import', bundle, { query: { onConflict: options.onConflict, requestId: id } })
               : this.request('POST', 'library/import', { bundle, options, requestId: id });
  }
  /** The stored result of a save or import, by its request id (404 → it was not done). */
  async operation(id) { return this.request('GET', 'operations/' + encodeURIComponent(id)); }

  /** { active, recoverable } */
  async drafts() { return (await this.request('GET', 'drafts')).result; }

  /**
   * Open a draft on a snapshot.
   * module: 'new' | { from: '@chassis' | moduleId, as: 'copy' | 'same', name }.
   */
  async openDraft({ snapshotUid, module = 'new' }) {
    const r = await this.request('POST', 'drafts', { source: { snapshotUid }, module });
    return this._draft(r.result);
  }
  async recoverDraft(id) { return this._draft((await this.request('POST', 'drafts', { recover: id })).result); }
  /** Re-attach to the open draft after a reload (uses the lease kept for this tab), or take it over if its owner is gone. */
  async attachDraft() {
    const { active } = await this.drafts();
    if (!active) return null;
    const lease = kept('sf000.lease.' + active.id);
    if (lease) { const d = new Draft(this, active, lease); try { await d.refresh(); await d.command('status'); return d; } catch (e) { if (e.code !== 'LEASE_EXPIRED') throw e; } }
    return this._draft((await this.request('POST', 'drafts/' + active.id + '/takeover', {})).result);
  }
  _draft(info) { keep('sf000.lease.' + info.id, info.lease); return new Draft(this, info, info.lease); }

  /**
   * Listen to events. onEvent receives each event object ({ type, seq, … }).
   * There is no replay: after 'hello' or 'resync', read the state you care
   * about again. Returns { close() }. Reconnects until closed.
   */
  events(onEvent, { onState } = {}) {
    let closed = false; let controller = null;
    const run = async () => {
      while (!closed) {
        try {
          controller = new AbortController();
          const r = await (this._fetch || fetch)(this.baseUrl + '/api/v1/events', { headers: { Authorization: 'Bearer ' + this.token }, signal: controller.signal });
          if (!r.ok) { if (r.status === 401) { closed = true; onState && onState('unauthorized'); return; } throw new Error('HTTP ' + r.status); }
          onState && onState('open');
          const reader = r.body.getReader(); const dec = new TextDecoder(); let buf = '';
          for (;;) {
            const { value, done } = await reader.read();
            if (done) break;
            buf += dec.decode(value, { stream: true });
            let nl;
            while ((nl = buf.indexOf('\n')) >= 0) {
              const line = buf.slice(0, nl); buf = buf.slice(nl + 1);
              if (!line.trim()) continue;
              let ev; try { ev = JSON.parse(line); } catch { continue; }
              if (ev.type !== 'ping') { try { onEvent(ev); } catch (e) { console.error(e); } }
            }
          }
        } catch (e) { if (closed) return; }
        onState && onState('closed');
        if (!closed) await new Promise((res) => setTimeout(res, 1000));
      }
    };
    run();
    return { close() { closed = true; if (controller) controller.abort(); } };
  }
}

/** One thing being turned (a slider drag). Sends the newest value; never queues more than one. */
class Gesture {
  constructor(draft, op, args) { this.draft = draft; this.op = op; this.args = args; this.id = 'g' + Math.random().toString(36).slice(2, 10); this.seq = 0; this.busy = false; this.next = null; this.last = null; }
  /** Set the newest value. Resolves when that value (or a newer one) has been applied. */
  update(value) { return this._send(value, false); }
  /** The final value. Resolves when it has been applied. */
  async end(value) { const r = await this._send(value, true); while (this.busy) await this._idle; return r || this.last; }
  _send(value, end) {
    this.next = { value, end };
    if (!this.busy) this._idle = this._pump();
    return this._idle;
  }
  async _pump() {
    this.busy = true;
    try {
      while (this.next) {
        const { value, end } = this.next; this.next = null;
        const args = { ...this.args, ...(typeof value === 'object' && value !== null ? value : { value }) };
        this.last = await this.draft.command(this.op, args, { gesture: { id: this.id, seq: ++this.seq, end } });
      }
    } finally { this.busy = false; }
    return this.last;
  }
}

export class Draft {
  constructor(sf, info, lease) { this.sf = sf; this.id = info.id; this.lease = lease; this.info = info; this.rev = info.rev || 0; }
  _call(method, what, body, extra) { return this.sf.request(method, 'drafts/' + this.id + (what ? '/' + what : ''), body, { lease: this.lease, ...(extra || {}) }); }
  async refresh() { this.info = (await this._call('GET', '')).result; this.rev = this.info.rev; return this.info; }

  /** One operation. Resolves with { ok, changed, result, rev, rigRev, heardRev }. */
  async command(op, args = {}, { gesture, expectedRevision } = {}) {
    const body = { op, args };
    if (gesture) body.gesture = gesture;
    if (expectedRevision !== undefined) body.expectedRevision = expectedRevision;
    const r = await this._call('POST', 'commands', body);
    if (typeof r.rev === 'number') this.rev = r.rev;
    return r;
  }
  /** Several operations, all or none (outside Learn). list: [{ op, args }]. */
  async batch(list) { const r = await this._call('POST', 'commands', { batch: list }); if (typeof r.rev === 'number') this.rev = r.rev; return r; }

  // ---- reading
  async catalog(filter = {}) { return (await this._call('GET', 'catalog', undefined, { query: { lane: filter.lane, domain: filter.domain, learnable: filter.learnable ? 1 : undefined, values: filter.values === false ? 0 : undefined } })).result; }
  async getParameter(target) { return (await this.command('getParameter', { target })).result; }
  async getPattern(lane) { return (await this.command('getPattern', { lane })).result; }
  async getMacro(fader, slot) { return (await this.command('getMacro', slot ? { fader, slot } : { fader })).result; }
  async getModule() { return (await this.command('getModule')).result; }
  async getSnapshots() { return (await this.command('getSnapshots')).result; }

  // ---- values
  /** value: 0..1, or { choice: 'NAME' | index } for a list. binding: the catalog's, to be refused if the context changed. */
  setParameter(target, value, { binding, outsideLearn } = {}) {
    const a = { target, ...(typeof value === 'object' && value !== null ? value : { value }) };
    if (binding) a.binding = binding;
    if (outsideLearn) a.outsideLearn = true;
    return this.command('setParameter', a);
  }
  /** step counts from 0. */
  setStepVelocity(lane, step, value) { return this.command('setStepVelocity', { lane, step, value }); }
  setPattern(lane, pattern) { return this.command('setPattern', { lane, pattern }); }
  /** A drag on a parameter: const g = draft.turn(target, { binding }); g.update(v) …; await g.end(v). */
  turn(target, { binding } = {}) { return new Gesture(this, 'setParameter', binding ? { target, binding } : { target }); }
  turnStep(lane, step) { return new Gesture(this, 'setStepVelocity', { lane, step }); }
  turnFader(fader) { return new Gesture(this, 'setFader', { fader }); }
  turnStackKnob(position) { return new Gesture(this, 'setStackKnob', { position }); }
  setFader(fader, value) { return this.command('setFader', { fader, value }); }
  setStackKnob(position, value) { return this.command('setStackKnob', { position, value }); }

  // ---- Learn
  /** mode 'new' starts the macro empty; 'extend' keeps and adds to what it has. slot 1..4 chooses the bank slot. */
  learnBegin(fader, { slot, mode = 'new' } = {}) { return this.command('learnBegin', slot ? { fader, slot, mode } : { fader, mode }); }
  /** Keep what was shown as the macro. The fader can then be swept. Nothing is saved to the library. */
  learnCapture() { return this.command('learnCapture'); }
  /** Put everything back as it was before learnBegin. */
  learnCancel() { return this.command('learnCancel'); }

  // ---- macros
  activateMacroSlot(fader, slot) { return this.command('activateMacroSlot', { fader, slot }); }
  setMacro(fader, { name, depth } = {}) { const a = { fader }; if (name !== undefined) a.name = name; if (depth !== undefined) a.depth = depth; return this.command('setMacro', a); }
  setMacroTie(fader, target, amount, shape) { return this.command('setMacroTie', shape === undefined ? { fader, target, amount } : { fader, target, amount, shape }); }
  removeMacroTie(fader, target) { return this.command('removeMacroTie', { fader, target }); }
  clearMacro(fader) { return this.command('clearMacro', { fader }); }

  // ---- stacks
  /** Bring snapshots of the library into the draft so stack stops can use them. */
  addSnapshots(uids) { return this._call('POST', 'snapshots', { uids }); }
  /** stops: [stop(uid, { lanes, takeNotes, blendInstrument })]. Adds the snapshots they name first. */
  async setStackStops(position, stops, { name } = {}) {
    const have = new Set((await this.getSnapshots()).map((s) => s.uid));
    const need = [...new Set(stops.map((s) => s.snapshotUid))].filter((u) => !have.has(u));
    if (need.length) await this.addSnapshots(need);
    const a = { position, stops }; if (name !== undefined) a.name = name;
    return this.command('setStackStops', a);
  }

  // ---- sound
  /** { play, route: 'cue' | 'main' | 'none', restart } → the audition state. */
  async audition(change = {}) { return (await this._call('POST', 'audition', change)).result; }
  play(route) { return this.audition(route ? { play: true, route } : { play: true }); }
  stop() { return this.audition({ play: false }); }

  // ---- checkpoints, capture
  checkpoint(name) { return this.command('checkpoint', { name }); }
  restore(name) { return this.command('restore', { name }); }
  capture(name) { return this.command('capture', name ? { name } : {}); }
  recall(snapshotUid, opts = {}) { return this.command('recall', { snapshotUid, ...opts }); }

  // ---- into the library, out as a file
  /**
   * Save into the library, all or nothing. Safe to retry with the same requestId.
   * { snapshot: { name } | true, module: { name } | true, keepMacros: [fader, …],
   *   performance: { id?, name, context? } }
   * Rejects with the first error; err.body.plan is the whole plan.
   */
  save({ snapshot, module, keepMacros, performance, requestId: id = requestId() } = {}) {
    const body = { requestId: id };
    if (snapshot) body.snapshot = snapshot;
    if (module) body.module = module;
    if (keepMacros && keepMacros.length) body.keepMacros = keepMacros;
    if (performance) body.performance = performance;
    return this._call('POST', 'save', body);
  }
  /** The draft as an exchange file, without saving. container 'zip' → ArrayBuffer. */
  async export({ roots, container = 'json' } = {}) {
    const r = await this._call('POST', 'export', roots ? { roots, container } : { container }, { raw: container === 'zip' });
    return container === 'zip' ? r : r.result;
  }
  /** Close. keep: true leaves it recoverable. */
  async close({ keep: k = false } = {}) { const r = await this._call('DELETE', '', undefined, { query: { keep: k ? 1 : undefined } }); keep('sf000.lease.' + this.id, null); return r; }
}
