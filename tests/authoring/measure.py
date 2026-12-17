import http.client, json, time, statistics, sys
b = json.load(open('/tmp/serve/authoring/bridge.json'))
c = http.client.HTTPConnection('127.0.0.1', b['port'], timeout=60)
def call(method, path, body=None, tok=None, lease=None):
    h = {}
    if body is not None: h['Content-Type'] = 'application/json'
    if tok: h['Authorization'] = 'Bearer ' + tok
    if lease: h['X-SF-Lease'] = lease
    t0 = time.perf_counter()
    c.request(method, '/api/v1/' + path, body=json.dumps(body) if body is not None else None, headers=h)
    r = c.getresponse(); data = r.read()
    return json.loads(data), (time.perf_counter() - t0) * 1000.0, len(data)
tok = call('POST', 'pair', {'secret': b['nativeSecret']})[0]['token']
lib, t_lib, n_lib = call('GET', 'library', tok=tok)
cat, t_cat, n_cat = call('GET', 'catalog', tok=tok)
uid = [s for s in lib['result']['snapshots'] if s['name'] == 'SERVE ONE'][0]['uid']
d, t_open, _ = call('POST', 'drafts', {'source': {'snapshotUid': uid}, 'module': 'new'}, tok)
did, lease = d['result']['id'], d['result']['lease']
call('POST', f'drafts/{did}/audition', {'play': True, 'route': 'main'}, tok, lease)
time.sleep(1.5)
def q(v, p): v = sorted(v); return v[min(len(v) - 1, int(len(v) * p))]
sets, gets, lag = [], [], []
for i in range(200):
    r, t, _ = call('POST', f'drafts/{did}/commands', {'op': 'setParameter', 'args': {'target': 'ctl:bass.sy_cutoff', 'value': 0.2 + 0.6 * (i % 50) / 50}, 'gesture': {'id': 'm', 'seq': i + 1}}, tok, lease)
    sets.append(t)
    # how long until the rig's sound has it
    t0 = time.perf_counter(); want = r['rigRev']
    for _ in range(200):
        s, _, _ = call('POST', f'drafts/{did}/commands', {'op': 'status', 'args': {}}, tok, lease)
        if s['result']['heardRev'] >= want: break
    lag.append((time.perf_counter() - t0) * 1000.0)
for i in range(100):
    gets.append(call('POST', f'drafts/{did}/commands', {'op': 'getParameter', 'args': {'target': 'ctl:bass.sy_cutoff'}}, tok, lease)[1])
dc, t_dcat, n_dcat = call('GET', f'drafts/{did}/catalog', tok=tok, lease=lease)
dl, t_dlane, n_dlane = call('GET', f'drafts/{did}/catalog?lane=bass', tok=tok, lease=lease)
call('POST', f'drafts/{did}/commands', {'op': 'learnBegin', 'args': {'fader': 1}}, tok, lease)
call('POST', f'drafts/{did}/commands', {'op': 'setParameter', 'args': {'target': 'ctl:bass.filter', 'value': 0.8}}, tok, lease)
_, t_cap, _ = call('POST', f'drafts/{did}/commands', {'op': 'learnCapture', 'args': {}}, tok, lease)
_, t_lb, _ = call('POST', f'drafts/{did}/commands', {'op': 'learnBegin', 'args': {'fader': 2}}, tok, lease)
_, t_lc, _ = call('POST', f'drafts/{did}/commands', {'op': 'learnCancel', 'args': {}}, tok, lease)
sv, t_save, _ = call('POST', f'drafts/{did}/save', {'snapshot': {'name': 'MEASURED'}, 'module': {'name': 'MEASURED'}, 'performance': {'name': 'MEASURED SET', 'context': {'bpm': 132}}}, tok, lease)
au, _, _ = call('GET', f'drafts/{did}/audition', tok=tok)
call('DELETE', f'drafts/{did}', tok=tok, lease=lease)
out = {
  'library': {'ms': round(t_lib, 1), 'bytes': n_lib}, 'catalog (main rig, with values)': {'ms': round(t_cat, 1), 'bytes': n_cat, 'parameters': len(cat['result']['parameters'])},
  'catalog (draft rig)': {'ms': round(t_dcat, 1), 'bytes': n_dcat},
  'catalog (draft rig, one lane)': {'ms': round(t_dlane, 1), 'bytes': n_dlane, 'parameters': len(dl['result']['parameters'])},
  'open draft (rig already running)': {'ms': round(t_open, 1), 'rigMs': au['result'].get('openMs')},
  'setParameter over HTTP (200, keep-alive)': {'median': round(statistics.median(sets), 2), 'p95': round(q(sets, 0.95), 2), 'max': round(max(sets), 2)},
  'getParameter over HTTP (100)': {'median': round(statistics.median(gets), 2), 'p95': round(q(gets, 0.95), 2)},
  'until the rig has rendered a block with the change (polled)': {'median': round(statistics.median(lag), 2), 'p95': round(q(lag, 0.95), 2)},
  'rig answer time, app side': au['result'].get('answerMs'),
  'learnBegin (with checkpoint)': round(t_lb, 1), 'learnCapture': round(t_cap, 1), 'learnCancel (with restore)': round(t_lc, 1),
  'save (snapshot + module, to disk)': {'ms': round(t_save, 1), 'persisted': sv.get('persisted'), 'saved': sv.get('saved')},
  'rig load': au['result'].get('load'), 'gaps': au['result'].get('gaps'),
}
print(json.dumps(out, indent=1))
