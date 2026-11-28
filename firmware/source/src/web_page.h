#pragma once
// The test page served at http://<rover>/  (plain HTML, CSS and JS, no CDN).
static const char WEB_PAGE[] = R"rawpage(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Rover control</title>
<style>
:root{--bg:#f3f4f2;--card:#fff;--fg:#1d2126;--mut:#68707a;--line:#d9ddd8;--acc:#c46f12;--ok:#2f7d3b;--warn:#b7791f;--bad:#c0392b;--knob:#1d2126}
@media(prefers-color-scheme:dark){:root{--bg:#121518;--card:#1b1f24;--fg:#e7e9ea;--mut:#949ba3;--line:#2c3238;--acc:#f0a03c;--ok:#5cbf6b;--warn:#e0a83e;--bad:#ef6b5d;--knob:#e7e9ea}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;padding:0 max(14px,env(safe-area-inset-left)) 40px}
header{display:flex;align-items:center;gap:12px;flex-wrap:wrap;padding:14px 0 8px}
h1{font-size:20px;margin:0;letter-spacing:.02em}
.pill{padding:3px 10px;border-radius:99px;font-weight:600;font-size:13px;background:var(--line)}
.pill.ok{background:var(--ok);color:#fff}.pill.bad{background:var(--bad);color:#fff}.pill.warn{background:var(--warn);color:#fff}
#bat{margin-left:auto;font-variant-numeric:tabular-nums;color:var(--mut)}
nav{display:flex;gap:4px;overflow-x:auto;border-bottom:1px solid var(--line);margin-bottom:14px}
nav button{background:none;border:0;border-bottom:3px solid transparent;color:var(--mut);padding:9px 10px;font:inherit;cursor:pointer;white-space:nowrap}
nav button.on{color:var(--fg);border-color:var(--acc);font-weight:600}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,260px),1fr));gap:12px}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:12px 14px;min-width:0}
.card h2{font-size:12px;text-transform:uppercase;letter-spacing:.08em;color:var(--mut);margin:0 0 8px}
.big{font-size:26px;font-weight:650;font-variant-numeric:tabular-nums}
table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}td,th{padding:4px 6px;text-align:right;border-bottom:1px solid var(--line)}td:first-child,th:first-child{text-align:left}th{color:var(--mut);font-weight:500;font-size:13px}
.kv{display:flex;justify-content:space-between;gap:8px;padding:2px 0}.kv span:last-child{font-variant-numeric:tabular-nums;font-weight:550}
.faults span{display:inline-block;margin:2px 4px 2px 0;padding:2px 8px;border-radius:6px;background:color-mix(in srgb,var(--bad) 15%,transparent);color:var(--bad);font-size:13px}
button.b{font:inherit;font-weight:600;padding:10px 18px;border-radius:8px;border:1px solid var(--line);background:var(--card);color:var(--fg);cursor:pointer}
button.b.p{background:var(--acc);border-color:var(--acc);color:#111}button.b.d{background:var(--bad);border-color:var(--bad);color:#fff}
button.b:focus-visible,nav button:focus-visible,input:focus-visible{outline:2px solid var(--acc);outline-offset:2px}
.row{display:flex;gap:10px;flex-wrap:wrap;align-items:center}
#joy{width:min(78vw,300px);aspect-ratio:1;border-radius:50%;border:2px solid var(--line);background:radial-gradient(circle,var(--card) 0 60%,var(--bg) 100%);position:relative;touch-action:none;margin:14px auto}
#knob{width:64px;height:64px;border-radius:50%;background:var(--knob);opacity:.85;position:absolute;left:50%;top:50%;transform:translate(-50%,-50%);pointer-events:none}
.note{color:var(--mut);font-size:14px}
.sw{display:flex;justify-content:space-between;align-items:center;padding:8px 0;border-bottom:1px solid var(--line)}
.sw:last-child{border:0}
.tog{width:52px;height:30px;border-radius:99px;border:0;background:var(--line);position:relative;cursor:pointer}
.tog::after{content:"";position:absolute;width:24px;height:24px;border-radius:50%;background:#fff;top:3px;left:3px;transition:left .15s}
.tog.on{background:var(--ok)}.tog.on::after{left:25px}
label.f{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:6px 0;border-bottom:1px solid var(--line)}
label.f input[type=number],label.f input[type=password],label.f input[type=text]{width:110px;padding:6px;border-radius:6px;border:1px solid var(--line);background:var(--bg);color:var(--fg);font:inherit;text-align:right}
progress{width:100%}
@media(prefers-reduced-motion:reduce){.tog::after{transition:none}}
</style></head><body>
<header><h1>Rover</h1><span id="state" class="pill">…</span><span id="modeTag" class="pill"></span><span id="bat"></span></header>
<nav>
<button data-t="status" class="on">Status</button><button data-t="drive">Drive</button><button data-t="power">Power</button>
<button data-t="settings">Settings</button><button data-t="log">Log</button><button data-t="fw">Firmware</button>
</nav>

<section id="status"><div class="grid">
<div class="card"><h2>Battery</h2><div class="big" id="sV">–</div>
<div class="kv"><span>Current</span><span id="sI">–</span></div><div class="kv"><span>Power</span><span id="sP">–</span></div>
<div class="kv"><span>State of charge</span><span id="sSoc">–</span></div><div class="kv"><span>Used since power-up</span><span id="sUsed">–</span></div></div>
<div class="card"><h2>Drive</h2><table><thead><tr><th>Wheel</th><th>Duty</th><th>Pulses/s</th></tr></thead><tbody id="wheels"></tbody></table>
<div class="kv"><span>Source</span><span id="sSrc">–</span></div></div>
<div class="card"><h2>Sensors</h2><div class="kv"><span>Controllers L / R</span><span id="sTc">–</span></div>
<div class="kv"><span>Battery / ambient</span><span id="sTb">–</span></div><div class="kv"><span>Roll / pitch</span><span id="sTilt">–</span></div>
<div class="kv"><span>RC link</span><span id="sRc">–</span></div><div class="kv"><span>Ethernet</span><span id="sEth">–</span></div>
<div class="kv"><span>Uptime</span><span id="sUp">–</span></div><div class="kv"><span>Firmware</span><span id="sFw">–</span></div></div>
<div class="card"><h2>Faults</h2><div class="faults" id="sF"></div></div>
</div></section>

<section id="drive" hidden>
<div class="card">
<p class="note" id="dNote"></p>
<div class="row" id="modeRow" hidden><span>Mode</span><button class="b" data-m="0">Standalone</button><button class="b" data-m="1">RC</button><button class="b" data-m="2">Pi</button></div>
<div class="row" style="margin-top:10px"><button class="b p" id="arm">Arm</button><button class="b d" id="disarm">Disarm</button><span id="dState" class="note"></span></div>
<div id="joy"><div id="knob"></div></div>
<p class="note" style="text-align:center">Hold and drag to drive. Let go to stop. Leaving this tab stops and disarms.</p>
</div></section>

<section id="power" hidden><div class="grid">
<div class="card"><h2>Power channels</h2><div id="auxList"></div></div>
<div class="card" id="expCard" hidden><h2>Expansion (J18, J19)</h2>
<p class="note">Analog in AN0-AN3 (0-3.3 V)</p><div class="row" id="anRow"></div>
<p class="note" style="margin-top:10px">J18 pins: filled = high. Pins set as outputs in Settings &rsaquo; Expansion can be switched here.</p>
<div id="expPins" style="display:grid;grid-template-columns:repeat(8,1fr);gap:4px;margin-top:6px"></div></div>
<div class="card"><h2>Shutdown</h2><p class="note">Stops the rover, tells the Pi to power off, saves the counters and switches everything off.</p>
<button class="b d" id="sdBtn">Shut down</button></div>
</div></section>

<section id="settings" hidden><div class="card"><form id="setForm"></form>
<div class="row" style="margin-top:12px"><button class="b p" id="saveSet">Save settings</button><span id="setMsg" class="note"></span></div></div></section>

<section id="log" hidden><div class="grid">
<div class="card"><h2>Counters</h2><div id="counters"></div></div>
<div class="card"><h2>Last faults</h2><table><thead><tr><th>Work time</th><th>Fault</th></tr></thead><tbody id="logRows"></tbody></table></div>
</div></section>

<section id="fw" hidden><div class="card"><h2>Firmware update</h2>
<p class="note">Choose the firmware.bin from the PlatformIO build (.pio/build/rover/firmware.bin). The rover stops while it installs, then restarts.</p>
<input type="file" id="fwFile" accept=".bin"><div class="row" style="margin-top:10px"><button class="b p" id="fwBtn">Install</button></div>
<progress id="fwProg" value="0" max="100" hidden></progress><p id="fwMsg" class="note"></p></div></section>

<script>
const $=s=>document.querySelector(s);
const AUX=['Motor contactor','Raspberry Pi','LiDAR','Light bar','Aux 1','Aux 2'];
const MODES=['Standalone','RC','Pi'];
let S=null,tab='status',joy={x:0,y:0};
const post=(u,d)=>fetch(u,{method:'POST',body:new URLSearchParams(d||{})});
const f=(v,d=1,u='')=>v==null?'–':(+v).toFixed(d)+u;
const hm=s=>Math.floor(s/3600)+':'+String(Math.floor(s/60)%60).padStart(2,'0')+' h';

document.querySelectorAll('nav button').forEach(b=>b.onclick=()=>show(b.dataset.t));
function show(t){tab=t;document.querySelectorAll('section').forEach(e=>e.hidden=e.id!==t);
document.querySelectorAll('nav button').forEach(b=>b.classList.toggle('on',b.dataset.t===t));
if(t==='settings')loadSettings();if(t==='log')loadLog();if(t!=='drive'){joy.x=joy.y=0;knob(0,0)}}

async function poll(){try{const r=await fetch('/api/status',{cache:'no-store'});S=await r.json();render()}
catch(e){$('#state').textContent='offline';$('#state').className='pill bad'}setTimeout(poll,250)}

function render(){
const st=$('#state');st.textContent=S.st;
st.className='pill '+(['RC','PI','WEB'].includes(S.st)?'ok':['ESTOP','TILT','LOWBAT','FAILSAFE'].includes(S.st)?'bad':S.st==='SHUTDOWN'?'warn':'');
$('#modeTag').textContent=MODES[S.mode]+' mode';
$('#bat').textContent=(S.v?f(S.v,2,' V'):'no battery')+(S.soc!=null?' · '+S.soc+' %':'');
$('#sV').textContent=f(S.v,2,' V');$('#sI').textContent=f(S.i,2,' A');$('#sP').textContent=f(S.p,0,' W');
$('#sSoc').textContent=S.soc==null?'unknown':S.soc+' %';$('#sUsed').textContent=f(S.mah,0,' mAh')+' · '+f(S.wh,1,' Wh');
const nm=['Front-left','Rear-left','Front-right','Rear-right'];
$('#wheels').innerHTML=nm.map((n,i)=>`<tr><td>${n}</td><td>${Math.round(S.duty[i]*100)} %</td><td>${S.pps[i]}</td></tr>`).join('');
$('#sSrc').textContent=S.src;
const t=S.t.map(v=>v==null?'–':v.toFixed(0)+' °C');
$('#sTc').textContent=t[0]+' / '+t[1];$('#sTb').textContent=t[2]+' / '+t[3];
$('#sTilt').textContent=f(S.roll,1,'°')+' / '+f(S.pitch,1,'°');
$('#sRc').textContent=S.rc?'connected':'lost';$('#sEth').textContent=S.eth?'up':'down';
$('#sUp').textContent=hm(S.up)+' (total '+hm(S.work)+')';$('#sFw').textContent=S.fw;
$('#sF').innerHTML=S.faults.length?S.faults.map(x=>`<span>${x}</span>`).join(''):'<span class="note">None</span>';
const sa=S.mode===0;
$('#dNote').textContent=sa?'Standalone mode: drive from this page. If the RC transmitter is on, its arm switch must be on too.':
(S.panel?'Set the panel mode switch to Standalone to drive from here.':'Switch the mode to Standalone below to drive from here.');
$('#modeRow').hidden=S.panel;
document.querySelectorAll('#modeRow button').forEach(b=>b.classList.toggle('p',+b.dataset.m===S.mode));
$('#arm').disabled=!sa;$('#dState').textContent=S.armed?'Armed':'Disarmed';
renderAux();renderExp();}

function renderExp(){const has=S.an!=null||S.exp!=null;$('#expCard').hidden=!has;if(!has)return;
$('#anRow').innerHTML=S.an?S.an.map((v,i)=>`<span class="pill">AN${i} ${v.toFixed(3)} V</span>`).join(''):'<span class="note">ADS1115 0x49 not fitted</span>';
const P=$('#expPins');if(!S.exp){P.innerHTML='<span class="note" style="grid-column:1/-1">MCP23017 0x21 not fitted</span>';return}
if(P.children.length!==16){P.innerHTML='';for(let i=0;i<16;i++){const b=document.createElement('button');b.className='b';b.id='ep'+i;
b.textContent=(i<8?'A':'B')+(i%8);b.onclick=()=>{if((S.exp.dir>>i)&1)return;post('/api/exp',{pin:i,on:((S.exp.out>>i)&1)?0:1})};P.appendChild(b)}}
for(let i=0;i<16;i++){const b=$('#ep'+i),inp=(S.exp.dir>>i)&1,hi=inp?(S.exp.in>>i)&1:(S.exp.out>>i)&1;
b.classList.toggle('p',!!hi);b.title=inp?'input':'output, click to toggle';b.style.opacity=inp?0.75:1}}

function renderAux(){const L=$('#auxList');if(!L.children.length){L.innerHTML=AUX.map((n,i)=>
`<div class="sw"><span>${n}<br><small class="note" id="ax${i}"></small></span><button class="tog" id="tg${i}" aria-label="${n}"></button></div>`).join('');
AUX.forEach((n,i)=>$('#tg'+i).onclick=async()=>{const on=!((S.auxw>>i)&1);
if(i===1&&!on&&!confirm('Switch off the Raspberry Pi without shutting it down?'))return;await post('/api/aux',{ch:i,on:on?1:0})})}
AUX.forEach((n,i)=>{const w=(S.auxw>>i)&1,a=(S.aux>>i)&1;$('#tg'+i).classList.toggle('on',!!w);
$('#ax'+i).textContent=(i===0&&S.pre)?'precharging':a?'on':(i===0?'off · closes automatically when armed':'off')})}

document.querySelectorAll('#modeRow button').forEach(b=>b.onclick=()=>post('/api/mode',{mode:b.dataset.m}));
$('#arm').onclick=()=>post('/api/arm',{on:1});$('#disarm').onclick=()=>{joy.x=joy.y=0;knob(0,0);post('/api/arm',{on:0})};
setInterval(()=>{if(tab==='drive'&&S&&S.mode===0)post('/api/drive',{x:joy.x.toFixed(2),y:joy.y.toFixed(2)})},100);

const J=$('#joy');function knob(x,y){$('#knob').style.left=(50+x*40)+'%';$('#knob').style.top=(50-y*40)+'%'}
function jmove(e){const r=J.getBoundingClientRect();let x=(e.clientX-r.left)/r.width*2-1,y=-((e.clientY-r.top)/r.height*2-1);
const m=Math.hypot(x,y);if(m>1){x/=m;y/=m}joy.x=x;joy.y=y;knob(x,y)}
J.onpointerdown=e=>{J.setPointerCapture(e.pointerId);jmove(e)};J.onpointermove=e=>{if(J.hasPointerCapture(e.pointerId))jmove(e)};
J.onpointerup=J.onpointercancel=()=>{joy.x=joy.y=0;knob(0,0);post('/api/drive',{x:0,y:0})};

$('#sdBtn').onclick=async e=>{const b=e.target;if(b.dataset.c){await post('/api/shutdown');b.textContent='Shutting down…';b.disabled=true}
else{b.dataset.c=1;b.textContent='Tap again to confirm';setTimeout(()=>{if(!b.disabled){delete b.dataset.c;b.textContent='Shut down'}},4000)}};

async function loadSettings(){const L=await(await fetch('/api/settings')).json();let h='',g='';
for(const s of L){if(s.g!==g){g=s.g;h+=`<h2 style="margin-top:14px">${g}</h2>`}
const inp=s.t==='b'?`<input type="checkbox" name="${s.k}" ${s.v?'checked':''}>`:s.t==='p'?`<input type="password" name="${s.k}" placeholder="${s.set?'set':'none'}" autocomplete="new-password">`:
s.t==='s'?`<input type="text" name="${s.k}" value="${s.v}" maxlength="23">`:
`<input type="number" step="any" name="${s.k}" value="${s.v}" min="${s.min}" max="${s.max}">`;h+=`<label class="f"><span>${s.l}</span>${inp}</label>`}
$('#setForm').innerHTML=h;$('#setMsg').textContent=''}
$('#saveSet').onclick=async()=>{const d={};$('#setForm').querySelectorAll('input').forEach(i=>{if(i.type==='checkbox')d[i.name]=i.checked?1:0;
else if(i.type!=='password'||i.value)d[i.name]=i.value});const r=await(await post('/api/settings',d)).json();
await loadSettings();$('#setMsg').textContent=r.ok?'Saved ('+r.changed+' values)':'Not saved'};

async function loadLog(){const L=await(await fetch('/api/log')).json();
$('#counters').innerHTML=[['Total work time',hm(L.work)],['Driving time',hm(L.drive)],['Odometer',(L.odo/1000).toFixed(2)+' km'],
['Energy used',L.wh.toFixed(0)+' Wh'],['Power cycles',L.boots],['E-stops',L.estops]].map(r=>`<div class="kv"><span>${r[0]}</span><span>${r[1]}</span></div>`).join('');
$('#logRows').innerHTML=L.log.length?L.log.map(e=>`<tr><td>${hm(e.at)}</td><td style="text-align:left">${e.f}</td></tr>`).join(''):'<tr><td colspan="2" class="note">No faults logged</td></tr>'}

$('#fwBtn').onclick=()=>{const file=$('#fwFile').files[0];if(!file){$('#fwMsg').textContent='Choose a .bin file first.';return}
const fd=new FormData();fd.append('firmware',file,file.name);const x=new XMLHttpRequest();const p=$('#fwProg');p.hidden=false;
x.upload.onprogress=e=>{if(e.lengthComputable)p.value=e.loaded/e.total*100};
x.onload=()=>{let ok=false;try{ok=JSON.parse(x.responseText).ok}catch(e){}$('#fwMsg').textContent=ok?'Installed. Restarting, the page reloads in 10 s.':'Install failed: '+x.responseText;
if(ok)setTimeout(()=>location.reload(),10000)};x.onerror=()=>$('#fwMsg').textContent='Upload failed. Check the connection.';
x.open('POST','/api/update');x.send(fd);$('#fwMsg').textContent='Uploading…'};
poll();
</script></body></html>)rawpage";
