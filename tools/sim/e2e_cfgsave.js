// Gyro / controller settings Save: writes only what changed, checks each write arrived, Apply then Save
// persists, a reconnect forgets what it knew (sim_server.py must run)
const { chromium } = require('/opt/npm-tools/node_modules/playwright');
const res = []; const check = (n, ok, i = '') => { res.push(ok); console.log((ok ? 'PASS ' : 'FAIL ') + n + (i ? ' — ' + i : '')); };
(async () => {
  const br = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox'] });
  const pg = await br.newPage({ viewport: { width: 1300, height: 1000 } });
  const errs = []; pg.on('pageerror', e => errs.push(e.message)); pg.on('dialog', d => d.accept());
  await pg.addInitScript({ path: __dirname + '/webhid_shim.js' });
  await pg.goto('file://' + __dirname + '/../../web/remap.html');
  await pg.click('#connect');
  await pg.waitForFunction(() => /loaded/.test(document.querySelector('#pstatus').textContent), null, { timeout: 30000 });
  await pg.evaluate(async () => { window.__ops = []; const o = window.send; window.send = async (p, op, d) => { __ops.push(op.toString(16) + ' ' + p + (d ? ' ' + (d[0] | d[1] << 8) : '')); return o(p, op, d); };
    showView('gyro'); await gyRead(); });
  const save = async (val, apply) => pg.evaluate(async ([val, apply]) => { __ops.length = 0; if (val) gyEl('g_gyro_odr').value = val; await gyWrite(!apply); return { ops: __ops.slice(), st: document.querySelector('#gyStatus').textContent }; }, [val, apply]);
  const fw = n => pg.evaluate(async n => { bulk++; try { return await cfgGet(n); } finally { bulk--; } }, n);
  let r = await save(null); check('Save with nothing changed writes nothing', r.ops.length === 0, r.ops.join(' | ')); check('…and says saved', /saved/.test(r.st), r.st);
  r = await save('8000');
  check('Save of 8000: gyro_odr staged and saved, nothing else', r.ops.length === 2 && /^ee sc26re\/gyro_odr 8000$/.test(r.ops[0]) && /^ef sc26re\/gyro_odr$/.test(r.ops[1]), r.ops.join(' | '));
  check('the controller has 8000', await fw('gyro_odr') === 8000);
  r = await save('4000', true); check('Apply 4000 stages without saving', r.ops.length === 1 && /^ee sc26re\/gyro_odr 4000/.test(r.ops[0]), r.ops.join(' | '));
  r = await save(null); check('then Save (unchanged on the page) saves the applied value', r.ops.some(x => /^ef sc26re\/gyro_odr$/.test(x)), r.ops.join(' | '));
  r = await save('2000'); check('back to 2000 (the default)', await fw('gyro_odr') === 2000 && r.ops.length === 2, r.ops.join(' | '));
  // a value the firmware adjusts (report rate 600 -> 500): tries a few times, keeps what the firmware has
  r = await pg.evaluate(async () => { __ops.length = 0; bulk++; try { await cfgPut('report_rate', 600, false, true); return [__ops.length, await cfgGet('report_rate')]; } finally { bulk--; } });
  check('a value the firmware adjusts: a few tries, then what it keeps', r[0] >= 2 && r[0] <= 4 && r[1] === 500, JSON.stringify(r));
  await pg.evaluate(async () => { bulk++; try { await cfgPut('report_rate', 1000, false, true); } finally { bulk--; } });
  // a lost write: the first stage of gyro_odr is dropped -> retried
  r = await pg.evaluate(async () => { const o = window.send; let dropped = 0; window.send = async (p, op, d) => { if (op === 0xEE && /gyro_odr/.test(p) && !dropped++) return; return o(p, op, d); };
    try { gyEl('g_gyro_odr').value = '8000'; await gyWrite(true); bulk++; try { return [dropped, await cfgGet('gyro_odr')]; } finally { bulk--; } } finally { window.send = o; } });
  check('a lost write is noticed and sent again', r[0] >= 1 && r[1] === 8000, JSON.stringify(r));
  await save('2000');
  // single switches always write (the controller may have changed them itself)
  r = await pg.evaluate(async () => { __ops.length = 0; const v = await cfgGet('remap_on'); await cfgSet('remap_on', v); return __ops.filter(x => /remap_on/.test(x)); });
  check('a single switch writes even when unchanged', r.some(x => /^ee/.test(x)) && r.some(x => /^ef/.test(x)), r.join(' | '));
  // a lost piece of a profile save is sent again (before: "saved, but reading it back differs", the
  // controller left with a mixed profile)
  r = await pg.evaluate(async () => { showView('map'); const o = window.send; let dropped = 0;
    window.send = async (p, op, d) => { if (op === 0xEE && /^sc26re\/rmp\/0\/28$/.test(p) && !dropped++) return; return o(p, op, d); };
    try { prof[0][40] ^= 1; setDirty(true, 0); document.getElementById('write').click();
      for (let i = 0; i < 200 && !/saved|differs|err/.test(document.querySelector('#pstatus').textContent); i++) await new Promise(r => setTimeout(r, 100));
      bulk++; let same; try { const back = await readProfile(0); same = back.every((v, i) => v === prof[0][i]); } finally { bulk--; }
      return [dropped, document.querySelector('#pstatus').textContent, same]; } finally { window.send = o; } });
  check('a profile piece lost on the way is sent again', r[0] >= 2 && /saved to the controller/.test(r[1]) && r[2], JSON.stringify(r));
  r = await pg.evaluate(async () => { const o = window.send; let dropped = 0, ops = 0;
    window.send = async (p, op, d) => { if (/gm_enabled/.test(p)) { ops++; if (op === 0xEE && !dropped++) return; } return o(p, op, d); };
    try { bulk++; let before; try { before = await cfgGet('gm_enabled'); } finally { bulk--; } document.getElementById('gmOn').click();
      await new Promise(r => setTimeout(r, 1500)); bulk++; try { const after = await cfgGet('gm_enabled'); await cfgPut('gm_enabled', before, false); return [before, after, dropped]; } finally { bulk--; } } finally { window.send = o; } });
  check('the Gyro mouse on/off switch: a lost write is sent again', r[2] >= 2 && r[1] === (r[0] ? 0 : 1), JSON.stringify(r));
  check('no page errors', errs.length === 0, errs.join(' | '));
  console.log(res.filter(x => x).length + ' passed, ' + res.filter(x => !x).length + ' failed'); await br.close();
})();
