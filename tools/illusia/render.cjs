// Roda render.js (bundle de render.ts) no Chromium e grava os PNGs em <saída>/.
const { chromium } = require('playwright');
const fs = require('fs');
const path = require('path');
(async () => {
  const [bundle, outDir] = process.argv.slice(2);
  fs.mkdirSync(outDir, { recursive: true });
  const browser = await chromium.launch();
  const page = await browser.newPage();
  page.on('pageerror', (e) => { console.error('erro na página:', e.message); process.exitCode = 1; });
  await page.setContent('<!doctype html><html><body></body></html>');
  await page.addScriptTag({ content: fs.readFileSync(bundle, 'utf8') });
  // Scripts assíncronos (música) avisam com window.__done.
  const asyncScript = await page.evaluate(() => window.__done === false || (window.__out === undefined));
  if (asyncScript) await page.waitForFunction(() => window.__done === true, null, { timeout: 600000 });
  const out = await page.evaluate(() => window.__out);
  for (const [k, data] of Object.entries(out || {})) {
    // PNG em data URL (desenhos) ou WAV em base64 (música)
    if (data.startsWith('data:')) fs.writeFileSync(path.join(outDir, k + '.png'), Buffer.from(data.split(',')[1], 'base64'));
    else fs.writeFileSync(path.join(outDir, k + '.wav'), Buffer.from(data, 'base64'));
  }
  await browser.close();
  console.log('desenhos:', Object.keys(out || {}).length);
})();
