import json, sys, urllib.request, time
from playwright.sync_api import sync_playwright, expect
b = json.load(open('/tmp/serve/authoring/bridge.json'))
base = f"http://127.0.0.1:{b['port']}"
op = urllib.request.build_opener(urllib.request.ProxyHandler({}))
def post(path, body, tok=None):
    h = {'Content-Type': 'application/json'}
    if tok: h['Authorization'] = 'Bearer ' + tok
    return json.loads(op.open(urllib.request.Request(base + path, data=json.dumps(body).encode(), headers=h, method='POST'), timeout=20).read())
tok = post('/api/v1/pair', {'secret': b['nativeSecret']})['token']
url = post('/api/v1/launch', {}, tok)['url']
errors, failed = [], []
def check(ok, what):
    print(('ok  ' if ok else 'FAIL') + ': ' + what); 
    if not ok: failed.append(what)
with sync_playwright() as p:
    br = p.chromium.launch(executable_path='/usr/bin/google-chrome', headless=True, args=['--no-sandbox', '--no-proxy-server'])
    pg = br.new_page(viewport={'width': 1500, 'height': 1100})
    pg.on('console', lambda m: errors.append(m.text) if m.type == 'error' else None)
    pg.on('pageerror', lambda e: errors.append(str(e)))
    pg.on('response', lambda r: errors.append('HTTP %d %s' % (r.status, r.url)) if r.status >= 400 and 'favicon' not in r.url else None)
    external = []
    pg.on('request', lambda r: external.append(r.url) if not r.url.startswith(base) and not r.url.startswith('blob:') else None)
    pg.goto(url)
    expect(pg.locator('#conn')).to_have_text('connected', timeout=15000)
    check('#k=' not in pg.url and pg.url.rstrip('/') == base, 'the secret is gone from the address bar (' + pg.url + ')')
    pg.wait_for_selector('#snapshots .item')
    pg.locator('#snapshots .item', has_text='SERVE ONE').click()
    pg.click('#open')
    expect(pg.locator('#draftBadge')).to_contain_text('ready', timeout=40000)
    check(True, 'a draft opened from the page: ' + pg.inner_text('#draftBadge'))
    pg.wait_for_selector('#params .param')
    check(pg.locator('#lanes button').count() == 11 and pg.locator('#faders .fader').count() == 4, 'eleven lanes and four faders are drawn')
    pg.check('#routeMain')
    pg.wait_for_timeout(400)
    pg.click('#play')
    expect(pg.locator('#auditionSays')).to_contain_text('Playing on outputs 1/2', timeout=10000)
    check(True, 'playing, audible on the main pair: ' + pg.inner_text('#auditionSays'))
    # the bass lane, its FILTER
    pg.locator('#lanes button', has_text='BASS').click()
    pg.wait_for_timeout(900)
    pg.fill('#paramFilter', 'FILTER'); pg.wait_for_timeout(200)
    def slide(sel, v):
        loc = pg.locator(sel); bb = loc.bounding_box()
        loc.click(position={'x': max(2, min(bb['width'] - 2, bb['width'] * v)), 'y': bb['height'] / 2})
    row = "#params .param:has(.name:text-is('FILTER')) input[type=range]"
    rowsel = "#params .param >> nth=0 >> input[type=range]"
    slide(rowsel, 0.3); pg.wait_for_timeout(500)
    val0 = pg.inner_text("#params .param >> nth=0 >> .val")
    check('rev 1' in pg.inner_text('#draftBadge') or 'rev' in pg.inner_text('#draftBadge'), 'a slider moved a parameter: ' + val0 + ' / ' + pg.inner_text('#draftBadge'))
    # Learn on F1
    pg.locator('#faders .fader >> nth=0').get_by_text('Learn', exact=True).click()
    pg.wait_for_selector('#faders .fader.learning', timeout=10000)
    check(not pg.is_hidden('#learnBar'), 'Learn began: ' + pg.inner_text('#learnBar')[:60])
    pg.fill('#paramFilter', 'FILTER'); pg.wait_for_timeout(300)
    slide("#params .param >> nth=0 >> input[type=range]", 0.8); pg.wait_for_timeout(500)
    # a step: drag step 7 of the closed hat up
    pg.locator('#lanes button', has_text='CLOSED HAT').click()
    pg.wait_for_timeout(900)
    pg.locator('.tab', has_text='Step velocity').click()
    pg.wait_for_selector('#params .step')
    pg.wait_for_timeout(600)
    box = pg.locator('#params .step >> nth=4').bounding_box()
    pg.mouse.move(box['x'] + box['width'] / 2, box['y'] + box['height'] * 0.9); pg.mouse.down(); pg.mouse.move(box['x'] + box['width'] / 2, box['y'] + box['height'] * 0.2, steps=5); pg.mouse.up()
    pg.wait_for_timeout(600)
    pg.locator('#faders .fader.learning').get_by_text('Capture', exact=True).click()
    expect(pg.locator('#faders .fader >> nth=0 >> .tie')).to_have_count(2, timeout=10000)
    ties = pg.locator('#faders .fader >> nth=0 >> .tie').all_inner_texts()
    check(len(ties) == 2, 'Capture: the macro has its ties: ' + ' | '.join(t.replace('\n', ' ') for t in ties))
    places = pg.locator('#faders .fader >> nth=0 >> .place').all_inner_texts()
    check(places == ['3 CLOSED HAT', '7 BASS'] and 'FILTER' in ties[1] and 'STEP' in ties[0], 'each tie stands under the lane it belongs to, in the rig\'s order, by its parameter name: ' + ' / '.join(places))
    slide('#faders .fader >> nth=0 >> input[type=range]', 0.0); pg.wait_for_timeout(300)
    slide('#faders .fader >> nth=0 >> input[type=range]', 1.0); pg.wait_for_timeout(300)
    # a stack stop from the other snapshot, scoped to the closed hat with N
    pg.locator('#snapshots .item', has_text='SERVE TWO').click()
    pg.check("#stopLanes input[data-lane='closed_hat']"); pg.check('#stopN')
    pg.click('#stopAdd')
    expect(pg.locator('#stops .stopRow')).to_have_count(1, timeout=10000)
    check('3 CLOSED HAT' in pg.inner_text('#stops') and 'N' in pg.inner_text('#stops'), 'a stack stop added by lane name: ' + pg.inner_text('#stops').replace('\n', ' '))
    pg.fill('#modName', 'PAGE MODULE'); pg.fill('#snapName', 'PAGE SOUND')
    pg.check("#keepMacros input[data-fader='1']")
    pg.click('#save')
    expect(pg.locator('#saveResult')).to_have_class(__import__('re').compile('ok|bad'), timeout=30000)
    res = pg.inner_text('#saveResult')
    check('written to disk' in res and 'moduleId' in res and 'macroIds' in res, 'Save: ' + res.replace('\n', ' ')[:200])
    pg.fill('#q', 'PAGE'); pg.wait_for_timeout(800)
    check(pg.locator('#snapshots .item', has_text='PAGE SOUND').count() == 1, 'the new snapshot is in the library list')
    # reload: stays paired (this tab), and the draft is attached again
    pg.reload()
    expect(pg.locator('#conn')).to_have_text('connected', timeout=15000)
    expect(pg.locator('#draftBadge')).to_contain_text('ready', timeout=20000)
    try:
        expect(pg.locator('#faders .fader >> nth=0 >> .tie')).to_have_count(2, timeout=10000); again = True
    except AssertionError: again = False
    check(again, 'after a reload the page is still let in and has the draft again, with its macro')
    with pg.expect_download(timeout=20000) as dl:
        pg.click('#export')
    path = dl.value.path()
    check(open(path, 'rb').read(2) == b'PK' and dl.value.suggested_filename.endswith('.sf000'), 'Export: the draft is downloaded as a .sf000 (' + dl.value.suggested_filename + ')')
    # the library's own things out as files, and one of them back in through the page
    pg.select_option('#exportPick', label='Module: PAGE MODULE')
    with pg.expect_download(timeout=20000) as dl2:
        pg.click('#exportLib')
    lib_path = '/tmp/pw/' + dl2.value.suggested_filename
    dl2.value.save_as(lib_path)
    check(open(lib_path, 'rb').read(2) == b'PK' and dl2.value.suggested_filename == 'page-module.sf000', 'a module of the library exported as a file (' + dl2.value.suggested_filename + ')')
    pg.set_input_files('#importFile', lib_path)
    expect(pg.locator('#importPlan')).to_contain_text('Can be imported', timeout=15000)
    check('here already' in pg.inner_text('#importPlan'), 'that file given back to the page: ' + pg.inner_text('#importPlan')[:120])
    pg.screenshot(path='/tmp/pw/reference.png', full_page=False)
    pg.click('#closeDraft')
    expect(pg.locator('#draftBadge')).to_have_text('no draft', timeout=10000)
    check(True, 'the draft closed')
    check(not external, 'nothing was asked of anywhere but the instrument (' + str(external[:2]) + ')')
    check(not errors, 'no error in the page: ' + ' || '.join(errors[:4]))
    br.close()
print('PAGE CHECKS ' + ('PASSED' if not failed else 'FAILED'))
sys.exit(1 if failed else 0)
