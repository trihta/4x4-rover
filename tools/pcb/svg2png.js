const { chromium } = require('playwright');
(async()=>{const [,,inp,out,w,h]=process.argv;const b=await chromium.launch();const p=await b.newPage({viewport:{width:+w,height:+h}});
const fs=require('fs');let svg=fs.readFileSync(inp,'utf8');svg=svg.replace(/<svg([^>]*?)width="[^"]*"/,'<svg$1width="'+(w-20)+'"').replace(/<svg([^>]*?)height="[^"]*"/,'<svg$1height="'+(h-20)+'"');
await p.setContent('<body style="margin:0;background:#fff">'+svg+'</body>');await p.screenshot({path:out});await b.close();})();
