const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 1300, height: 900 }, deviceScaleFactor: 1 });
  const fs=require('fs'); const html = fs.readFileSync(process.argv[2],'utf8');
  await p.setContent('<!doctype html><html><head><meta charset="utf-8"></head><body>'+html+'</body></html>');
  await p.waitForTimeout(800);
  const els = await p.$$('svg.sheet');
  for (let i=0;i<els.length;i++) await els[i].screenshot({ path: `s${i+1}.png` });
  await b.close();
})();
