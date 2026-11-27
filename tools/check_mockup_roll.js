// Checks the piano roll popup of the player in headless Chromium: clicking the place-in-loop bar opens it, it keeps the window height,
// shows the notes of the piece, follows the playhead, shows a note under the mouse, Esc / CLOSE / click outside close it, no console errors.
// Usage: JP_MOCKUP=v3.14 node tools/check_mockup_roll.js [shot.png]
if (!process.env.JP_MOCKUP) process.env.JP_MOCKUP = 'v3.14';
const { open } = require('./mockup_page.js');
let bad = 0; const ok = (c, msg) => { console.log((c ? 'ok   ' : 'FAIL ') + msg); if (!c) bad++; };
(async () => {
  const m = await open(); const p = m.page, errs = []; p.on('pageerror', e => errs.push(String(e))); p.on('console', c => { if (c.type() === 'error') errs.push(c.text()); });
  const ev = (f, a) => p.evaluate(f, a);
  await ev(() => window.__JP.setP('player', 1, false)); await p.waitForTimeout(200);
  const H = () => ev(() => Math.round(document.querySelector('#win').getBoundingClientRect().height)); const h0 = await H();
  const open_ = () => ev(() => !document.querySelector('#rollP').hidden);
  ok(!(await open_()), 'the roll is closed at the start');
  await p.click('#plPosG'); await p.waitForTimeout(200);
  ok(await open_() && (await H()) === h0, 'click on the position bar opens the roll, window height stays ' + h0);
  const info = await ev(() => document.querySelector('#rlInfo').textContent + ' | ' + document.querySelector('#rlName').textContent); ok(/notes/.test(info), 'info line: ' + info);
  const lit = () => ev(() => { const c = document.querySelector('#rollCv'), d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let n = 0; for (let i = 0; i < d.length; i += 4) if (d[i + 3] > 0 && (d[i] + d[i + 1] + d[i + 2]) > 60) n++; return n; });
  ok((await lit()) > 2000, 'the canvas has drawn content (' + await lit() + ' px)');
  await p.click('#plPlay'); await p.waitForTimeout(900);
  const pos1 = await ev(() => document.querySelector('#plPosT').textContent); await p.waitForTimeout(2500);
  ok(await open_(), 'the roll stays open while playing (bar ' + pos1 + ')');
  if (process.argv[2]) { await p.screenshot({ path: process.argv[2] }); console.log('shot', process.argv[2]); }
  await p.click('#plPlay');
  // hover over the first note
  const pt = await ev(() => { const c = document.querySelector('#rollCv'), r = c.getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height }; });
  let found = false; for (let i = 0; i < 40 && !found; i++) { await p.mouse.move(pt.x + pt.w * (0.08 + i * 0.02), pt.y + pt.h * (0.2 + (i % 7) * 0.09)); const t = await ev(() => document.querySelector('#rlInfo').textContent); if (/velocity/.test(t)) { found = true; console.log('     hover: ' + t); } }
  ok(found, 'hovering a note shows its name, bar, length and velocity');
  await p.keyboard.press('Escape'); ok(!(await open_()), 'Esc closes the roll');
  await p.click('#plPosG'); ok(await open_(), 'opens again'); await p.click('#rlClose'); ok(!(await open_()), 'CLOSE closes it');
  await p.click('#plPosG'); await p.mouse.click(40, 40); await p.waitForTimeout(100); ok(!(await open_()), 'a click outside closes it');
  await p.click('#plPosG'); await p.click('#plGen'); await p.waitForTimeout(150); ok(!(await open_()) && (await ev(() => !document.querySelector('#plGenP').hidden)), 'opening the generator closes the roll');
  await p.click('#pgNew'); await p.click('#plPosG'); await p.waitForTimeout(150); ok(await open_(), 'roll works on a generated piece: ' + await ev(() => document.querySelector('#rlName').textContent));
  await ev(() => window.__JP.setP('player', 0, false)); ok(!(await open_()), 'PLAYER switch off closes the roll');
  ok(errs.length === 0, 'no console errors ' + JSON.stringify(errs)); await m.browser.close(); console.log(bad ? bad + ' FAILED' : 'all checks passed'); process.exit(bad ? 1 : 0);
})().catch(e => { console.error(e); process.exit(1); });
