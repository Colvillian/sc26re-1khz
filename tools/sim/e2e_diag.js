// remap.html: exclusive diagonals (profile v9) set up in the editor, saved to the virtual controller and
// played there; the dial preview follows the width; the overview lists the diagonals; old v8 files load
// with them off (sim_server.py must run)
const { chromium } = require('/opt/npm-tools/node_modules/playwright');
const SRV = 'http://127.0.0.1:8765';
const post = (p, b) => fetch(SRV + p, { method: 'POST', body: typeof b === 'string' ? b : JSON.stringify(b) }).then(r => r.json());
const get = p => fetch(SRV + p).then(r => r.json());
const sleep = ms => new Promise(r => setTimeout(r, ms));
const results = [];
const check = (name, ok, info = '') => { results.push(ok); console.log((ok ? 'PASS ' : 'FAIL ') + name + (info ? ' — ' + info : '')); };
const keysNow = async () => { const ev = (await get('/events')).filter(e => e.split(' ')[1] === 'K'); if (!ev.length) return []; return ev[ev.length - 1].split(' ').slice(3).map(x => parseInt(x, 16)).filter(x => x); };
(async () => {
  const br = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox'] });
  const pg = await br.newPage({ viewport: { width: 1300, height: 1000 } });
  const errs = []; pg.on('pageerror', e => errs.push(e.message)); pg.on('console', m => { if (m.type() === 'error') errs.push(m.text()); });
  pg.on('dialog', d => d.accept());
  await pg.addInitScript({ path: __dirname + '/webhid_shim.js' });
  await pg.goto('file://' + __dirname + '/../../web/remap.html');
  await pg.click('#connect');
  await pg.waitForFunction(() => /loaded/.test(document.querySelector('#pstatus').textContent), null, { timeout: 30000 });

  // ---- D-pad: 8-way, exclusive diagonals, up-right -> 1, up -> w
  await pg.click('#v_map [data-s="dp"]');
  check('the switch is offered in 8-way', !!(await pg.$('#dgon')));
  await pg.check('#dgon');
  const [dfl, dd] = await pg.evaluate(() => [prof[cur][DIAG], prof[cur][DIAG + 2]]);
  check('turned on with the D-pad default delay 100 ms', dfl === 1 && dd === 100, dfl + ' ' + dd);
  check('the D-pad has no width slider', !(await pg.$('#dgw')) && !!(await pg.$('#dgd')));
  check('the delay goes to 255 ms', await pg.$eval('#dgd', e => +e.max) === 255);
  const subs = await pg.$$eval('#dlg [data-sub]', x => x.map(e => +e.dataset.sub));
  check('its bindings list the 4 diagonals', [78, 79, 80, 81].every(s => subs.includes(s)), subs.join());
  await pg.click('#dlg [data-sub="78"]');
  check('a diagonal opens with its name', /D-pad up-right/.test(await pg.textContent('#dlg h4')));
  await pg.selectOption('#dlg [data-gi="0:0"]', String(0x1E));
  await pg.click('#back');
  await pg.click('#dlg [data-sub="13"]');
  await pg.selectOption('#dlg [data-gi="0:0"]', String(0x1A));
  await pg.click('#dlgDone');
  const ov = await pg.$$eval('#colB [data-s]', x => x.map(e => e.dataset.s));
  check('the overview shows the D-pad diagonals', ['78', '79', '80', '81'].every(s => ov.includes(s)));
  check('the layout says exclusive', /exclusive diagonals/.test(await pg.textContent('#colB [data-s="dp"]')));
  // 4-way hides the switch and the diagonals
  await pg.click('#v_map [data-s="dp"]'); await pg.selectOption('#dpl', '1');
  check('4-way: no switch, no diagonals', !(await pg.$('#dgon')) && !(await pg.$('#dlg [data-sub="78"]')));
  await pg.selectOption('#dpl', '0');
  check('back to 8-way: still on', await pg.isChecked('#dgon'));
  await pg.click('#dlgDone');

  // ---- right stick: 8-way, exclusive, width 30, down-right -> 2
  await pg.click('#v_map [data-s="rs"]');
  await pg.selectOption('#amode', '2');
  await pg.check('#dgon');
  const [sw, sd] = await pg.evaluate(() => [prof[cur][DIAG + 4 * 2 + 1], prof[cur][DIAG + 4 * 2 + 2]]);
  check('stick: width 45, delay 100 when turned on', sw === 45 && sd === 100, sw + ' ' + sd);
  const lines0 = await pg.$eval('#dgdial svg', e => e.dataset.w);
  await pg.fill('#dgw_n', '30'); await pg.press('#dgw_n', 'Enter'); await pg.dispatchEvent('#dgw_n', 'change');
  const [sw2, lines1] = await pg.evaluate(() => [prof[cur][DIAG + 4 * 2 + 1], document.querySelector('#dgdial svg').dataset.w]);
  check('the width slider sets the profile and redraws the dial', sw2 === 30 && lines0 === '45' && lines1 === '30', [sw2, lines0, lines1].join(' '));
  await pg.click('#dlg [data-sub="75"]');
  await pg.selectOption('#dlg [data-gi="0:0"]', String(0x1F));
  await pg.click('#dlgDone');

  // ---- left pad: 8-way, exclusive: the gates are its diagonals
  await pg.click('#v_map [data-s="lp"]');
  await pg.selectOption('#amode', '2');
  await pg.check('#dgon');
  const psubs = await pg.$$eval('#dlg [data-sub]', x => x.map(e => e.dataset.sub + ':' + e.querySelector('.k').textContent));
  check('pad diagonals are the gate sources', psubs.includes('47:↗ Up-right') && psubs.includes('46:↖ Up-left'), psubs.join());
  await pg.click('#dlgDone');

  // ---- shifted D-pad (LB): exclusive, its own up-right -> 3
  await pg.click('#v_map [data-s="dp"]');
  await pg.selectOption('#shb', { label: 'LB' });
  check('a new D-pad shift copies the diagonal settings', await pg.evaluate(() => prof[cur][DIAG + 20] === 1 && prof[cur][DIAG + 22] === 100));
  await pg.click('#dlg [data-sub="78"]');
  await pg.selectOption('#dlg [data-gi="0:0"]', String(0x20));
  const [n78, s78] = await pg.evaluate(() => [prof[cur][DPDIAG + 1], prof[cur][SDIAG + 1]]);
  check('the shifted diagonal has its own binding', n78 === 0x1E && s78 === 0x20, n78 + ' ' + s78);
  await pg.click('#dlgDone');

  // ---- save and play it on the virtual controller
  await pg.fill('#pname', 'diag');
  await pg.click('#write');
  await pg.waitForFunction(() => /saved|differs|err/.test(document.querySelector('#pstatus').textContent), null, { timeout: 60000 });
  check('saved (read back the same)', /saved to the controller/.test(await pg.textContent('#pstatus')), await pg.textContent('#pstatus'));
  if (!/ON/.test(await pg.textContent('#onoff'))) { await pg.click('#onoff'); await pg.waitForFunction(() => /ON/.test(document.querySelector('#onoff').textContent), null, { timeout: 10000 }).catch(() => {}); }
  await post('/clear', {}); await post('/set', { DUP: 1 }); await sleep(10); await post('/set', { DUP: 1, DRIGHT: 1 }); await sleep(150);
  const k1 = await keysNow();
  await post('/set', { DUP: 0, DRIGHT: 0 }); await sleep(100);
  const ev1 = (await get('/events')).filter(e => e.split(' ')[1] === 'K').map(e => e.split(' ').slice(3).map(x => parseInt(x, 16)));
  check('D-pad up + right: only the diagonal (1)', k1.includes(0x1E) && !ev1.some(k => k.includes(0x1A)), JSON.stringify(ev1));
  await post('/clear', {}); await post('/set', { LB: 1 }); await sleep(50); await post('/set', { LB: 1, DUP: 1, DRIGHT: 1 }); await sleep(150);
  const k3 = await keysNow();
  await post('/set', { LB: 0, DUP: 0, DRIGHT: 0 }); await sleep(100);
  check('shifted: its own diagonal (3)', k3.includes(0x20) && !k3.includes(0x1E), k3.join());
  await post('/clear', {}); await post('/set', { rsx: 23170, rsy: -23170 }); await sleep(100);
  const k2 = await keysNow();
  await post('/set', { rsx: 0, rsy: 0 }); await sleep(100);
  check('right stick down-right: 2', k2.includes(0x1F), k2.join());

  // ---- the live dot in the dial
  await pg.click('#v_map [data-s="rs"]');
  await post('/set', { rsx: 23170, rsy: 23170 }); await sleep(400);
  const lit = await pg.evaluate(() => { const p = document.getElementById('dgz2'); return p && p.getAttribute('fill') !== p.dataset.c; });
  const dot = await pg.$eval('#dgdot', e => +e.getAttribute('opacity'));
  check('the dial lights the up-right zone under the stick', lit && dot === 1, lit + ' ' + dot);
  await post('/set', { rsx: 0, rsy: 0 }); await pg.click('#dlgDone');

  // ---- an old (v8) profile file: loads with the diagonals off
  const old = await pg.evaluate(() => { const b = prof[cur].slice(0, V8_SIZE); b[1] = 8; return upgradeProfile(b); });
  check('a v8 file comes in (as v10) with the v9 area empty', old[1] === 10 && old.length === 3752 && old.slice(3232, 3600).every(v => v === 0));
  check('no page errors', errs.length === 0, errs.join(' | '));
  await br.close();
  const bad = results.filter(x => !x).length;
  console.log(`${results.length - bad}/${results.length} checks`);
  process.exit(bad ? 1 : 0);
})().catch(e => { console.error(e); process.exit(1); });
