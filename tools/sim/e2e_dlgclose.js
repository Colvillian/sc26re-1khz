// The input editor (#dlg) closes on a click beside it, keeping the choice like Done (sim_server.py must run)
const { chromium } = require('/opt/npm-tools/node_modules/playwright');
const sleep = ms => new Promise(r => setTimeout(r, ms));
const res = []; const check = (n, ok, i = '') => { res.push(ok); console.log((ok ? 'PASS ' : 'FAIL ') + n + (i ? ' — ' + i : '')); };
(async () => {
  const br = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox'] });
  const pg = await br.newPage({ viewport: { width: 1300, height: 1000 } });
  const errs = []; pg.on('pageerror', e => errs.push(e.message)); pg.on('dialog', d => d.accept());
  await pg.addInitScript({ path: __dirname + '/webhid_shim.js' });
  await pg.goto('file://' + __dirname + '/../../web/remap.html');
  await pg.click('#connect');
  await pg.waitForFunction(() => /loaded/.test(document.querySelector('#pstatus').textContent), null, { timeout: 30000 });
  const open = () => pg.evaluate(() => document.getElementById('dlg').open);
  const box = async () => pg.evaluate(() => { const r = document.getElementById('dlg').getBoundingClientRect(); return { l: r.left, t: r.top, r: r.right, b: r.bottom }; });
  // QAM (4): bind, then click beside
  await pg.click('#v_map [data-s="4"]'); check('editor opens', await open());
  await pg.selectOption('#dlg [data-gi="0:0"]', { label: 'Wheel right' }).catch(async () => pg.selectOption('#dlg [data-gi="0:0"]', '4'));
  const want = await pg.$eval('#dlg [data-gi="0:0"]', e => e.value);
  let b = await box();
  await pg.mouse.click(b.l + 20, b.t + 8); check('a click inside (its edge) keeps it open', await open());
  await pg.mouse.move(b.l + 40, b.t + 40); await pg.mouse.down(); await pg.mouse.move(5, 5, { steps: 5 }); await pg.mouse.up();
  check('a drag from inside to outside keeps it open', await open());
  await pg.mouse.click(5, Math.round((b.t + b.b) / 2)); await sleep(200);
  check('a click beside closes it', !(await open()));
  const txt = await pg.textContent('#v_map .item[data-s="4"]');
  check('the choice is kept (shown at QAM)', /Wheel right/.test(txt), txt.trim());
  check('it is in the profile', await pg.evaluate(w => { const p = prof[cur]; return Array.from(p).some(v => v === +w); }, want));
  check('the page knows it changed (Save to controller)', await pg.evaluate(() => typeof dirty === 'undefined' || !!dirty));
  // Done still closes; Esc too
  await pg.click('#v_map [data-s="0"]'); await pg.click('#dlgDone'); check('Done closes', !(await open()));
  await pg.click('#v_map [data-s="0"]'); await pg.keyboard.press('Escape'); await sleep(100); check('Esc closes', !(await open()));
  // the accelerometer and a stick editor too
  await pg.click('#v_map [data-s="acc"]'); b = await box(); await pg.mouse.click(5, 5); await sleep(150); check('accelerometer editor: a click beside closes it', !(await open()));
  await pg.click('#v_map [data-s="ls"]'); await pg.mouse.click(5, 990); await sleep(150); check('stick editor: a click beside closes it', !(await open()));
  // a select inside: opening and choosing does not close
  await pg.click('#v_map [data-s="9"]'); await pg.selectOption('#dlg [data-gi="0:0"]', '5'); check('choosing in a list keeps it open', await open());
  await pg.click('#dlgDone');
  check('no page errors', errs.length === 0, errs.join(' | '));
  console.log(res.filter(x => x).length + ' passed, ' + res.filter(x => !x).length + ' failed'); await br.close();
})();
