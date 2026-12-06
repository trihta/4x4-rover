#pragma once
// API documentation served at http://<rover>/docs. Endpoint and code tables
// are filled from /api/openapi.json and /api/meta, which the firmware builds
// from the same tables it uses, so this page always matches the firmware.
static const char DOCS_PAGE[] = R"rawpage(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Rover API</title>
<style>
:root{--bg:#fff;--fg:#142029;--mut:#56636e;--line:#cdd4d9;--acc:#142029;--code:#eceff1}
@media(prefers-color-scheme:dark){:root{--bg:#12171b;--fg:#e6ecef;--mut:#93a0aa;--line:#2b343c;--acc:#e6ecef;--code:#1a2026}}
*{box-sizing:border-box;min-width:0}body{margin:0;background:var(--bg);color:var(--fg);font:16px/1.55 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
main{max-width:1040px;margin:0 auto;padding:24px max(16px,4vw) 60px}
h1{font-size:34px;line-height:1.1;margin:0 0 6px}h2{font-size:22px;margin:36px 0 8px;padding-top:8px;border-top:1px solid var(--line)}h3{font-size:17px;margin:20px 0 6px}
p,li{max-width:72ch}a{color:var(--acc);text-underline-offset:3px}
nav{display:flex;flex-wrap:wrap;gap:6px 14px;margin:14px 0 4px;font-size:15px}
code,pre{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:13.5px}
code{background:var(--code);padding:1px 5px;border-radius:4px;overflow-wrap:anywhere}
pre{background:var(--code);padding:12px;border-radius:8px;overflow-x:auto}
.scroll{overflow-x:auto}
table{width:100%;border-collapse:collapse;font-size:14.5px}th,td{text-align:left;vertical-align:top;padding:6px 8px;border-bottom:1px solid var(--line)}th{color:var(--mut);font-weight:600}
td.n{text-align:right;font-variant-numeric:tabular-nums;white-space:nowrap}
.lv{font-size:12.5px;font-weight:600;padding:1px 7px;border-radius:99px;border:1px solid var(--line);white-space:nowrap}
.m{font-weight:700;font-family:ui-monospace,Menlo,monospace;font-size:13px}
.note{color:var(--mut)}
</style></head><body><main>
<h1>Rover controller API</h1>
<p class="note" id="ver">Loading…</p>
<nav><a href="#access">Access</a><a href="#http">HTTP endpoints</a><a href="#live">Live data</a><a href="#udp">Pi UDP protocol</a><a href="#codes">Codes</a><a href="#console">USB console</a><a href="#hw">Interfaces</a><a href="/">Back to the rover</a></nav>

<h2 id="access">Access</h2>
<p>With no web password and no API keys set, everything is open. Once either exists, every request needs one of:</p>
<ul><li>an <b>API key</b> in the header <code>X-Api-Key: &lt;key&gt;</code> or <code>Authorization: Bearer &lt;key&gt;</code>;</li>
<li>the <b>web password</b> as HTTP basic auth with user <code>admin</code> (counts as admin).</li></ul>
<p>Levels: <b>read</b> (status, logs, settings) &lt; <b>drive</b> (also arm, drive, mode and the aux channels the Pi may switch) &lt; <b>admin</b> (everything). Create keys on the Access tab. Ten wrong attempts in a minute block that address for 5 minutes.</p>
<pre id="curl">curl -H "X-Api-Key: YOUR_KEY" http://rover.local/api/status</pre>
<p>Parameters go in the query string or as a form body (<code>application/x-www-form-urlencoded</code>). Replies are JSON unless the path ends in <code>.csv</code>.</p>

<h2 id="http">HTTP endpoints</h2>
<p class="note">Machine-readable copy: <a href="/api/openapi.json">/api/openapi.json</a> (OpenAPI 3, imports into Postman or Insomnia).</p>
<div class="scroll"><table><thead><tr><th>Method</th><th>Path</th><th>Level</th><th>Parameters</th><th>What it does</th></tr></thead><tbody id="eps"></tbody></table></div>

<h2 id="live">Live data</h2>
<p>A WebSocket pushes the same JSON as <code>GET /api/status</code> 10 times a second, to up to 3 clients:</p>
<pre id="wsx">ws://rover.local:81/ws?token=TOKEN</pre>
<p>Get a one-use token (valid 60 s) from <code>GET /api/ws-token</code>, or pass an API key of read level as <code>?key=</code>. With open access neither is needed.</p>

<h2 id="udp">Pi UDP protocol (version 4)</h2>
<p>Port <b id="udpPort">9000</b>. The full description, with every field, is <code>docs/PROTOCOL.md</code> in the firmware folder; <code>tools/rover_link.py</code> is the reference client and <code>tools/rover_sim.py</code> a simulated rover to develop against.</p>
<p>Every packet: a 24-byte header (<code>u16 magic 0x5652, u8 version 4, u8 type, u16 length, u16 seq, u32 session, u32 peer, u64 time_us</code>), the payload, an 8-byte tag (first 8 bytes of HMAC-SHA256 with the UDP secret over everything before it; zeros while signing is off) and a CRC-16/CCITT-FALSE over everything before it. Little-endian, floats IEEE-754, SI units, NaN = unknown. Any valid packet subscribes its sender for 3 s; no command for 300 ms means FAILSAFE.</p>
<div class="scroll"><table><thead><tr><th>Type</th><th>Direction</th><th>Bytes</th><th>When</th></tr></thead><tbody>
<tr><td>0x01 CMD</td><td>Pi → rover</td><td class="n">54</td><td>20-50 Hz: enable, brake, shutdown ack, side speeds (m/s or −1..1), aux and J18 outputs</td></tr>
<tr><td>0x02 PING</td><td>Pi → rover</td><td class="n">42</td><td>about 1 Hz: subscribe, clock, ask for the configuration</td></tr>
<tr><td>0x03 ACTION</td><td>Pi → rover</td><td class="n">46</td><td>shutdown, restart, beep, reset odometry, set or clear home</td></tr>
<tr><td>0x10 TELEM</td><td>rover → Pi</td><td class="n">434</td><td>50 Hz: state, why the Pi can't drive, wheels, odometry, IMU, compass, GNSS, battery, inputs, outputs</td></tr>
<tr><td>0x11 CONFIG</td><td>rover → Pi</td><td class="n">370</td><td>on subscribe, on change, every 5 s, on request: wheel size, top speed, ramps, limits, aux names</td></tr>
<tr><td>0x12 EVENT</td><td>rover → Pi</td><td class="n">158</td><td>each event log line</td></tr>
<tr><td>0x13 ACK / 0x14 NACK</td><td>rover → Pi</td><td class="n">42</td><td>answer to an action / a packet was refused, with the reason</td></tr>
</tbody></table></div>

<h2 id="codes">Codes</h2>
<div class="scroll"><table><thead><tr><th>Code</th><th>States</th><th>Sources</th><th>Modes</th></tr></thead><tbody id="codes1"></tbody></table></div>
<h3>Fault bits</h3>
<div class="scroll"><table><thead><tr><th>Bit</th><th>Mask</th><th>Fault</th></tr></thead><tbody id="faults"></tbody></table></div>
<h3>Aux channels</h3>
<div class="scroll"><table><thead><tr><th>Channel</th><th>Bit</th><th>Name now</th><th>Pi may switch</th></tr></thead><tbody id="aux"></tbody></table></div>
<p class="note">Channel 0 is the motor contactor and 1 the Raspberry Pi: the Pi and drive keys can never switch these.</p>

<h2 id="console">USB console</h2>
<p>115200 baud (for example <code>tio /dev/ttyACM0</code>). Status prints once a second. Commands:</p>
<div class="scroll"><table><tbody>
<tr><td><code>status</code></td><td>State, battery and faults</td></tr>
<tr><td><code>net show</code></td><td>Network status and addresses</td></tr>
<tr><td><code>net reset</code></td><td>Network settings back to the defaults: Ethernet 192.168.50.10, hotspot Rover-XXXX / MyRobot123!</td></tr>
<tr><td><code>wifi</code></td><td>Hotspot name and password</td></tr>
<tr><td><code>access reset</code></td><td>Remove the web password and all API keys</td></tr>
<tr><td><code>restart</code></td><td>Restart the controller</td></tr>
</tbody></table></div>

<h2 id="hw">Interfaces</h2>
<div class="scroll"><table><thead><tr><th>Interface</th><th>Where</th><th>Notes</th></tr></thead><tbody>
<tr><td>GNSS module</td><td>Carrier J10: pin 2 ← module TX, pin 3 GND; power from J18 pin 19 (5 V) or pin 1 (3.3 V)</td><td>Settings › Power › J10 = GNSS module, then restart. NMEA at 4800-115200 baud, found automatically.</td></tr>
<tr><td>Pololu power switch</td><td>Carrier J10: pin 1 A, pin 2 OFF, pin 3 GND</td><td>J10 = Pololu. The OFF pulse is refused if anything drives pin 2.</td></tr>
<tr><td>Xbox Wireless Controller</td><td>Bluetooth LE</td><td>Drive tab › Pair. Standalone mode only; hold LB to drive.</td></tr>
<tr><td>RC receiver (i-BUS)</td><td>Carrier J8</td><td>CH1 steering, CH2 throttle, CH5 arm, CH6 override, CH7 light bar</td></tr>
<tr><td>microSD card</td><td>Slot on the ESP32 board</td><td>FAT32, 4-32 GB. Settings › Logging. Files in /rover/&lt;day&gt;/.</td></tr>
<tr><td>Expansion</td><td>Carrier J18 (16 digital), J19 (4 analog 0-3.3 V)</td><td>GET /api/status fields <code>exp</code> and <code>an</code>; POST /api/exp</td></tr>
</tbody></table></div>
<script>
{
const $=s=>document.querySelector(s);const esc=s=>String(s).replace(/[&<>]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]));
const host=location.host;$('#curl').textContent='curl -H "X-Api-Key: YOUR_KEY" http://'+host+'/api/status\ncurl -H "X-Api-Key: YOUR_KEY" -d "name=LiDAR&on=1" http://'+host+'/api/aux';
Promise.all([fetch('/api/openapi.json').then(r=>r.json()),fetch('/api/meta').then(r=>r.json())]).then(([A,M])=>{
$('#ver').textContent='Firmware '+M.fw+' · '+M.name+'.local · web port '+M.httpPort;
$('#udpPort').textContent=M.udpPort;$('#wsx').textContent='ws://'+location.hostname+':'+M.wsPort+'/ws?token=TOKEN';
const rows=[];for(const [p,ms] of Object.entries(A.paths))for(const [m,o] of Object.entries(ms))
rows.push(`<tr><td class="m">${m.toUpperCase()}</td><td><code>${esc(p)}</code></td><td><span class="lv">${o['x-level']}</span></td><td>${o.parameters.map(x=>`<code>${esc(x.name)}</code> ${esc(x.description)}`).join('<br>')||'–'}</td><td>${esc(o.summary)}</td></tr>`);
$('#eps').innerHTML=rows.join('');
const n=Math.max(M.states.length,M.sources.length,M.modes.length);let h='';for(let i=0;i<n;i++)h+=`<tr><td class="n">${i}</td><td>${M.states[i]||''}</td><td>${M.sources[i]||''}</td><td>${M.modes[i]||''}</td></tr>`;$('#codes1').innerHTML=h;
$('#faults').innerHTML=M.faults.map((f,i)=>`<tr><td class="n">${i}</td><td><code>0x${(2**i).toString(16).toUpperCase().padStart(8,'0')}</code></td><td>${esc(f)}</td></tr>`).join('');
$('#aux').innerHTML=M.aux.map(a=>`<tr><td class="n">${a.ch}</td><td><code>0x${(1<<a.ch).toString(16).toUpperCase().padStart(2,'0')}</code></td><td>${esc(a.name)}</td><td>${a.pi?'yes':'no'}</td></tr>`).join('');
}).catch(e=>{$('#ver').textContent='Could not load the live tables: '+e})
}
</script></main></body></html>)rawpage";
