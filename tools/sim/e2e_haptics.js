// remap.html: v10 haptics set in the editor - a binding's when / where / long and double press levels, a
// mode's haptics and where (stick 8-way, flick step), trigger, D-pad and gyro haptics - saved to the
// virtual controller, read back byte for byte where they belong, and felt (haptic events) when played
// (sim_server.py must run)
const { chromium } = require('/opt/npm-tools/node_modules/playwright');
const SRV = 'http://127.0.0.1:8765';
const post = (p, b) => fetch(SRV + p, { method: 'POST', body: typeof b === 'string' ? b : JSON.stringify(b) }).then(r => r.json());
const get = p => fetch(SRV + p).then(r => r.json());
const sleep = ms => new Promise(r => setTimeout(r, ms));
const results = [];
const check = (name, ok, info = '') => { results.push(ok); console.log((ok ? 'PASS ' : 'FAIL ') + name + (info ? ' — ' + info : '')); };
const haps = async () => (await get('/events')).filter(e => e.split(' ')[1] === 'H').map(e => e.split(' ').slice(2).map(Number));
(async () => {
  const br = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox'] });
  const pg = await br.newPage({ viewport: { width: 1300, height: 1000 } });
  const errs = []; pg.on('pageerror', e => errs.push(e.message)); pg.on('console', m => { if (m.type() === 'error') errs.push(m.text()); });
  pg.on('dialog', d => d.accept());
  await pg.addInitScript({ path: __dirname + '/webhid_shim.js' });
  await pg.goto('file://' + __dirname + '/../../web/remap.html');
  await pg.click('#connect');
  await pg.waitForFunction(() => /loaded/.test(document.querySelector('#pstatus').textContent), null, { timeout: 30000 });

  // ---- A: key a, click, when let go, on the grips; long press z with "strong"
  await pg.click('#v_map [data-s="0"]');
  await pg.selectOption('#dlg [data-gi="0:0"]', String(0x04));
  check('when / where appear only once the binding has haptics', !(await pg.$('#bhwhen')) && !(await pg.$('#bhwhere')));
  await pg.selectOption('#bhap', '2');
  await pg.selectOption('#bhwhen', '1');
  await pg.selectOption('#bhwhere', '4');
  await pg.check('#dlg [data-bit="1"]');
  await pg.selectOption('#dlg [data-gi="1:0"]', String(0x1D));
  await pg.selectOption('#bhhold', '4');
  check('no double press level without a double press', !(await pg.$('#bhdbl')));
  const [fl, hx] = await pg.evaluate(() => [prof[cur][BT + 5], prof[cur][HAPX]]);
  check('when / where in the timing flags, long press level in hapx', fl === (1 << 2 | 4 << 4) && hx === 4, fl + ' ' + hx);
  await pg.click('#bcopy'); await pg.click('#dlgDone');
  // paste onto B: the long press level comes along
  await pg.click('#v_map [data-s="1"]'); await pg.click('#bpaste');
  check('copy / paste takes the haptics along', await pg.evaluate(() => prof[cur][HAPX + 1] === 4 && prof[cur][BT + 6 + 5] === (1 << 2 | 4 << 4)));
  await pg.click('#dlgClear');
  check('clear takes the long press level away too', await pg.evaluate(() => prof[cur][HAPX + 1] === 0));
  await pg.click('#dlgDone');

  // ---- left stick 8-way with click haptics on the grip; right stick flick every 45 degrees
  await pg.click('#v_map [data-s="ls"]'); await pg.selectOption('#amode', '2');
  await pg.selectOption('#ahap', '2'); await pg.selectOption('#ahapw', '2');
  check('stick 8-way: haptics with where', await pg.evaluate(() => prof[cur][256 + 8] === (2 | 2 << 2)));
  await pg.click('#dlgDone');
  await pg.click('#v_map [data-s="rs"]'); await pg.selectOption('#amode', '7');
  await pg.selectOption('#ahap', '1');
  await pg.fill('#aflk_n', '45'); await pg.dispatchEvent('#aflk_n', 'change');
  check('flick: haptics every 45 degrees in the anx flags', await pg.evaluate(() => (prof[cur][ANX + 12 + 7] >> 3) === 9));
  await pg.click('#dlgDone');
  // every stick / pad mode offers haptics (not the pads' "to Steam")
  const modes = [];
  for (const an of ['ls', 'lp']) {
    await pg.click(`#v_map [data-s="${an}"]`);
    const vals = await pg.$$eval('#amode option', o => o.map(x => x.value));
    for (const v of vals) { await pg.selectOption('#amode', v); modes.push(an + v + ':' + !!(await pg.$('#ahap'))); }
    await pg.selectOption('#amode', an === 'ls' ? '2' : '0'); await pg.click('#dlgDone');
  }
  check('every mode has haptics (pads "to Steam" none)', modes.every(x => x.endsWith(x.startsWith('lp0:') ? 'false' : 'true')), modes.filter(x => x.startsWith('lp0:') ? /true/.test(x) : /false/.test(x)).join());
  await sleep(50);

  // ---- left trigger haptics on its trackpad; D-pad haptics; gyro tilt haptics
  await pg.click('#v_map [data-s="58"]');
  await pg.selectOption('#thap', '1'); await pg.selectOption('#thapw', '1');
  check('trigger haptics', await pg.evaluate(() => prof[cur][TRIG_HAP] === (1 | 1 << 2)));
  await pg.click('#dlgDone');
  await pg.click('#v_map [data-s="dp"]'); await pg.selectOption('#dhap', '3');
  check('D-pad haptics', await pg.evaluate(() => prof[cur][DPAD_HAP] === 3));
  await pg.click('#dlgDone');
  await pg.click('[data-s="gyp"]'); await pg.selectOption('#gymode', '1');
  await pg.selectOption('#ghap', '1'); await pg.selectOption('#ghapw', '2');
  check('gyro tilt haptics', await pg.evaluate(() => prof[cur][GYRO_HAP] === (1 | 2 << 2)));
  await pg.click('#dlgDone');

  // ---- save and play
  await pg.fill('#pname', 'hap');
  await pg.click('#write');
  await pg.waitForFunction(() => /saved|differs|err/.test(document.querySelector('#pstatus').textContent), null, { timeout: 60000 });
  check('saved (read back the same)', /saved to the controller/.test(await pg.textContent('#pstatus')), await pg.textContent('#pstatus'));
  if (!/ON/.test(await pg.textContent('#onoff'))) { await pg.click('#onoff'); await sleep(300); }
  await post('/clear', {}); await post('/set', { A: 1 }); await sleep(80);
  const h1 = await haps(); await post('/set', { A: 0 }); await sleep(80); const h2 = await haps();
  check('A: nothing while held, a click on the right grip when let go', h1.length === 0 && JSON.stringify(h2) === '[[2,8]]', JSON.stringify(h1) + ' ' + JSON.stringify(h2));
  await post('/clear', {}); await post('/set', { A: 1 }); await sleep(450); await post('/set', { A: 0 }); await sleep(80);
  check('A long: strong when let go', JSON.stringify(await haps()) === '[[3,8]]', JSON.stringify(await haps()));
  await post('/clear', {}); await post('/set', { lsx: 0, lsy: 30000 }); await sleep(60); await post('/set', { lsx: 21000, lsy: 21000 }); await sleep(60);
  check('stick 8-way: a click per direction on the left grip', JSON.stringify(await haps()) === '[[2,4],[2,4]]', JSON.stringify(await haps()));
  await post('/set', { lsx: 0, lsy: 0 }); await sleep(40);
  await post('/clear', {}); await post('/set', { tl: 20000 }); await sleep(60);
  check('trigger soft pull: a tick on the left trackpad', JSON.stringify(await haps()) === '[[1,1]]', JSON.stringify(await haps()));
  await post('/set', { tl: 0 }); await sleep(40);
  await post('/clear', {}); await post('/set', { DUP: 1 }); await sleep(60); await post('/set', { DUP: 0 }); await sleep(40);
  check('D-pad: strong on the left trackpad', JSON.stringify(await haps()) === '[[3,1]]', JSON.stringify(await haps()));

  // ---- older firmware: a v9 profile from the page leaves the v10 haptics out and says so
  const note = await pg.evaluate(() => { const b = prof[cur]; return usesHap10(b); });
  check('the page knows this profile uses the v10 haptics', note === true);
  const plain = await pg.evaluate(() => { const b = emptyProfile(); return usesHap10(b); });
  check('an empty profile does not', plain === false);
  check('no page errors', errs.length === 0, errs.join(' | '));
  await br.close();
  const bad = results.filter(x => !x).length;
  console.log(`${results.length - bad}/${results.length} checks`);
  process.exit(bad ? 1 : 0);
})().catch(e => { console.error(e); process.exit(1); });
