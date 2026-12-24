// Playwright check (run with the Playwright MCP / any Playwright runner, page.goto base = python3 -m http.server in the output dir):
// opens each app at 1440 and 390 px, presses keys, saves before/after screenshots, reports changed pixels and console errors.
async (page) => {
  const BASE = 'http://localhost:8765/play/';
  const SHOTS = 'web-play-shots';
  const GENERIC = ['Enter', 500, 'Space', 400, 'ArrowDown', 300, 'Enter', 600, 'ArrowRight', 300, 'a', 300];
  const PLANS = {
    dino: ['Space', 700, 'Space', 250, 'Space', 600],
    'card-critter': ['ArrowRight', 'Enter', 400, 'Enter', 1200],
    synth: ['hold:a:400', 'hold:s:400', 'hold:d:600', 'hold:f:300'],
  };
  const APPS = (typeof APP_LIST === 'undefined') ? Object.keys(PLANS) : APP_LIST;
  const res = {};
  for (const APP of APPS) {
    const errs = [];
    const onc = m => { if (m.type() === 'error' || m.type() === 'warning') errs.push(m.text().slice(0, 160)); };
    const onp = e => errs.push('pageerror: ' + e.message);
    page.on('console', onc); page.on('pageerror', onp);
    const out = {};
    for (const [w, h] of [[1440, 900], [390, 844]]) {
      await page.setViewportSize({ width: w, height: h });
      await page.goto(BASE + APP + '/index.html?t=' + Date.now());
      await page.waitForTimeout(1200);
      await page.screenshot({ path: SHOTS + '/' + APP + '-' + w + '-before.png' });
      const hash = () => page.evaluate(() => { const g = document.getElementById('screen').getContext('2d', { willReadFrequently: true }).getImageData(0, 0, 240, 135).data; let s = 0, nz = 0; for (let i = 0; i < g.length; i += 4) { if (g[i] | g[i + 1] | g[i + 2]) nz++; s = (s * 31 + g[i] + g[i + 1] * 3 + g[i + 2] * 7) >>> 0; } return [s, nz]; });
      const before = await hash();
      for (const k of (PLANS[APP] || GENERIC)) {
        if (typeof k === 'number') { await page.waitForTimeout(k); continue; }
        if (k.startsWith('hold:')) { const [, key, ms] = k.split(':'); await page.keyboard.down(key); await page.waitForTimeout(+ms); await page.keyboard.up(key); continue; }
        await page.keyboard.press(k, { delay: 80 }); await page.waitForTimeout(150);
      }
      await page.waitForTimeout(500);
      await page.screenshot({ path: SHOTS + '/' + APP + '-' + w + '-after.png' });
      const after = await hash();
      out[w] = { nonBlackBefore: before[1], nonBlackAfter: after[1], changed: before[0] !== after[0] };
    }
    out.status = await page.evaluate(() => document.getElementById('status').textContent);
    out.errors = errs.filter(e => !/willReadFrequently/.test(e));
    page.off('console', onc); page.off('pageerror', onp);
    res[APP] = out;
  }
  return res;
}
