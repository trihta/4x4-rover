const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 1300, height: 900 } });
  await p.goto('file://' + process.argv[2]); await p.waitForTimeout(600);
  for (const id of process.argv.slice(3)) { const el = await p.$('#' + id); await el.screenshot({ path: 'shot_' + id + '.png' }); }
  const w = await p.evaluate(() => document.documentElement.scrollWidth); console.log('scrollWidth', w);
  await p.setViewportSize({ width: 390, height: 800 }); await p.waitForTimeout(200);
  console.log('mobile scrollWidth', await p.evaluate(() => document.documentElement.scrollWidth));
  await b.close();
})();
