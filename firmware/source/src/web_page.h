#pragma once
// The web page served at http://<rover>/  (plain HTML, CSS and JS, no CDN).
// Map tiles come from OpenStreetMap only when the phone or laptop has internet.
static const char WEB_PAGE[] = R"rawpage(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Rover control</title>
<style>
:root{--bg:#eceff1;--card:#fff;--fg:#142029;--mut:#56636e;--line:#cdd4d9;--acc:#142029;--ok:#18803a;--warn:#b86e00;--bad:#c62d24;--knob:#142029;--plate:#142029;--pad:max(14px,env(safe-area-inset-left))}
@media(prefers-color-scheme:dark){:root{--bg:#12171b;--card:#1a2026;--fg:#e6ecef;--mut:#93a0aa;--line:#2b343c;--acc:#e6ecef;--ok:#4cc36a;--warn:#f0a43a;--bad:#f06257;--knob:#e6ecef;--plate:#252e36}}
*{box-sizing:border-box;min-width:0}body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,"Noto Sans",sans-serif;padding:0 var(--pad) 48px}
header{position:sticky;top:0;z-index:5;margin:0 calc(-1*var(--pad)) 10px;padding:10px var(--pad);display:flex;align-items:center;gap:6px 14px;flex-wrap:wrap;background:var(--plate);color:#fff;transition:background-color .3s}
header.p-ok{background:var(--ok)}header.p-bad{background:var(--bad)}header.p-warn{background:var(--warn)}
@media(prefers-color-scheme:dark){header.p-ok,header.p-bad,header.p-warn{color:#0d1114}}
header .nm{font-size:17px;font-weight:700;letter-spacing:.01em}
#state{font-size:17px;font-weight:600}#modeTag{opacity:.8}
header a{color:inherit;opacity:.8;font-size:14px}
@media(max-width:640px){header .wide{display:none}}
footer{margin-top:28px;padding-top:12px;border-top:1px solid var(--line);color:var(--mut);font-size:14px;display:flex;gap:16px;flex-wrap:wrap}
.batt{margin-left:auto;display:flex;align-items:center;gap:8px;font-variant-numeric:tabular-nums}
.gauge{width:64px;height:12px;border:2px solid currentColor;border-radius:3px;position:relative;opacity:.9}
.gauge::after{content:"";position:absolute;right:-5px;top:2px;width:3px;height:4px;background:currentColor;border-radius:0 1px 1px 0}
#batBar{display:block;height:100%;width:0;background:currentColor;transition:width .4s}
a{color:var(--fg);text-underline-offset:3px}
.pill{padding:3px 10px;border-radius:4px;font-weight:600;font-size:13px;background:var(--line);white-space:nowrap}
.pill.ok{background:var(--ok);color:#fff}.pill.bad{background:var(--bad);color:#fff}.pill.warn{background:var(--warn);color:#fff}
nav{display:flex;gap:2px;overflow-x:auto;border-bottom:1px solid var(--line);margin-bottom:16px;scrollbar-width:none}
nav button{flex:none;background:none;border:0;border-bottom:3px solid transparent;color:var(--mut);padding:10px 11px;font:inherit;font-size:15px;cursor:pointer;white-space:nowrap}
nav button:hover{color:var(--fg)}
nav button.on{color:var(--fg);border-color:var(--fg);font-weight:650}
.banner{border-radius:6px;padding:10px 14px;margin-bottom:12px;display:flex;gap:10px;flex-wrap:wrap;align-items:center}
.banner.bad{background:color-mix(in srgb,var(--bad) 16%,var(--card));border:1px solid var(--bad)}
.banner.warn{background:color-mix(in srgb,var(--warn) 18%,var(--card));border:1px solid var(--warn)}
.sysg{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,135px),1fr));gap:6px}
.si{padding:7px 10px 8px 12px;border-radius:4px;min-width:0;background:var(--bg);border-left:5px solid var(--line)}
.si b{display:block;font-weight:650;font-size:14px}.si span{display:block;color:var(--mut);font-size:12.5px;overflow-wrap:anywhere;line-height:1.35}
.si.s-ok{border-left-color:var(--ok)}
.si.s-warn{background:color-mix(in srgb,var(--warn) 22%,var(--card));border-left-color:var(--warn)}
.si.s-bad{background:var(--bad);border-left-color:var(--bad);color:#fff}.si.s-bad span{color:#fff;opacity:.9}
@media(prefers-color-scheme:dark){.si.s-bad,.si.s-bad span{color:#0d1114}}
.si.s-off{background:none;border:1px dashed var(--line);border-left-width:5px}.si.s-off b{color:var(--mut);font-weight:600}
.lg{display:inline-block;width:14px;height:12px;border-radius:2px;margin:0 5px -1px 12px;background:var(--bg);border-left:4px solid var(--ok)}
.lg.w{background:color-mix(in srgb,var(--warn) 22%,var(--card));border-color:var(--warn)}.lg.b{background:var(--bad);border-color:var(--bad)}.lg.o{background:none;border:1px dashed var(--line);border-left:4px solid var(--line)}
.lg:first-child{margin-left:0}
.dot{width:11px;height:11px;border-radius:50%;margin-top:4px;flex:none;background:var(--mut);opacity:.5}
.dot.ok{background:var(--ok);opacity:1}.dot.warn{background:var(--warn);opacity:1}.dot.bad{background:var(--bad);opacity:1}
.card .ctl{display:flex;gap:6px;flex-wrap:wrap;margin:-4px 0 10px;padding-bottom:8px;border-bottom:1px dashed var(--line)}
.card .ctl .b{padding:5px 10px;min-height:0}
#sGrid.editing .card{outline:2px dashed var(--acc);outline-offset:-2px}
table.live td,table.live th{padding:4px 6px;font-variant-numeric:tabular-nums}table.live td:nth-child(n+2){text-align:right;white-space:nowrap}
table.live td.mm{font-size:12.5px;color:var(--mut);line-height:1.3}table.live tr.g td{font-weight:600;padding-top:12px;color:var(--mut);text-align:left}table.live td.yes{color:var(--ok)}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,280px),1fr));gap:12px}
.card{background:var(--card);border:1px solid var(--line);border-radius:6px;padding:14px 16px}
.card h2{font-size:16px;margin:0 0 10px;font-weight:650;letter-spacing:-.005em}
.big{font-size:30px;font-weight:700;font-variant-numeric:tabular-nums;letter-spacing:-.01em;line-height:1.15;margin-bottom:4px}
table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}td,th{padding:5px 6px;text-align:right;border-bottom:1px solid var(--line)}td:first-child,th:first-child{text-align:left}th{color:var(--mut);font-weight:500;font-size:13px}
.kv{display:flex;justify-content:space-between;gap:8px;padding:2px 0}.kv span:last-child{font-variant-numeric:tabular-nums;font-weight:550;text-align:right}
.faults span{display:inline-block;margin:2px 4px 2px 0;padding:2px 8px;border-radius:6px;background:color-mix(in srgb,var(--bad) 15%,transparent);color:var(--bad);font-size:13px}
button.b,a.b{font:inherit;font-weight:600;padding:10px 16px;border-radius:6px;border:1px solid var(--line);background:var(--card);color:var(--fg);cursor:pointer;text-decoration:none;display:inline-flex;align-items:center;min-height:44px}
button.b:hover,a.b:hover{border-color:var(--mut)}
button.b.p,a.b.p{background:var(--fg);border-color:var(--fg);color:var(--card)}button.b.d{background:var(--bad);border-color:var(--bad);color:#fff}
button.b:disabled{opacity:.5;cursor:default}
button:focus-visible,a:focus-visible,input:focus-visible,select:focus-visible{outline:3px solid var(--fg);outline-offset:2px}
header a:focus-visible{outline-color:currentColor}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
#joy{width:min(78vw,300px);aspect-ratio:1;border-radius:50%;border:2px solid var(--line);background:linear-gradient(var(--line),var(--line)) center/1px 100% no-repeat,linear-gradient(var(--line),var(--line)) center/100% 1px no-repeat,radial-gradient(circle,transparent 0 31%,var(--line) 31% calc(31% + 1px),transparent calc(31% + 1px)),var(--bg);position:relative;touch-action:none;margin:16px auto}
#knob{width:68px;height:68px;border-radius:50%;background:var(--knob);box-shadow:0 0 0 6px color-mix(in srgb,var(--knob) 18%,transparent);position:absolute;left:50%;top:50%;transform:translate(-50%,-50%);pointer-events:none}
.note{color:var(--mut);font-size:14px}
.sw{display:flex;justify-content:space-between;align-items:center;padding:8px 0;border-bottom:1px solid var(--line)}
.tog{width:52px;height:30px;border-radius:99px;border:0;background:var(--line);position:relative;cursor:pointer;flex:none}
.tog::after{content:"";position:absolute;width:24px;height:24px;border-radius:50%;background:#fff;top:3px;left:3px;transition:left .15s}
.tog.on{background:var(--ok)}.tog.on::after{left:25px}
label.f{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:6px 0;border-bottom:1px solid var(--line)}
input,select{font:inherit;font-size:16px;padding:6px 8px;border-radius:6px;border:1px solid var(--line);background:var(--bg);color:var(--fg)}
label.f input[type=number],label.f input[type=password],label.f input[type=text],label.f select{width:min(190px,50vw)}
label.f input[type=number]{text-align:right}
input[type=checkbox]{width:22px;height:22px;accent-color:var(--acc)}
.aux td{text-align:center}.aux td:first-child{text-align:left}#otTable td,#otTable th{text-align:left}#otTable td:nth-child(5){min-width:12em}.aux input[type=text]{width:100%;min-width:110px}
[hidden]{display:none!important}
#mapC{width:100%;height:min(62vh,520px);border-radius:6px;border:1px solid var(--line);touch-action:none;display:block;background:var(--card)}
#dbgOut{height:min(60vh,520px);overflow:auto;background:var(--bg);border:1px solid var(--line);border-radius:8px;padding:8px;margin:0;white-space:pre;font-size:12px;line-height:1.45}
code,.mono{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:13px;overflow-wrap:anywhere}
.keybox{padding:10px;border-radius:6px;background:var(--bg);border:1px dashed var(--fg);margin-top:8px}
details summary{cursor:pointer;color:var(--mut);margin-top:8px}
progress{width:100%}
input[type=file]{max-width:100%}
@media(max-width:600px){.aux thead{display:none}.aux tr{display:grid;grid-template-columns:1fr 1fr;gap:6px 10px;padding:10px 0;border-bottom:1px solid var(--line)}
.aux td{border:0;padding:0;text-align:left;display:flex;align-items:center;gap:8px}.aux td:first-child{grid-column:1/-1}
.aux td[data-l]::before{content:attr(data-l);color:var(--mut);font-size:13px;flex:1}}
@media(prefers-reduced-motion:reduce){.tog::after,header,#batBar{transition:none}}
</style></head><body>
<header id="plate"><span class="nm">Rover</span><span id="state">…</span><span id="modeTag"></span><a href="/docs" target="_blank" class="wide">API docs</a><span class="batt"><span id="bat"></span><span class="gauge" aria-hidden="true"><span id="batBar"></span></span></span></header>
<div id="bannerOpen" class="banner bad" hidden><b>Open access.</b><span>No web password and no API keys are set: anyone on this network can drive the rover.</span><button class="b" data-go="access">Set a password</button></div>
<div id="bannerNet" class="banner warn" hidden><b>Testing network settings.</b><span id="netLeft"></span><button class="b p" id="netKeepB">Keep</button><button class="b" id="netRevertB">Go back now</button></div>
<div id="bannerJ10" class="banner bad" hidden><b>J10 mismatch.</b><span>J10 is set to Pololu, but something is driving its pin (a GNSS module?). The Pololu OFF pulse is blocked. Check Settings › Power.</span></div>
<nav>
<button data-t="status" class="on">Status</button><button data-t="drive">Drive</button><button data-t="power">Power</button>
<button data-t="map">Map</button><button data-t="settings">Settings</button><button data-t="network">Network</button>
<button data-t="log">Log</button><button data-t="debug">Debug</button><button data-t="access">Access</button><button data-t="fw">Firmware</button>
</nav>

<section id="status"><div class="grid" id="sGrid">
<div class="card" data-card="sys"><h2>System</h2><div class="sysg" id="sysg"></div>
<p class="note" style="margin:10px 0 0"><span class="lg"></span>working <span class="lg w"></span>warning <span class="lg b"></span>fault <span class="lg o"></span>off or not fitted</p></div>
<div class="card" data-card="pos"><h2>Position</h2><div class="big" id="pPos" style="font-size:20px;overflow-wrap:anywhere;user-select:all">–</div><div class="note" id="pDms"></div>
<div class="kv"><span>Fix</span><span id="pFix">–</span></div><div class="kv"><span>Altitude</span><span id="pAlt">–</span></div>
<div class="kv"><span>Speed</span><span id="pSp">–</span></div><div class="kv"><span>Heading</span><span id="pHdg">–</span></div>
<div class="row" style="margin-top:10px"><button class="b" id="pCopy">Copy</button><a class="b" id="pOsm" target="_blank" rel="noopener">OpenStreetMap</a><a class="b" id="pGm" target="_blank" rel="noopener">Google Maps</a></div></div>
<div class="card" data-card="bat"><h2>Battery</h2><div class="big" id="sV">–</div>
<div class="kv"><span>Current</span><span id="sI">–</span></div><div class="kv"><span>Power</span><span id="sP">–</span></div>
<div class="kv"><span>State of charge</span><span id="sSoc">–</span></div><div class="kv"><span>Used since power-up</span><span id="sUsed">–</span></div></div>
<div class="card" data-card="drv"><h2>Drive</h2><table><thead><tr><th>Wheel</th><th>Duty</th><th>Pulses/s</th></tr></thead><tbody id="wheels"></tbody></table>
<div class="kv"><span>Source</span><span id="sSrc">–</span></div></div>
<div class="card" data-card="sen"><h2>Sensors and links</h2><div class="kv"><span>Controllers L / R</span><span id="sTc">–</span></div>
<div class="kv"><span>Battery / ambient</span><span id="sTb">–</span></div><div class="kv"><span>Roll / pitch</span><span id="sTilt">–</span></div><div class="kv"><span>Heading</span><span id="sHdg">–</span></div>
<div class="kv"><span>RC link</span><span id="sRc">–</span></div><div class="kv"><span>Ethernet / Wi-Fi joined</span><span id="sEth">–</span></div>
<div class="kv"><span>Gamepad</span><span id="sPad">–</span></div><div class="kv"><span>GNSS</span><span id="sGnss">–</span></div>
<div class="kv"><span>Log storage</span><span id="sLog">–</span></div>
<div class="kv"><span>Uptime</span><span id="sUp">–</span></div><div class="kv"><span>Firmware</span><span id="sFw">–</span></div></div>
<div class="card" data-card="flt"><h2>Faults</h2><div class="faults" id="sF"></div></div>
<div class="card" data-card="cmp" hidden><h2>Compass</h2><div class="row" style="align-items:center;gap:16px">
<svg viewBox="-55 -55 110 110" width="96" height="96" style="flex:none"><circle r="48" fill="none" stroke="var(--line)" stroke-width="2"/>
<g fill="var(--mut)" font-size="12" text-anchor="middle" dominant-baseline="central"><text y="-38">N</text><text x="38">E</text><text y="38">S</text><text x="-38">W</text></g>
<g id="sNeedle"><path d="M0 -30 L7 6 L0 2 L-7 6 Z" fill="var(--acc)"/><path d="M0 30 L5 10 L-5 10 Z" fill="var(--line)"/></g></svg>
<div><div class="big" id="sCmp">–</div><div class="note" id="sCmpN"></div></div></div></div>
</div>
<div id="layEditBox" class="card" hidden style="margin-top:12px"><h2>Customize the Status tab</h2>
<p class="note" style="margin-top:0">Move cards with the arrows, make them full width or normal, remove the ones you don't need. Saved on the rover, so every phone and computer sees the same layout.</p>
<div class="row" id="layAdd"></div>
<div class="row" style="margin-top:10px"><button class="b p" id="layDone">Save</button><button class="b" id="layCancel">Cancel</button><button class="b" id="layReset">Default layout</button></div><p class="note" id="layMsg"></p></div>
<div class="row" style="margin-top:12px" id="layBar"><button class="b" id="layEdit">Customize this page</button></div>
</section>

<section id="drive" hidden><div class="grid">
<div class="card">
<p class="note" id="dNote"></p>
<div class="row" id="modeRow" hidden><span>Mode</span><button class="b" data-m="0">Standalone</button><button class="b" data-m="1">RC</button><button class="b" data-m="2">Pi</button></div>
<div class="row" style="margin-top:10px"><button class="b p" id="arm">Arm</button><button class="b d" id="disarm">Disarm</button><span id="dState" class="note"></span></div>
<div class="row" id="lvlRow" style="margin-top:10px"><span>Speed</span><button class="b" data-l="0.25">Slow</button><button class="b" data-l="0.5">Normal</button><button class="b" data-l="1">Fast</button><span id="inSrc" class="note"></span></div>
<div id="joy"><div id="knob"></div></div>
<p class="note" style="text-align:center">Hold and drag to drive, let go to stop. Leaving this tab stops and disarms.</p>
<p class="note"><b>Keyboard:</b> W A S D or arrows to drive, hold <b>Shift</b> for full speed, hold <b>Space</b> to brake, <b>1 2 3</b> pick the speed. Letting go of the keys rolls to a stop. The rover ramps the speed up and down itself, so tapping keys can't jerk it.</p>
</div>
<div class="card"><h2>Gamepad</h2><div id="padInfo" class="note">…</div>
<div class="row" style="margin-top:10px"><button class="b p" id="padPair">Pair gamepad</button><button class="b" id="padForget">Forget</button></div>
<p class="note">Xbox Wireless Controller. Click Pair, then hold the pad's pair button until the Xbox logo flashes fast.<br>
Standalone mode: left stick throttle, right stick steering, <b>hold LB to drive</b>, hold A 1 s to arm, B disarms, X light bar, Y slow mode, RT boost.</p>
<h2 style="margin-top:14px">Gamepad or joystick on this computer</h2><div id="bpadInfo" class="note">Plug it in (USB or Bluetooth to the laptop) and press a button.</div>
<p class="note">Read by this browser, sent like the on-screen joystick. Gamepad: left stick throttle, right stick steering, <b>hold LB to drive</b>, RT boost to full, B brakes, Start arms, Back disarms. Joystick: stick drives, <b>hold the trigger to drive</b>. The speed buttons set the normal limit.</p></div>
<div class="card" style="grid-column:1/-1"><h2>Output test</h2>
<p class="note">Sets the motor driver signals on J3–J6 to fixed values, for measuring. Only while disarmed. PWM 100 % = the Max duty setting (motor voltage cap included); it ramps up over 2 s. The rover keeps it safe: a brake that is on holds that side's PWM at 0, a direction change waits until that side is at 0 and still, and the E-stop, tilt and battery or temperature limits still stop everything. With a battery, a wheel that gets PWM but sends no speed pulses is stopped; set it to 0 to try again. Stops on its own 1 s after this page stops sending (Stop, Disarm, another tab, a locked phone).</p>
<div style="overflow-x:auto"><table class="aux" id="otTable"><thead><tr><th>Output</th><th>Pin</th><th>Set</th><th>Now</th><th>Note</th></tr></thead><tbody>
<tr><td>PWM front left (J3)</td><td data-l="Pin">J3-1</td><td data-l="Set"><input type="number" class="otP" data-w="0" min="0" max="100" step="5" value="0" style="width:5em"> %</td><td data-l="Now" id="otA0">–</td><td data-l="Note" class="note" id="otN0"></td></tr>
<tr><td>PWM rear left (J4)</td><td data-l="Pin">J4-1</td><td data-l="Set"><input type="number" class="otP" data-w="1" min="0" max="100" step="5" value="0" style="width:5em"> %</td><td data-l="Now" id="otA1">–</td><td data-l="Note" class="note" id="otN1"></td></tr>
<tr><td>PWM front right (J5)</td><td data-l="Pin">J5-1</td><td data-l="Set"><input type="number" class="otP" data-w="2" min="0" max="100" step="5" value="0" style="width:5em"> %</td><td data-l="Now" id="otA2">–</td><td data-l="Note" class="note" id="otN2"></td></tr>
<tr><td>PWM rear right (J6)</td><td data-l="Pin">J6-1</td><td data-l="Set"><input type="number" class="otP" data-w="3" min="0" max="100" step="5" value="0" style="width:5em"> %</td><td data-l="Now" id="otA3">–</td><td data-l="Note" class="note" id="otN3"></td></tr>
<tr><td>Direction left</td><td data-l="Pin">J3-4, J4-4</td><td data-l="Set"><select class="otR" data-s="0"><option value="0">Forward</option><option value="1">Reverse</option></select></td><td data-l="Now" id="otD0">–</td><td data-l="Note" class="note" id="otM0"></td></tr>
<tr><td>Direction right</td><td data-l="Pin">J5-4, J6-4</td><td data-l="Set"><select class="otR" data-s="1"><option value="0">Forward</option><option value="1">Reverse</option></select></td><td data-l="Now" id="otD1">–</td><td data-l="Note" class="note" id="otM1"></td></tr>
<tr><td>Brake left</td><td data-l="Pin">J3-5, J4-5</td><td data-l="Set"><select class="otB" data-s="0"><option value="1">On</option><option value="0">Off</option></select></td><td data-l="Now" id="otB0">–</td><td data-l="Note" class="note"></td></tr>
<tr><td>Brake right</td><td data-l="Pin">J5-5, J6-5</td><td data-l="Set"><select class="otB" data-s="1"><option value="1">On</option><option value="0">Off</option></select></td><td data-l="Now" id="otB1">–</td><td data-l="Note" class="note"></td></tr>
</tbody></table></div>
<div class="row" style="margin-top:10px"><button class="b p" id="otGo">Start test</button><button class="b d" id="otStop">Stop</button><button class="b" id="otZero">All safe (PWM 0, brakes on)</button><span id="otState" class="note"></span></div>
</div>
</div></section>

<section id="power" hidden><div class="grid">
<div class="card" style="grid-column:1/-1"><h2>Aux outputs</h2>
<div style="overflow-x:auto"><table class="aux"><thead><tr><th>Name</th><th>On</th><th>On at power-up</th><th>Pi may switch</th><th>Off at battery cutoff</th></tr></thead><tbody id="auxRows"></tbody></table></div>
<p class="note">Channel 0 (motor contactor) and 1 (Raspberry Pi) keep their safety roles: the Pi can't switch them, and they don't follow the cutoff setting.</p>
<div class="row"><button class="b p" id="auxSave">Save names and options</button><span id="auxMsg" class="note"></span></div></div>
<div class="card" id="expCard" hidden><h2>Expansion (J18, J19)</h2>
<p class="note">Analog in AN0-AN3 (0-3.3 V)</p><div class="row" id="anRow"></div>
<p class="note" style="margin-top:10px">J18 pins: filled = high. Pins set as outputs in Settings › Expansion can be switched here.</p>
<div id="expPins" style="display:grid;grid-template-columns:repeat(8,1fr);gap:4px;margin-top:6px"></div></div>
<div class="card"><h2>Shutdown</h2><p class="note">Stops the rover, tells the Pi to power off, opens the contactor and saves the logs. With the 1-0-2 switch the display then shows "safe to switch off".</p>
<button class="b d" id="sdBtn">Shut down</button></div>
</div></section>

<section id="map" hidden><div class="card">
<div class="row" style="margin-bottom:8px"><span id="gInfo" class="note">…</span></div>
<canvas id="mapC"></canvas>
<div class="row" style="margin-top:8px">
<button class="b" id="mCenter">Centre on rover</button><button class="b" id="mZin">+</button><button class="b" id="mZout">−</button>
<label class="row note"><input type="checkbox" id="mTiles" checked> Map background (needs internet)</label></div>
<div class="row" style="margin-top:8px">
<button class="b" id="hHere">Set home at the rover</button><button class="b" id="hClear">Clear home</button>
<button class="b" id="fDraw">Draw geofence</button><button class="b p" id="fSave" hidden>Save geofence</button><button class="b" id="fUndo" hidden>Undo corner</button><button class="b" id="fCancel" hidden>Cancel</button><button class="b" id="fClear">Clear geofence</button></div>
<p class="note" id="mNote">Drag to move, wheel or +/− to zoom. Geofence: click Draw, then click 3 to 16 corners on the map. What leaving it does is set in Settings › GNSS.</p>
<p class="note">Map data © <a href="https://www.openstreetmap.org/copyright" target="_blank">OpenStreetMap</a> contributors.</p>
</div>
<div class="card"><h2>Compass</h2>
<div class="row" style="align-items:center;gap:16px"><svg id="cDial" viewBox="-55 -55 110 110" width="120" height="120" style="flex:none">
<circle r="48" fill="none" stroke="var(--line)" stroke-width="2"/>
<g fill="var(--mut)" font-size="12" text-anchor="middle" dominant-baseline="central"><text y="-38">N</text><text x="38">E</text><text y="38">S</text><text x="-38">W</text></g>
<g id="cNeedle"><path d="M0 -30 L7 6 L0 2 L-7 6 Z" fill="var(--acc)"/><path d="M0 30 L5 10 L-5 10 Z" fill="var(--line)"/></g></svg>
<div><div class="big" id="cHead">–</div><div id="cInfo" class="note"></div></div></div>
<div class="row" style="margin-top:10px"><button class="b p" id="cStart">Calibrate</button><button class="b p" id="cFinish" hidden>Finish</button><button class="b" id="cCancel" hidden>Cancel</button><button class="b" id="cClear">Clear calibration</button></div>
<p class="note" id="cMsg"></p>
<p class="note"><b>Calibrate</b> once it is mounted: click Calibrate, turn the rover slowly through one or two full circles on level ground, then Finish. On the bench, turn the module flat on the table, away from steel, magnets and the laptop. <b>Check:</b> point the rover (or the arrow) north with a phone compass: the heading should read about 0°, and turning right should make it go up. If it goes down, tick Settings › Compass › upside down. Mounting and declination are in Settings › Compass.</p></div>
</section>

<section id="settings" hidden><div class="card"><form id="setForm" onsubmit="return false"></form>
<div class="row" style="margin-top:12px"><button class="b p" id="saveSet">Save settings</button><button class="b" id="restartB">Restart controller</button><span id="setMsg" class="note"></span></div></div></section>

<section id="network" hidden><div class="grid">
<div class="card"><h2>Now</h2><div id="netNow" class="note">…</div></div>
<div class="card" style="grid-column:1/-1"><h2>Network settings</h2><form id="netForm" onsubmit="return false"></form>
<div class="row" style="margin-top:12px"><button class="b p" id="netTestB">Test these settings</button><span id="netMsg" class="note"></span></div>
<p class="note">Test applies them for 2 minutes. Click Keep in the yellow bar to save them; if you can't reach the rover any more, wait 2 minutes and it goes back by itself. If the address changes, open the new one (or http://name.local) and click Keep there. Lost for good: hold the panel button 10 s while switching on, or type <code>net reset</code> on the USB console.</p></div>
</div></section>

<section id="log" hidden><div class="grid">
<div class="card"><h2>Counters</h2><div id="counters"></div></div>
<div class="card"><h2>Storage</h2><div id="storage"></div>
<div class="row" style="margin-top:8px"><button class="b" id="cardEject">Eject SD card</button><button class="b" id="cardMount">Mount SD card</button></div>
<p class="note">Choose internal flash, SD card or both in Settings › Logging. The card can be FAT32 or exFAT. Eject before pulling the card out.</p></div>
<div class="card"><h2>Download</h2>
<div class="row"><a class="b p" href="/api/support">Support bundle</a><a class="b" href="/api/log/events.csv">Events</a></div>
<div class="row" style="margin-top:8px"><a class="b" href="/api/log/telemetry.csv?minutes=60">Telemetry, last hour</a><a class="b" href="/api/log/telemetry.csv?minutes=0">Telemetry, all</a></div>
<p class="note">Something went wrong? Send the support bundle: it holds the settings (no passwords), events, the last 10 minutes and the crash captures.</p></div>
<div class="card"><h2>Crash captures</h2><p class="note">The 60 s before each serious fault, 50 times a second.</p><div id="crashes"></div></div>
<div class="card"><h2>Last faults</h2><table><thead><tr><th>Work time</th><th>Fault</th></tr></thead><tbody id="logRows"></tbody></table></div>
<div class="card"><h2>Files</h2><details><summary>Internal flash</summary><div id="filesInt"></div></details>
<details><summary>SD card</summary><div id="filesCard"></div></details>
<div class="row" style="margin-top:10px"><button class="b d" id="logClear">Clear internal logs</button></div></div>
</div></section>

<section id="debug" hidden><div class="card">
<div class="row" id="dbgTabs"><button class="b" data-ch="live">Live data</button><button class="b" data-ch="sys">System</button><button class="b p" data-ch="con">Console</button><button class="b" data-ch="pi">Pi link</button><button class="b" data-ch="gnss">GNSS</button><button class="b" data-ch="i2c">I2C</button><button class="b" data-ch="rc">RC receiver</button></div>
<p class="note" id="dbgNote"></p><div id="dbgState" class="banner" hidden></div>
<div id="sysView" hidden></div>
<div id="liveView" hidden><div class="row" style="margin:6px 0"><input id="liveQ" placeholder="Filter, e.g. gnss or temp" style="flex:1;min-width:140px">
<button class="b" id="liveFreeze">Freeze</button><button class="b" id="liveReset">Reset min/max</button><button class="b" id="liveCsv">Download</button></div>
<div style="overflow-x:auto"><table class="live"><thead><tr><th>Value</th><th style="text-align:right">Now</th><th style="text-align:right">Min / max</th></tr></thead><tbody id="liveBody"></tbody></table></div></div>
<div class="row" style="margin:6px 0" id="dbgCtl"><button class="b" id="dbgPause">Pause</button><button class="b" id="dbgClear">Clear view</button><a class="b" id="dbgDl" href="/api/debug/text?ch=con">Download</a><button class="b" id="i2cScan" hidden>Scan the bus</button></div>
<div id="i2cTable"></div>
<pre id="dbgOut" class="mono" aria-live="off"></pre></div></section>

<section id="access" hidden><div class="grid">
<div class="card"><h2>Web password</h2><p class="note" id="passState"></p>
<label class="f"><span>New password (user admin)</span><input type="password" id="newPass" autocomplete="new-password" maxlength="23"></label>
<div class="row" style="margin-top:10px"><button class="b p" id="passSet">Set password</button><button class="b" id="passDel">Remove password</button></div>
<p class="note">The browser asks for it once. Lost it: type <code>access reset</code> on the USB console.</p></div>
<div class="card" style="grid-column:1/-1"><h2>API keys</h2>
<div style="overflow-x:auto"><table><thead><tr><th>Name</th><th>Level</th><th>Last used</th><th></th></tr></thead><tbody id="keyRows"></tbody></table></div>
<div class="row" style="margin-top:10px"><input id="keyName" placeholder="Name, e.g. pi" maxlength="15">
<select id="keyLevel"><option value="read">Read</option><option value="drive" selected>Drive</option><option value="admin">Admin</option></select>
<button class="b p" id="keyNew">Create key</button></div><div id="keyShow"></div>
<p class="note">Read: status, logs, settings. Drive: read, plus arm, drive, mode and the aux channels the Pi may switch. Admin: everything. Programs send the key as the header <code>X-Api-Key</code>. Up to 8 keys.</p></div>
<div class="card"><h2>Pi link (UDP)</h2><p class="note">The Pi's drive commands come over UDP. They can be signed with a secret (protocol v3), for when they travel over Wi-Fi.</p>
<div class="row"><button class="b" id="udpShow">Show secret</button><button class="b" id="udpNew">New secret</button></div><div id="udpBox"></div>
<label class="f" style="margin-top:10px"><span><input type="checkbox" id="udpKey"> Pi commands must be signed with the secret</span></label>
<p class="note" id="udpKeyMsg">Run <code>rover_link.py --secret &lt;secret&gt;</code> on the Pi before you turn this on, or the Pi can't drive.</p></div>
</div></section>

<section id="fw" hidden><div class="card"><h2>Firmware update</h2>
<p class="note">Choose the firmware .bin made for web updates. The rover stops while it installs, then restarts.</p>
<input type="file" id="fwFile" accept=".bin"><div class="row" style="margin-top:10px"><button class="b p" id="fwBtn">Install</button></div>
<progress id="fwProg" value="0" max="100" hidden></progress><p id="fwMsg" class="note"></p></div></section>

<footer><a href="/docs" target="_blank">API docs</a><span id="fwFoot"></span></footer>
<script>
{
const $=s=>document.querySelector(s);
const MODES=['Standalone','RC','Pi'];
const hdgName=d=>['N','NE','E','SE','S','SW','W','NW'][Math.round(d/45)%8];
let S=null,tab='status',joy={x:0,y:0},otOn=false,otBusy=false,keysDown={},settingsList=null,lvl=0.5,ptr=false,brk=false,armBtn=[0,0];
const post=(u,d)=>fetch(u,{method:'POST',body:new URLSearchParams(d||{})});
const jpost=async(u,d)=>{const r=await post(u,d);let j={};try{j=await r.json()}catch(e){j={ok:r.ok,error:r.status+' '+r.statusText}}return j};
const f=(v,d=1,u='')=>v==null?'–':(+v).toFixed(d)+u;
const hm=s=>Math.floor(s/3600)+':'+String(Math.floor(s/60)%60).padStart(2,'0')+' h';
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const kb=n=>n>1048576?(n/1048576).toFixed(1)+' MB':(n/1024).toFixed(0)+' KB';

document.querySelectorAll('nav button').forEach(b=>b.onclick=()=>show(b.dataset.t));
document.querySelectorAll('[data-go]').forEach(b=>b.onclick=()=>show(b.dataset.go));
function show(t){tab=t;document.querySelectorAll('section').forEach(e=>e.hidden=e.id!==t);
document.querySelectorAll('nav button').forEach(b=>{b.classList.toggle('on',b.dataset.t===t);if(b.dataset.t===t)b.scrollIntoView({block:'nearest',inline:'nearest'})});
if(t==='settings')loadSettings();if(t==='network')loadNet();if(t==='log')loadLog();if(t==='access')loadAccess();
if(t==='power')loadAux();if(t==='map'){loadGeo();sizeMap();loadCompass()}if(t==='drive')loadPad();
if(t==='debug')dbgStart();
if(t!=='drive'){allStop();if(S&&S.armed&&S.src==='web')post('/api/arm',{on:0})}}

// ---- live status: WebSocket when it works, polling otherwise
let ws=null,wsOk=false,lastMsg=0;
async function startWs(){try{const t=await(await fetch('/api/ws-token',{cache:'no-store'})).json();
ws=new WebSocket('ws://'+location.hostname+':'+t.port+'/ws?token='+t.token);
ws.onmessage=e=>{try{S=JSON.parse(e.data);lastMsg=Date.now();wsOk=true;render()}catch(x){}};
ws.onclose=()=>{wsOk=false;setTimeout(startWs,3000)};ws.onerror=()=>{try{ws.close()}catch(x){}}}catch(e){setTimeout(startWs,5000)}}
async function poll(){if(!wsOk||Date.now()-lastMsg>1500){try{const r=await fetch('/api/status',{cache:'no-store'});S=await r.json();lastMsg=Date.now();render()}
catch(e){$('#state').textContent='Offline';$('#plate').className='p-bad'}}setTimeout(poll,wsOk?1000:300)}

// ---- status overview: one line per subsystem, green / yellow / red / grey
function sysItems(t){const F=n=>S.faults.includes(n),D=S.dev||{},it=[],add=(n,s,x)=>it.push({n,s,x});
const anyF=(...a)=>a.filter(F);
// battery
if(F('No battery')||!S.v)add('Battery','bad','no battery voltage');
else if(F('Battery cutoff'))add('Battery','bad','cutoff, '+f(S.v,1,' V'));
else if(anyF('Battery low','Battery cold').length)add('Battery','warn',anyF('Battery low','Battery cold').join(', ').toLowerCase()+', '+f(S.v,1,' V'));
else add('Battery','ok',f(S.v,1,' V')+(S.soc!=null?' · '+S.soc+' %':''));
// motors and controllers
const mf=anyF('Temp cutoff','Temp limit'),mw=anyF('Temp warning','Current limit','Stall FL','Stall RL','Stall FR','Stall RR','Slip left','Slip right');
if(mf.length)add('Motors','bad',mf.join(', ').toLowerCase());
else if(mw.length)add('Motors','warn',mw.join(', ').toLowerCase());
else if(S.t[0]==null||S.t[1]==null)add('Motors','warn','controller temperature not read');
else add('Motors','ok','controllers '+t[0]+' / '+t[1]);
// control loop: worst period in the last 10 s (nominal 10 ms)
if(S.loop){const m=S.loop.max;add('Control loop',m>50?'bad':m>15?'warn':'ok',m?`worst ${m} ms in 10 s (normal 10)`+(S.loop.late?`, ${S.loop.late} late since start`:''):'starting')}
// safety inputs
const sf=anyF('E-stop','Tilt','Bumper');
add('Safety',sf.length?(F('E-stop')||F('Tilt')?'bad':'warn'):'ok',sf.length?sf.join(', ').toLowerCase():'E-stop, tilt, bumpers clear');
// carrier chips
add('Current monitor',D.ina?'ok':'bad',D.ina?'INA228 ok':'INA228 not answering');
add('IMU',D.imu?'ok':'bad',D.imu?'roll '+f(S.roll,0,'°')+', pitch '+f(S.pitch,0,'°'):'not answering');
add('Temperature inputs',D.ads?'ok':'bad',D.ads?'ADS1115 ok':'ADS1115 not answering');
add('Front panel',!S.panel?'bad':D.oled?'ok':'warn',!S.panel?'MCP23017 not answering':D.oled?'buttons and display ok':'display not answering');
if(S.exp!=null||S.an!=null)add('Expansion','ok',[S.exp!=null?'IO':'',S.an!=null?'analog':''].filter(x=>x).join(' + ')+' found');
// position and heading
if(S.j10!==2)add('GNSS','off','not set up (J10)');
else if(!S.gnss.run)add('GNSS','warn','restart to start reading');
else if(!S.gnss.a)add('GNSS','bad','no data on J10');
else if(F('Outside geofence'))add('GNSS','bad','outside the geofence');
else if(!S.gnss.fix)add('GNSS','warn','no fix, '+S.gnss.sats+' satellites');
else add('GNSS','ok','fix, '+S.gnss.sats+' satellites'+(S.gnss.hdop!=null?', HDOP '+S.gnss.hdop:''));
if(!D.mag)add('Compass','off','not found');
else if(!D.magCal)add('Compass','warn','not calibrated');
else if(D.magDist)add('Compass','warn','disturbed: steel or current nearby');
else add('Compass','ok',Math.round(S.hdg)+'° '+hdgName(S.hdg));
// links
add('Network',S.eth||S.wifi?'ok':'warn',[S.eth?'Ethernet up':'Ethernet down',S.wifi?'Wi-Fi joined':'Wi-Fi not joined'].join(', '));
if(S.mode===2)add('Pi link',D.pi!=null&&D.pi<1?'ok':'bad',D.pi==null?'no packets since start':D.pi<1?'receiving':'silent for '+f(D.pi,0,' s'));
else add('Pi link',D.pi!=null&&D.pi<2?'ok':'off',D.pi!=null&&D.pi<2?'receiving':'not in use');
if(S.mode===1)add('RC receiver',S.rc?'ok':'bad',S.rc?'signal':'no signal');
else add('RC receiver',S.rc?'ok':'off',S.rc?'signal':'no signal (not needed in this mode)');
if(!D.padOn)add('Gamepad','off','Bluetooth off in Settings');
else if(F('Gamepad lost'))add('Gamepad','bad','lost while driving');
else if(S.pad.c)add('Gamepad',S.pad.bat!=null&&S.pad.bat<20?'warn':'ok','connected'+(S.pad.bat!=null?', battery '+S.pad.bat+' %':''));
else add('Gamepad','off','not connected');
// housekeeping
if(S.store===3)add('Logging','off','off');
else if((S.store===1||S.store===2)&&!S.card)add('Logging','bad','SD card missing');
else add('Logging','ok',['internal flash','SD card','flash and SD'][S.store]);
add('Clock',S.clock?'ok':'warn',S.clock?'set':'not set: no internet or GNSS time yet');
add('Access',S.open?'warn':'ok',S.open?'no password: anyone on the network can drive':'protected');
if(S.j10mm)add('J10 header','bad','setting does not match what is connected');
return it}
function renderSys(t){const R={bad:0,warn:1,ok:2,off:3};$('#sysg').innerHTML=sysItems(t).sort((a,b)=>R[a.s]-R[b.s]).map(i=>`<div class="si s-${i.s}"><b>${esc(i.n)}</b><span>${esc(i.x)}</span></div>`).join('')}
// ---- position
const dms=(v,p,n)=>{const a=Math.abs(v),d=Math.floor(a),m=Math.floor((a-d)*60),s=((a-d)*60-m)*60;return `${d}° ${m}′ ${s.toFixed(1)}″ ${v>=0?p:n}`};
function renderPos(){const g=S.gnss,has=g&&g.run&&g.age!=null&&g.lat!==0;
$('#pPos').textContent=has?g.lat.toFixed(6)+', '+g.lon.toFixed(6):'–';
$('#pDms').textContent=has?dms(g.lat,'N','S')+'  '+dms(g.lon,'E','W'):(S.j10!==2?'GNSS is not set up (Settings › Power › J10).':'Waiting for the first fix.');
$('#pFix').textContent=!has?'none':g.fix?(['','GPS','DGPS / SBAS','','RTK fixed','RTK float','estimated'][g.fix]||'fix')+', '+g.sats+' sat, HDOP '+g.hdop:'lost, last position '+(g.age<120?g.age+' s':dur(g.age))+' ago';
$('#pAlt').textContent=has?f(g.alt,0,' m'):'–';$('#pSp').textContent=has?f(g.sp*3.6,1,' km/h'):'–';
$('#pHdg').textContent=S.hdg!=null?Math.round(S.hdg)+'° '+hdgName(S.hdg)+(S.hdgOk?'':' (compass not ready)'):'no compass';
['#pCopy','#pOsm','#pGm'].forEach(k=>$(k).hidden=!has);
if(has){$('#pOsm').href=`https://www.openstreetmap.org/?mlat=${g.lat.toFixed(6)}&mlon=${g.lon.toFixed(6)}#map=18/${g.lat.toFixed(6)}/${g.lon.toFixed(6)}`;
$('#pGm').href=`https://www.google.com/maps?q=${g.lat.toFixed(6)},${g.lon.toFixed(6)}`}}
// copy without the clipboard API (needs https): select a hidden textarea
$('#pCopy').onclick=()=>{const ta=document.createElement('textarea');ta.value=$('#pPos').textContent;ta.style.position='absolute';ta.style.left='-9999px';
document.body.appendChild(ta);ta.select();let ok=false;try{ok=document.execCommand('copy')}catch(e){}ta.remove();
$('#pCopy').textContent=ok?'Copied':'Select and copy';setTimeout(()=>$('#pCopy').textContent='Copy',1500)};
// ---- Status tab layout: order, width and which cards show (setting statusCards)
const CARDS={sys:'System',pos:'Position',bat:'Battery',drv:'Drive',sen:'Sensors and links',flt:'Faults',cmp:'Compass'};
const LAY_DEF='sys:w,pos,bat,drv,sen,flt';
let lay=null,layEditing=null;
const layParse=t=>{const seen={};return String(t||'').split(',').map(x=>x.trim()).filter(x=>x).map(x=>{const[id,w]=x.split(':');return{id,w:w==='w'}}).filter(c=>CARDS[c.id]&&!seen[c.id]&&(seen[c.id]=1))};
const layStr=L=>L.map(c=>c.id+(c.w?':w':'')).join(',');
function layApply(){const L=layEditing||lay||layParse(LAY_DEF),G=$('#sGrid'),els={};
G.querySelectorAll('[data-card]').forEach(e=>{els[e.dataset.card]=e;e.querySelector('.ctl')?.remove()});
L.forEach((c,i)=>{const e=els[c.id];if(!e)return;e.hidden=false;e.style.gridColumn=c.w?'1/-1':'';G.appendChild(e);
if(layEditing){const d=document.createElement('div');d.className='ctl';
d.innerHTML=`<button class="b" data-a="up" ${i?'':'disabled'} aria-label="Move up">↑</button><button class="b" data-a="dn" ${i<L.length-1?'':'disabled'} aria-label="Move down">↓</button><button class="b" data-a="w">${c.w?'Normal width':'Full width'}</button><button class="b" data-a="rm">Remove</button>`;
d.onclick=ev=>{const a=ev.target.dataset.a;if(!a)return;const j=layEditing.findIndex(x=>x.id===c.id);
if(a==='up'&&j>0)[layEditing[j-1],layEditing[j]]=[layEditing[j],layEditing[j-1]];
if(a==='dn'&&j<layEditing.length-1)[layEditing[j+1],layEditing[j]]=[layEditing[j],layEditing[j+1]];
if(a==='w')layEditing[j].w=!layEditing[j].w;if(a==='rm')layEditing.splice(j,1);layApply()};
e.insertBefore(d,e.firstChild)}});
Object.keys(els).forEach(id=>{if(!L.some(c=>c.id===id)){els[id].hidden=true;G.appendChild(els[id])}});
G.classList.toggle('editing',!!layEditing);$('#layEditBox').hidden=!layEditing;$('#layBar').hidden=!!layEditing;
if(layEditing){const miss=Object.keys(CARDS).filter(id=>!layEditing.some(c=>c.id===id));
$('#layAdd').innerHTML=miss.length?'<span class="note">Add:</span>'+miss.map(id=>`<button class="b" data-add="${id}">+ ${CARDS[id]}</button>`).join(''):'<span class="note">All cards are shown.</span>';
$('#layAdd').querySelectorAll('[data-add]').forEach(b=>b.onclick=()=>{layEditing.push({id:b.dataset.add,w:false});layApply()})}}
async function layLoad(){try{const L=await(await fetch('/api/settings')).json();const x=L.find(s=>s.k==='statusCards');lay=layParse(x?x.v:LAY_DEF)}catch(e){lay=layParse(LAY_DEF)}layApply()}
$('#layEdit').onclick=()=>{layEditing=(lay||layParse(LAY_DEF)).map(c=>({...c}));$('#layMsg').textContent='';layApply()};
$('#layCancel').onclick=()=>{layEditing=null;layApply()};
$('#layReset').onclick=()=>{layEditing=layParse(LAY_DEF);layApply()};
$('#layDone').onclick=async()=>{const t=layStr(layEditing);const r=await jpost('/api/settings',{statusCards:t});
if(r.ok){lay=layEditing;layEditing=null;layApply()}else $('#layMsg').textContent='Not saved: '+(r.error||'needs the web password (admin)')};
layLoad();
function render(){
const st=$('#state');st.textContent=({DISARMED:'Disarmed',RC:'Driving (RC)',PI:'Driving (Pi)',WEB:'Driving (web)',PAD:'Driving (gamepad)',TEST:'Output test',FAILSAFE:'Failsafe',LOWBAT:'Battery low',ESTOP:'E-stop',TILT:'Tilted',SHUTDOWN:'Shutting down'})[S.st]||S.st;
$('#plate').className=(['RC','PI','WEB','PAD'].includes(S.st)?'p-ok':['ESTOP','TILT','LOWBAT','FAILSAFE'].includes(S.st)?'p-bad':S.st==='SHUTDOWN'||S.st==='TEST'?'p-warn':'');
$('#modeTag').textContent=MODES[S.mode]+' mode';
$('#bat').textContent=(S.v?f(S.v,1,' V'):'No battery')+(S.soc!=null?'  '+S.soc+' %':'');$('#batBar').style.width=(S.soc!=null?Math.max(0,Math.min(100,S.soc)):0)+'%';
$('#bannerOpen').hidden=!S.open;$('#bannerJ10').hidden=!S.j10mm;
$('#bannerNet').hidden=S.netTest==null;if(S.netTest!=null)$('#netLeft').textContent='Going back in '+S.netTest+' s unless you keep them.';
if(tab!=='status'&&tab!=='drive'&&tab!=='map'&&tab!=='power')return;
$('#sV').textContent=f(S.v,2,' V');$('#sI').textContent=f(S.i,2,' A');$('#sP').textContent=f(S.p,0,' W');
$('#sSoc').textContent=S.soc==null?'unknown':S.soc+' %';$('#sUsed').textContent=f(S.mah,0,' mAh')+' · '+f(S.wh,1,' Wh');
const nm=['Front-left','Rear-left','Front-right','Rear-right'];
$('#wheels').innerHTML=nm.map((n,i)=>`<tr><td>${n}</td><td>${Math.round(S.duty[i]*100)} %</td><td>${S.pps[i]}</td></tr>`).join('');
$('#sSrc').textContent=S.src;
const t=S.t.map(v=>v==null?'–':v.toFixed(0)+' °C');
renderSys(t);renderPos();
$('#sNeedle').setAttribute('transform','rotate('+(S.hdg??0)+')');$('#sCmp').textContent=S.hdg==null?'–':Math.round(S.hdg)+'° '+hdgName(S.hdg);
$('#sCmpN').textContent=S.hdg==null?'No compass found.':S.hdgOk?'Calibrated.':'Not calibrated or disturbed: calibrate on the Map tab.';
$('#sTc').textContent=t[0]+' / '+t[1];$('#sTb').textContent=t[2]+' / '+t[3];
$('#sTilt').textContent=f(S.roll,1,'°')+' / '+f(S.pitch,1,'°');
$('#sHdg').textContent=S.hdg==null?'no compass':Math.round(S.hdg)+'° '+hdgName(S.hdg)+(S.hdgOk?'':' (not calibrated or disturbed)');
$('#sRc').textContent=S.rc?'connected':'lost';$('#sEth').textContent=(S.eth?'up':'down')+' / '+(S.wifi?'yes':'no');
$('#sPad').textContent=S.pad.c?('connected'+(S.pad.bat!=null?', '+S.pad.bat+' %':'')+(S.pad.slow?', slow mode':'')):'not connected';
$('#sGnss').textContent=S.j10!==2?'not set up':!S.gnss.a?'no data on J10':S.gnss.fix?('fix, '+S.gnss.sats+' sats'+(S.gnss.hd!=null&&S.gnss.hd>=0?', '+f(S.gnss.hd,0,' m')+' from home':'')):'no fix ('+S.gnss.sats+' sats)';
$('#sLog').textContent=['internal flash','SD card','flash and SD','off'][S.store]+((S.store===1||S.store===2)&&!S.card?' (card missing)':'');
$('#sUp').textContent=hm(S.up)+' (total '+hm(S.work)+')';$('#sFw').textContent=S.fw;$('#fwFoot').textContent='Firmware '+S.fw;
$('#sF').innerHTML=S.faults.length?S.faults.map(x=>`<span>${esc(x)}</span>`).join(''):'<span class="note">None</span>';
const sa=S.mode===0;
$('#dNote').textContent=sa?'Standalone mode: drive from this page or the gamepad, whichever arms first. If the RC transmitter is on, its arm switch must be on too.':
(S.panel?'Set the panel mode switch to Standalone to drive from here.':'Switch the mode to Standalone below to drive from here.');
$('#modeRow').hidden=S.panel;
document.querySelectorAll('#modeRow button').forEach(b=>b.classList.toggle('p',+b.dataset.m===S.mode));
$('#arm').disabled=!sa;$('#dState').textContent=S.armed?'Armed ('+S.src+')':'Disarmed';
if(tab==='power'){renderAuxState();renderExp()}
if(tab==='map')drawMap()}

// ---- drive
document.querySelectorAll('#modeRow button').forEach(b=>b.onclick=()=>post('/api/mode',{mode:b.dataset.m}));
$('#arm').onclick=()=>{otOff();post('/api/arm',{on:1})};$('#disarm').onclick=()=>{allStop();post('/api/arm',{on:0})};
// Web driving inputs: on-screen joystick, keyboard, and a gamepad or joystick
// plugged into this computer (browser Gamepad API). Brake (space / pad B)
// wins, then the on-screen joystick, then keys, then the pad. The speed
// level scales them all; Shift or RT goes to full.
try{lvl=+localStorage.getItem('lvl')||0.5}catch(e){}
function setLvl(v){lvl=v;try{localStorage.setItem('lvl',v)}catch(e){}document.querySelectorAll('#lvlRow [data-l]').forEach(b=>b.classList.toggle('p',+b.dataset.l===v))}
document.querySelectorAll('#lvlRow [data-l]').forEach(b=>b.onclick=()=>setLvl(+b.dataset.l));setLvl(lvl);
const KEYS=['ArrowUp','ArrowDown','ArrowLeft','ArrowRight','w','a','s','d'];
const kname=e=>e.key.length===1?e.key.toLowerCase():e.key;
function allStop(){keysDown={};brk=false;ptr=false;joy.x=joy.y=0;knob(0,0);otOff()}
function otVals(){const o={on:1};document.querySelectorAll('.otP').forEach(e=>{const v=+e.value;o['p'+e.dataset.w]=isFinite(v)?Math.max(0,Math.min(100,v)):0});
document.querySelectorAll('.otR').forEach(e=>o['r'+e.dataset.s]=e.value);document.querySelectorAll('.otB').forEach(e=>o['b'+e.dataset.s]=e.value);return o}
function otSave(){try{localStorage.setItem('otest',JSON.stringify(otVals()))}catch(e){}}
try{const o=JSON.parse(localStorage.getItem('otest')||'null');if(o){document.querySelectorAll('.otP').forEach(e=>e.value=o['p'+e.dataset.w]??0);
document.querySelectorAll('.otR').forEach(e=>e.value=o['r'+e.dataset.s]??'0');document.querySelectorAll('.otB').forEach(e=>e.value=o['b'+e.dataset.s]??'1')}}catch(e){}
document.querySelectorAll('#otTable input,#otTable select').forEach(e=>e.onchange=otSave);
function otShow(j){const on=!!(j&&j.active);
for(let w=0;w<4;w++){$('#otA'+w).textContent=on?j.duty[w].toFixed(1)+' % duty, '+j.pps[w]+' pulses/s':'–';
const h=on?j.held:0,n=[];if(h&(1<<w))n.push('held at 0: brake on');if(h&(512<<w))n.push('stopped: no speed pulses, set 0 to reset');
if(h&(16<<(w>>1)))n.push('waits for the direction change');if(h&8192)n.push('waits for motor power');$('#otN'+w).textContent=n.join('; ')}
for(let s=0;s<2;s++){$('#otD'+s).textContent=on?(j.rev[s]?'Reverse':'Forward')+' (pin '+(j.dirHigh[s]?'high':'low')+')':'–';
$('#otM'+s).textContent=on&&(j.held&(16<<s))?'changes when this side is at 0 and still':'';
$('#otB'+s).textContent=on?(j.brake[s]?'On':'Off')+' (pin '+(j.brakeHigh[s]?'high':'low')+')':'–'}
$('#otState').textContent=!otOn?'':!on?'starting…':(j.held&256)?'all outputs safe: E-stop, tilt, battery or temperature':'running';
$('#otGo').disabled=otOn;$('#otStop').disabled=!otOn}
async function otSend(){if(!otOn||otBusy)return;otBusy=true;try{const j=await jpost('/api/outtest',otVals());
if(!otOn)return;if(j.ok===false){otOn=false;otShow(null);$('#otState').textContent=j.error==='disarm first'?'Disarm first.':'Refused: '+(j.error||'');return}otShow(j)}
catch(e){$('#otState').textContent='no reply from the rover'}finally{otBusy=false}}
function otOff(){if(otOn){otOn=false;post('/api/outtest',{on:0})}otShow(null)}
$('#otGo').onclick=()=>{otSave();otOn=true;otShow(null);otSend()};
$('#otStop').onclick=otOff;
$('#otZero').onclick=()=>{document.querySelectorAll('.otP').forEach(e=>e.value=0);document.querySelectorAll('.otB').forEach(e=>e.value='1');otSave();otSend()};
setInterval(()=>{if(tab==='drive')otSend()},300);
addEventListener('keydown',e=>{if(tab!=='drive'||/INPUT|SELECT|TEXTAREA/.test(e.target.tagName))return;const k=kname(e);
if(k===' '){brk=true;e.preventDefault();return}
if(k==='1'||k==='2'||k==='3'){setLvl([0.25,0.5,1][+k-1]);return}
if(KEYS.includes(k)){keysDown[k]=1;e.preventDefault()}});
addEventListener('keyup',e=>{const k=kname(e);if(k===' ')brk=false;delete keysDown[k]});
// a key held while the window loses focus never sends keyup: stop instead
addEventListener('blur',allStop);document.addEventListener('visibilitychange',()=>{if(document.hidden)allStop()});
const dz=v=>Math.abs(v)<0.12?0:(v-Math.sign(v)*0.12)/0.88;
let padSeen='';
function readPad(){const P=(navigator.getGamepads?[...navigator.getGamepads()]:[]).filter(p=>p&&p.connected);
if(!P.length){if(padSeen){padSeen='';$('#bpadInfo').textContent='Disconnected. Plug it in and press a button.'}return null}
const p=P[0],std=p.mapping==='standard',bt=i=>p.buttons[i]&&p.buttons[i].pressed,bv=i=>p.buttons[i]?p.buttons[i].value:0;
let r;if(std){const arm=bt(9),dis=bt(8);
if(arm&&!armBtn[0])post('/api/arm',{on:1});if(dis&&!armBtn[1])post('/api/arm',{on:0});armBtn=[arm,dis];
r={live:bt(4),brake:bt(1),y:-dz(p.axes[1]||0),x:dz(p.axes[2]||0),boost:bv(7)}}
else r={live:bt(0),brake:false,y:-dz(p.axes[1]||0),x:dz(p.axes[0]||0),boost:0};
const t=`<b>${esc(p.id.slice(0,40))}</b> · `+(std?'gamepad':'joystick')+(r.live?' · <b>driving</b>':std?' · hold LB to drive':' · hold the trigger to drive');
if(t!==padSeen){padSeen=t;$('#bpadInfo').innerHTML=t}return r}
function webInput(){let x=0,y=0,b=brk,src='';const pd=readPad();
if(b)src='brake';
else if(ptr){x=joy.x*lvl;y=joy.y*lvl;src='screen'}
else if(Object.keys(keysDown).length){const k=keysDown;y=(k.ArrowUp||k.w?1:0)-(k.ArrowDown||k.s?1:0);x=(k.ArrowRight||k.d?1:0)-(k.ArrowLeft||k.a?1:0);
const l=window.shiftHeld?1:lvl;if(y)x*=0.5;x*=l;y*=l;knob(x,y);src='keyboard'+(l===1?', full':'')}
else if(pd){if(pd.brake){b=true;src='pad brake'}else if(pd.live){const l=lvl+pd.boost*(1-lvl);x=pd.x*l;y=pd.y*l;knob(x,y);src='pad'}}
if(!ptr&&!src)knob(0,0);
$('#inSrc').textContent=src?'· '+src:'';return{x,y,b}}
addEventListener('keydown',e=>{if(e.key==='Shift')window.shiftHeld=true});addEventListener('keyup',e=>{if(e.key==='Shift')window.shiftHeld=false});
addEventListener('blur',()=>{window.shiftHeld=false});
setInterval(()=>{if(tab!=='drive')return;const v=webInput();
if(S&&S.mode===0)post('/api/drive',{x:v.x.toFixed(2),y:v.y.toFixed(2),b:v.b?1:0})},100);
const J=$('#joy');function knob(x,y){$('#knob').style.left=(50+x*40)+'%';$('#knob').style.top=(50-y*40)+'%'}
function jmove(e){const r=J.getBoundingClientRect();let x=(e.clientX-r.left)/r.width*2-1,y=-((e.clientY-r.top)/r.height*2-1);
const m=Math.hypot(x,y);if(m>1){x/=m;y/=m}joy.x=x;joy.y=y;knob(x,y)}
J.onpointerdown=e=>{J.setPointerCapture(e.pointerId);ptr=true;jmove(e)};J.onpointermove=e=>{if(J.hasPointerCapture(e.pointerId))jmove(e)};
J.onpointerup=J.onpointercancel=()=>{ptr=false;joy.x=joy.y=0;knob(0,0);post('/api/drive',{x:0,y:0})};
async function loadPad(){try{const p=await(await fetch('/api/pad')).json();
$('#padInfo').innerHTML=!p.enabled?'Gamepad is off (Settings › Gamepad).':p.connected?`<b>${esc(p.name)}</b> connected`+(p.battery!=null?`, battery ${p.battery} %`:'')+(p.deadman?', LB held':''):
esc(p.status)+(p.paired?' · paired with '+esc(p.address):'');$('#padForget').disabled=!p.paired;
if(tab==='drive')setTimeout(loadPad,1500)}catch(e){}}
$('#padPair').onclick=()=>post('/api/pad/pair').then(loadPad);
$('#padForget').onclick=()=>post('/api/pad/forget').then(loadPad);

// ---- power: aux table
let auxL=null;
async function loadAux(){auxL=await(await fetch('/api/aux')).json();
$('#auxRows').innerHTML=auxL.map(a=>`<tr><td><input type="text" id="an${a.ch}" value="${esc(a.name)}" maxlength="15" aria-label="Name of channel ${a.ch}"></td>
<td data-l="On"><button class="tog" id="tg${a.ch}" aria-label="Switch ${esc(a.name)}"></button><small class="note" id="ax${a.ch}"></small></td>
<td data-l="On at power-up"><input type="checkbox" id="ab${a.ch}" ${a.boot?'checked':''}></td>
<td data-l="Pi may switch"><input type="checkbox" id="ap${a.ch}" ${a.pi?'checked':''} ${a.protected?'disabled':''}></td>
<td data-l="Off at battery cutoff"><input type="checkbox" id="al${a.ch}" ${a.lowOff?'checked':''} ${a.protected?'disabled':''}></td></tr>`).join('');
auxL.forEach(a=>$('#tg'+a.ch).onclick=async()=>{if(!S)return;const on=!((S.auxw>>a.ch)&1);
if(a.ch===1&&!on&&!confirm('Switch off the Raspberry Pi without shutting it down?'))return;await post('/api/aux',{ch:a.ch,on:on?1:0})});
renderAuxState()}
function renderAuxState(){if(!auxL||!S)return;auxL.forEach(a=>{const w=(S.auxw>>a.ch)&1,on=(S.aux>>a.ch)&1;const tg=$('#tg'+a.ch);if(!tg)return;tg.classList.toggle('on',!!w);
$('#ax'+a.ch).textContent=(a.ch===0&&S.pre)?'precharging':on?'on':(a.ch===0?'closes when armed':'off')})}
$('#auxSave').onclick=async()=>{const d={};let b=0,p=0,l=0;auxL.forEach(a=>{d['auxName'+a.ch]=$('#an'+a.ch).value;
if($('#ab'+a.ch).checked)b|=1<<a.ch;if($('#ap'+a.ch).checked)p|=1<<a.ch;if($('#al'+a.ch).checked)l|=1<<a.ch});
d.auxBoot=b;d.auxPi=p;d.auxLowOff=l;const r=await jpost('/api/settings',d);
$('#auxMsg').textContent=r.ok?'Saved'+(r.rejected?' (not accepted: '+r.rejected+')':''):'Not saved: '+(r.error||'');loadAux()};
function renderExp(){const has=S.an!=null||S.exp!=null;$('#expCard').hidden=!has;if(!has)return;
$('#anRow').innerHTML=S.an?S.an.map((v,i)=>`<span class="pill">AN${i} ${v.toFixed(3)} V</span>`).join(''):'<span class="note">ADS1115 0x49 not fitted</span>';
const P=$('#expPins');if(!S.exp){P.innerHTML='<span class="note" style="grid-column:1/-1">MCP23017 0x21 not fitted</span>';return}
if(P.children.length!==16){P.innerHTML='';for(let i=0;i<16;i++){const b=document.createElement('button');b.className='b';b.id='ep'+i;
b.textContent=(i<8?'A':'B')+(i%8);b.onclick=()=>{if((S.exp.dir>>i)&1)return;post('/api/exp',{pin:i,on:((S.exp.out>>i)&1)?0:1})};P.appendChild(b)}}
for(let i=0;i<16;i++){const b=$('#ep'+i),inp=(S.exp.dir>>i)&1,hi=inp?(S.exp.in>>i)&1:(S.exp.out>>i)&1;
b.classList.toggle('p',!!hi);b.title=inp?'input':'output, click to toggle';b.style.opacity=inp?0.75:1}}
$('#sdBtn').onclick=async e=>{const b=e.target;if(b.dataset.c){await post('/api/shutdown');b.textContent='Shutting down…';b.disabled=true}
else{b.dataset.c=1;b.textContent='Tap again to confirm';setTimeout(()=>{if(!b.disabled){delete b.dataset.c;b.textContent='Shut down'}},4000)}};

// ---- settings forms
function field(s){const dis=s.f&4?' <small class="note">(after restart)</small>':'';let inp;
if(s.t==='b')inp=`<input type="checkbox" name="${s.k}" ${s.v?'checked':''}>`;
else if(s.t==='p')inp=`<input type="password" name="${s.k}" placeholder="${s.set?'set, type to change':'not set'}" autocomplete="new-password" maxlength="${s.max}">`;
else if(s.t==='s')inp=`<input type="text" name="${s.k}" value="${esc(s.v)}" maxlength="${s.max}">`;
else if(s.t==='ip')inp=`<input type="text" name="${s.k}" value="${esc(s.v)}" inputmode="decimal" pattern="[0-9.]+">`;
else if(s.t==='sel')inp=`<select name="${s.k}">${s.o.map((o,i)=>`<option value="${i}" ${i===s.v?'selected':''}>${esc(o)}</option>`).join('')}</select>`;
else inp=`<input type="number" step="any" name="${s.k}" value="${s.v}" min="${s.min}" max="${s.max}">`;
return `<label class="f"><span>${esc(s.l)}${dis}</span>${inp}</label>`}
function form(L,keep){let h='',g='';for(const s of L){if(!keep(s))continue;if(s.g!==g){g=s.g;h+=`<h2 style="margin-top:14px">${esc(g)}</h2>`}h+=field(s)}return h}
function collect(sel){const d={};document.querySelectorAll(sel+' input,'+sel+' select').forEach(i=>{if(i.type==='checkbox')d[i.name]=i.checked?1:0;
else if(i.type!=='password'||i.value)d[i.name]=i.value});return d}
async function loadSettings(){settingsList=await(await fetch('/api/settings')).json();
$('#setForm').innerHTML=form(settingsList,s=>!(s.f&3));$('#setMsg').textContent=''}
$('#saveSet').onclick=async()=>{const r=await jpost('/api/settings',collect('#setForm'));await loadSettings();
$('#setMsg').textContent=r.ok?'Saved ('+r.changed+' changed)'+(r.rejected?'. Not accepted: '+r.rejected:''):'Not saved: '+(r.error||'')};
$('#restartB').onclick=async e=>{const b=e.target;if(!b.dataset.c){b.dataset.c=1;b.textContent='Tap again to restart';return}
await post('/api/restart');b.textContent='Restarting…';setTimeout(()=>location.reload(),8000)};

// ---- network
async function loadNet(){const [L,N]=await Promise.all([fetch('/api/settings').then(r=>r.json()),fetch('/api/net').then(r=>r.json())]);
$('#netForm').innerHTML=form(L,s=>s.f&2);
$('#netNow').innerHTML=[['Ethernet',N.eth.link?N.eth.ip:'no link'],['Wi-Fi joined',N.wifi.joined?N.wifi.ip+' ('+N.wifi.rssi+' dBm)':'no'],
['Hotspot',N.wifi.ap?N.wifi.apIp+', '+N.wifi.apClients+' connected':'off'],['Name',N.name],['Pi UDP port',N.udp],['Web port',N.http],
['Clock',N.time>1700000000?new Date(N.time*1000).toLocaleString():'not set']].map(r=>`<div class="kv"><span>${r[0]}</span><span>${esc(r[1])}</span></div>`).join('')}
$('#netTestB').onclick=async()=>{const r=await jpost('/api/net/test',collect('#netForm'));
$('#netMsg').textContent=r.ok?'Testing for '+r.seconds+' s. Click Keep in the yellow bar when everything works.':'Not tested: '+(r.error||'')};
$('#netKeepB').onclick=async()=>{await post('/api/net/keep');loadNet()};
$('#netRevertB').onclick=async()=>{await post('/api/net/revert');setTimeout(loadNet,1500)};

// ---- log
async function loadLog(){const L=await(await fetch('/api/log')).json();
$('#counters').innerHTML=[['Total work time',hm(L.work)],['Driving time',hm(L.drive)],['Odometer',(L.odo/1000).toFixed(2)+' km'],
['Energy used',L.wh.toFixed(0)+' Wh'],['Power cycles',L.boots],['E-stops',L.estops]].map(r=>`<div class="kv"><span>${r[0]}</span><span>${r[1]}</span></div>`).join('');
const s=L.storage;$('#storage').innerHTML=(s.part!=='logs'?`<div class="banner warn" style="margin:0 0 8px"><span>${s.part==='none'?'This board has no log area in its flash':'This board still has the old flash layout, so logs only get '+kb(s.partSize)}. Install this firmware over USB with <b>Erase Flash</b> first to get the full 9.8 MB.</span></div>`:'')+
(s.store===3?'<div class="banner warn" style="margin:0 0 8px"><span>Logging is <b>off</b>: nothing is written to flash or the card. Turn it on in Settings › Logging.</span></div>':'')+
(!s.psram?'<p class="note">PSRAM not found: crash captures and the console history are off.</p>':'')+[['Mode',['internal flash','SD card','flash and SD','off'][s.store]+(s.store!==3?(s.idle?', also while parked':', only while armed'):'')],['Internal flash',s.flash?kb(s.flashUsed)+' of '+kb(s.flashTotal):'not working'],
['Telemetry kept',s.telHours.toFixed(1)+' h of up to '+s.telMaxHours.toFixed(1)+' h at 10/s'],['Events',kb(s.eventBytes)],['Crash captures',s.crashes],
['SD card',!s.cardWanted?'not used':s.card?kb(s.cardUsed)+' of '+kb(s.cardTotal)+' ('+(s.cardFs||'?')+')':s.ejected?'ejected':'missing or faulty']].map(r=>`<div class="kv"><span>${r[0]}</span><span>${r[1]}</span></div>`).join('');
$('#crashes').innerHTML=L.crashes.length?'<table>'+L.crashes.map(c=>`<tr><td>${esc(c.reason)}</td><td>${c.time||hm(c.powered)}</td><td><a href="/api/log/crash.csv?i=${c.i}">CSV</a></td></tr>`).join('')+'</table>':'<span class="note">None</span>';
$('#logRows').innerHTML=L.log.length?L.log.map(e=>`<tr><td>${hm(e.at)}</td><td style="text-align:left">${esc(e.f)}</td></tr>`).join(''):'<tr><td colspan="2" class="note">No faults logged</td></tr>';
const fl=async(card,el)=>{const F=await(await fetch('/api/log/files?card='+card)).json();
$(el).innerHTML=F.length?'<table>'+F.map(x=>`<tr><td class="mono">${esc(x.p)}</td><td>${kb(x.s)}</td><td><a href="/api/log/file?card=${card}&path=${encodeURIComponent(x.p)}">get</a></td></tr>`).join('')+'</table>':'<p class="note">No files</p>'};
fl(0,'#filesInt');fl(1,'#filesCard')}
$('#cardEject').onclick=()=>post('/api/log/card',{action:'eject'}).then(loadLog);
$('#cardMount').onclick=()=>post('/api/log/card',{action:'mount'}).then(()=>setTimeout(loadLog,1500));
$('#logClear').onclick=async e=>{const b=e.target;if(!b.dataset.c){b.dataset.c=1;b.textContent='Tap again to delete';return}
delete b.dataset.c;b.textContent='Clear internal logs';await post('/api/log/clear');loadLog()};

// ---- access
async function loadAccess(){const L=await(await fetch('/api/settings')).json();const p=L.find(s=>s.k==='webPass');
$('#passState').textContent=p.set?'A web password is set.':'No web password is set.';
const u=L.find(s=>s.k==='udpKey');$('#udpKey').checked=!!(u&&u.v);
try{const K=await(await fetch('/api/keys')).json();
$('#keyRows').innerHTML=K.length?K.map(k=>`<tr><td>${esc(k.name)}</td><td>${k.level}</td><td>${k.usedAgo==null?'not since power-up':k.usedAgo+' s ago'}</td><td><button class="b" data-del="${k.i}">Delete</button></td></tr>`).join(''):'<tr><td colspan="4" class="note">No keys</td></tr>';
document.querySelectorAll('[data-del]').forEach(b=>b.onclick=async()=>{if(!confirm('Delete this key? Programs using it stop working.'))return;await post('/api/keys/delete',{i:b.dataset.del});loadAccess()})}catch(e){}}
$('#passSet').onclick=async()=>{const v=$('#newPass').value;if(v.length<4){alert('Use at least 4 characters.');return}
const r=await jpost('/api/settings',{webPass:v});$('#newPass').value='';if(r.ok)location.reload()};
$('#passDel').onclick=async()=>{if(!confirm('Remove the web password?'))return;await jpost('/api/settings',{webPass:'-'});location.reload()};
$('#keyNew').onclick=async()=>{const r=await jpost('/api/keys',{name:$('#keyName').value,level:$('#keyLevel').value});
$('#keyShow').innerHTML=r.ok?`<div class="keybox">Copy this key now, it won't be shown again:<br><code id="newKey">${esc(r.key)}</code> <button class="b" id="copyKey">Copy</button></div>`:`<p class="note">${esc(r.error||'Not created')}</p>`;
if(r.ok){$('#copyKey').onclick=()=>navigator.clipboard.writeText(r.key).then(()=>$('#copyKey').textContent='Copied',()=>{});loadAccess()}};
const showSecret=async m=>{const r=await(m?post('/api/udp-secret'):fetch('/api/udp-secret')).then(x=>x.json());$('#udpBox').innerHTML=`<div class="keybox"><code>${esc(r.secret)}</code></div>`};
$('#udpKey').onchange=async e=>{const r=await jpost('/api/settings',{udpKey:e.target.checked?1:0});
$('#udpKeyMsg').textContent=r.ok?(e.target.checked?'On: unsigned Pi commands are now refused.':'Off: the Pi may send unsigned commands.'):'Not saved: '+(r.error||'');loadAccess()};
$('#udpShow').onclick=()=>showSecret(false);$('#udpNew').onclick=()=>{if(confirm('Make a new secret? The Pi needs the new one.'))showSecret(true)};

// ---- debug views
const DBG={live:'Every value the rover has, twice a second, like an OBD live-data screen. Min and max are since you opened this view. – means not available right now.',sys:'Tasks, memory and processor load, updated every 2 s. CPU shares are for the last 2 s; stack shows the least that was ever free.',con:'Everything the firmware prints on the USB console, live.',pi:'Every UDP packet from the Pi, decoded, with the reason when one is refused, and the telemetry going back once a second.',
gnss:'Raw NMEA sentences from the module on J10, with bad checksums marked. Nothing here: check the wiring and Settings › Power › J10.',
i2c:'Failed I2C transfers as they happen. Scan the bus to see which chips answer.',rc:'The i-BUS receiver: link, frame and error counts, and all 14 channels in microseconds, 5 times a second.'};
let dbgCh='con',dbgSeq=0,dbgPaused=false,dbgTimer=null;
document.querySelectorAll('#dbgTabs button').forEach(b=>b.onclick=()=>{dbgCh=b.dataset.ch;dbgSeq=0;$('#dbgOut').textContent='';
document.querySelectorAll('#dbgTabs button').forEach(x=>x.classList.toggle('p',x===b));dbgShow();dbgPoll()});
function dbgShow(){const sys=dbgCh==='sys'||dbgCh==='live';$('#sysView').hidden=dbgCh!=='sys';$('#liveView').hidden=dbgCh!=='live';$('#dbgCtl').hidden=sys;$('#dbgOut').hidden=sys;$('#dbgNote').textContent=DBG[dbgCh];dbgGnssState();$('#dbgDl').href='/api/debug/text?ch='+dbgCh;$('#i2cScan').hidden=dbgCh!=='i2c';$('#i2cTable').innerHTML=''}
async function dbgPoll(){clearTimeout(dbgTimer);if(tab!=='debug')return;
if(dbgCh==='sys'){await sysPoll();dbgTimer=setTimeout(dbgPoll,2000);return}
if(dbgCh==='live'){await livePoll();dbgTimer=setTimeout(dbgPoll,500);return}
if(!dbgPaused){try{const r=await(await fetch('/api/debug?ch='+dbgCh+'&since='+dbgSeq,{cache:'no-store'})).json();const o=$('#dbgOut');
const atEnd=o.scrollTop+o.clientHeight>=o.scrollHeight-20;if(r.lost)o.textContent+='… '+r.lost+' lines skipped\n';
if(r.lines.length)o.textContent+=r.lines.join('\n')+'\n';dbgSeq=r.seq;
if(o.textContent.length>200000)o.textContent=o.textContent.slice(-150000);if(atEnd)o.scrollTop=o.scrollHeight}catch(e){}}
dbgTimer=setTimeout(dbgPoll,400)}
function dbgStart(){dbgShow();dbgPoll()}
// ---- live data list
let LV=null,lvMM={},lvFrozen=false,lvKey='';
const lvFmt=(v,u)=>v===null||v===undefined?'–':v===true?'yes':v===false?'no':typeof v==='number'?String(v)+(u?' '+u:''):v===''?'–':String(v);
async function livePoll(){if(lvFrozen)return;try{LV=await(await fetch('/api/live',{cache:'no-store'})).json()}catch(e){return}
LV.rows.forEach(r=>{const k=r[0]+'|'+r[1],v=r[2];if(typeof v!=='number')return;const m=lvMM[k];if(!m)lvMM[k]={lo:v,hi:v};else{if(v<m.lo)m.lo=v;if(v>m.hi)m.hi=v}});liveRender()}
function liveRender(){if(!LV)return;const q=$('#liveQ').value.trim().toLowerCase();
const rows=LV.rows.filter(r=>!q||(r[0]+' '+r[1]).toLowerCase().includes(q));const key=q+'#'+rows.map(r=>r[0]+r[1]).join('|');
if(key!==lvKey){lvKey=key;let g='',h='';rows.forEach((r,i)=>{if(r[0]!==g){g=r[0];h+=`<tr class="g"><td colspan="3">${esc(g)}</td></tr>`}
h+=`<tr><td>${esc(r[1])}</td><td id="lv${i}"></td><td id="lvm${i}" class="mm"></td></tr>`});$('#liveBody').innerHTML=h||'<tr><td colspan="3" class="note">Nothing matches.</td></tr>'}
rows.forEach((r,i)=>{const m=lvMM[r[0]+'|'+r[1]],c=$('#lv'+i);c.textContent=lvFmt(r[2],r[3]);c.className=r[2]===true?'yes':'';
$('#lvm'+i).innerHTML=m&&m.lo!==m.hi?esc(lvFmt(m.lo,r[3]))+'<br>'+esc(lvFmt(m.hi,r[3])):''})}
$('#liveQ').oninput=liveRender;
$('#liveFreeze').onclick=()=>{lvFrozen=!lvFrozen;$('#liveFreeze').textContent=lvFrozen?'Resume':'Freeze';$('#liveFreeze').classList.toggle('p',lvFrozen)};
$('#liveReset').onclick=()=>{lvMM={};liveRender()};
$('#liveCsv').onclick=()=>{if(!LV)return;const q=s=>'"'+String(s??'').replace(/"/g,"'")+'"';
const t='group,value,now,unit,min,max\n'+LV.rows.map(r=>{const m=lvMM[r[0]+'|'+r[1]];return[q(r[0]),q(r[1]),q(r[2]),q(r[3]),m?m.lo:'',m?m.hi:''].join(',')}).join('\n');
const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([t],{type:'text/csv'}));a.download='rover-live-'+new Date().toISOString().slice(0,19).replace(/:/g,'')+'.csv';a.click();setTimeout(()=>URL.revokeObjectURL(a.href),2000)};
// GNSS view: say plainly why it is empty instead of leaving a blank box
function dbgGnssState(){const e=$('#dbgState');if(dbgCh!=='gnss'||!S){e.hidden=true;return}
const J=['Off (1-0-2 switch)','Pololu power switch','GNSS module'];let m,bad=true;
if(S.j10!==2)m=`<b>GNSS reading is off.</b> J10 header use is set to “${J[S.j10]||S.j10}”. Set it to GNSS module in Settings › Power, save, then restart.`;
else if(!S.gnss.run)m='<b>J10 is set to GNSS, but reading starts after a restart.</b> Restart the rover (Firmware tab or the reset button).';
else if(!S.gnss.a){m='<b>Listening on IO42, nothing valid yet.</b> Every 2.5 s it tries another baud rate and says so below. Only those lines and no NMEA: check the module has 5 V, its TX is on IO42 and its G on GND.';bad=false}
else{m=`<b>Receiving</b> at ${S.gnss.baud||''} baud, ${S.gnss.sats} satellites${S.gnss.fix?', fix':', no fix yet (go outside)'}.`;bad=false}
e.className='banner '+(bad?'bad':'');e.innerHTML='<span>'+m+'</span>';e.hidden=false}
setInterval(()=>{if(tab==='debug')dbgGnssState()},1000);
const dur=s=>{const d=Math.floor(s/86400),h=Math.floor(s/3600)%24,m=Math.floor(s/60)%60;return(d?d+' d ':'')+h+' h '+m+' min'};
const bar=(p,warn)=>`<span style="display:inline-block;width:70px;height:8px;border-radius:4px;background:var(--line);vertical-align:middle;margin-left:6px"><span style="display:block;height:8px;border-radius:4px;width:${Math.min(100,p)}%;background:${p>=warn?'var(--bad)':'var(--ok)'}"></span></span>`;
async function sysPoll(){try{const y=await(await fetch('/api/system',{cache:'no-store'})).json();
const mem=(m,label)=>m.total?`<div class="kv"><span>${label}</span><span>${kb(m.free)} free of ${kb(m.total)}${bar(100-m.free/m.total*100,85)}</span></div><div class="kv"><span>&nbsp;&nbsp;lowest free / largest block</span><span>${kb(m.min)} / ${kb(m.largest)}</span></div>`:`<div class="kv"><span>${label}</span><span>not found</span></div>`;
const cd=y.coredump?`<div class="banner bad" style="margin:8px 0"><span><b>A crash dump is stored</b> (task ${esc(y.coredump.task||'?')}, PC ${y.coredump.pc||'?'}). Backtrace: <code>${esc(y.coredump.backtrace||'')}</code></span>
<a class="b" href="/api/system/coredump">Download</a><button class="b" id="cdErase">Erase</button></div>`:'<p class="note">No crash dump stored.</p>';
const idle=t=>t.name.startsWith('IDLE')?1:0;const rows=y.tasks.sort((a,b)=>idle(a)-idle(b)||b.cpu-a.cpu).map(t=>{const low=t.stack&&t.stackFree<t.stack*0.15||t.stackFree<600;
return `<tr><td class="mono" style="white-space:nowrap">${esc(t.name)}</td><td>${t.core<0?'any':t.core}</td><td>${t.prio}</td><td style="text-align:left">${t.state}</td><td style="white-space:nowrap">${t.cpu.toFixed(1)} %</td>
<td${low?' style="color:var(--bad);font-weight:600"':''}>${t.stackFree} B${t.stack?' of '+t.stack:''}</td></tr>`}).join('');
$('#sysView').innerHTML=`<div class="grid" style="margin:8px 0">
<div class="card"><h2>Processor</h2><div class="kv"><span>Core 0 (network, web)</span><span>${y.load[0]<0?'–':y.load[0].toFixed(0)+' %'}${y.load[0]<0?'':bar(y.load[0],80)}</span></div>
<div class="kv"><span>Core 1 (control loop)</span><span>${y.load[1]<0?'–':y.load[1].toFixed(0)+' %'}${y.load[1]<0?'':bar(y.load[1],80)}</span></div>
<div class="kv"><span>Chip temperature</span><span>${y.temp.toFixed(0)} °C</span></div><div class="kv"><span>Chip</span><span>${esc(y.chip)}</span></div></div>
<div class="card"><h2>Memory</h2>${mem(y.heap,'Internal RAM')}${mem(y.psram,'PSRAM')}${(y.lowMarks||[]).length?`<div class="kv"><span>RAM low points since start</span><span></span></div>`+y.lowMarks.slice().reverse().map(m=>`<div class="kv"><span class="note">&nbsp;&nbsp;${m.kb.toFixed(1)} KB at ${Math.floor(m.s/60)} min ${m.s%60} s</span><span class="note" style="text-align:right">${esc(m.at)}</span></div>`).join(''):''}
<div class="kv"><span>Program</span><span>${kb(y.flash.app)} of ${kb(y.flash.slot)} (${esc(y.flash.running)})</span></div><div class="kv"><span>Flash chip</span><span>${kb(y.flash.size)}</span></div></div>
<div class="card"><h2>Running</h2><div class="kv"><span>Uptime</span><span>${dur(y.uptime)}</span></div><div class="kv"><span>Last restart</span><span>${esc(y.reset)}</span></div>
<div class="kv"><span>Power-ups</span><span>${y.boots}</span></div><div class="kv"><span>Firmware</span><span>${esc(y.fw)}</span></div><div class="kv"><span>Built</span><span>${esc(y.built)}</span></div>
<div class="kv"><span>ESP-IDF / Arduino core</span><span>${esc(y.idf)} / ${esc(y.arduino)}</span></div><div class="kv"><span>MAC</span><span class="mono">${y.mac}</span></div></div></div>
${cd}<div style="overflow-x:auto"><table><thead><tr><th>Task</th><th>Core</th><th>Prio</th><th style="text-align:left">State</th><th>CPU</th><th>Stack free (least ever)</th></tr></thead><tbody>${rows}</tbody></table></div>`;
const e=$('#cdErase');if(e)e.onclick=async()=>{if(!confirm('Erase the stored crash dump?'))return;await post('/api/system/coredump/erase');sysPoll()}}catch(x){}}
$('#dbgPause').onclick=e=>{dbgPaused=!dbgPaused;e.target.textContent=dbgPaused?'Resume':'Pause'};
$('#dbgClear').onclick=()=>{$('#dbgOut').textContent=''};
$('#i2cScan').onclick=async()=>{$('#i2cTable').innerHTML='<p class="note">Scanning…</p>';const r=await(await fetch('/api/debug/i2c-scan')).json();
$('#i2cTable').innerHTML='<div style="overflow-x:auto"><table><thead><tr><th>Address</th><th>Chip</th><th>Answers</th><th>Errors since power-up</th></tr></thead><tbody>'+
r.devices.map(d=>`<tr><td class="mono">${d.addr}</td><td style="text-align:left">${esc(d.name)}</td><td>${d.present?'yes':(d.expected?'<b>missing</b>':'no')}</td><td>${d.errors}</td></tr>`).join('')+
'</tbody></table></div><p class="note">Scan took '+r.ms+' ms.</p>'};

// ---- firmware
$('#fwBtn').onclick=()=>{const file=$('#fwFile').files[0];if(!file){$('#fwMsg').textContent='Choose a .bin file first.';return}
const fd=new FormData();fd.append('firmware',file,file.name);const x=new XMLHttpRequest();const p=$('#fwProg');p.hidden=false;
x.upload.onprogress=e=>{if(e.lengthComputable)p.value=e.loaded/e.total*100};
x.onload=()=>{let ok=false;try{ok=JSON.parse(x.responseText).ok}catch(e){}$('#fwMsg').textContent=ok?'Installed. Restarting, the page reloads in 12 s.':'Install failed: '+x.responseText;
if(ok)setTimeout(()=>location.reload(),12000)};x.onerror=()=>$('#fwMsg').textContent='Upload failed. Check the connection.';
x.open('POST','/api/update');x.send(fd);$('#fwMsg').textContent='Uploading…'};

// ---- map: Web Mercator, OSM tiles when online, grid otherwise
const C=$('#mapC'),ctx=C.getContext('2d');let G=null,track=[],view={lat:0,lon:0,z:17,set:false},drawPts=null,tiles={};
const TS=256,ll2p=(la,lo,z)=>{const s=TS*2**z,sn=Math.sin(la*Math.PI/180);return[(lo+180)/360*s,(0.5-Math.log((1+sn)/(1-sn))/(4*Math.PI))*s]};
const p2ll=(x,y,z)=>{const s=TS*2**z,n=Math.PI-2*Math.PI*y/s;return[180/Math.PI*Math.atan(Math.sinh(n)),x/s*360-180]};
function sizeMap(){const r=C.getBoundingClientRect(),d=devicePixelRatio||1;C.width=r.width*d;C.height=r.height*d;drawMap()}
addEventListener('resize',()=>{if(tab==='map')sizeMap()});
async function loadGeo(){try{G=await(await fetch('/api/gnss')).json();track=await(await fetch('/api/gnss/track')).json();
if(!view.set){const p=G.fix?[G.lat,G.lon]:G.home?G.home:G.fence.length?G.fence[0]:null;if(p){view.lat=p[0];view.lon=p[1];view.set=true}}
const inf=G.enabled?(G.active?(G.fix?`Fix ${G.fix}, ${G.sats} satellites, HDOP ${G.hdop.toFixed(1)}, ${G.speed.toFixed(1)} m/s`+(G.homeDist>=0?`, ${G.homeDist.toFixed(0)} m from home`:'')+(G.fence.length?(G.outside?', OUTSIDE the geofence':', inside the geofence'):''):`No fix yet, ${G.sats} satellites`):'No data from the GNSS module on J10'):'GNSS is off: set Settings › Power › J10 to GNSS module and restart.';
$('#gInfo').textContent=inf;drawMap()}catch(e){}if(tab==='map')setTimeout(loadGeo,2000)}
function toScr(la,lo){const d=devicePixelRatio||1,[cx,cy]=ll2p(view.lat,view.lon,view.z),[x,y]=ll2p(la,lo,view.z);return[(x-cx)*d+C.width/2,(y-cy)*d+C.height/2]}
function fromScr(sx,sy){const d=devicePixelRatio||1,[cx,cy]=ll2p(view.lat,view.lon,view.z);return p2ll(cx+(sx*d-C.width/2)/d,cy+(sy*d-C.height/2)/d,view.z)}
function drawMap(){if(tab!=='map'||!C.width)return;const d=devicePixelRatio||1,W=C.width,H=C.height,cs=getComputedStyle(document.body);
ctx.fillStyle=cs.getPropertyValue('--card');ctx.fillRect(0,0,W,H);const z=view.z,[cx,cy]=ll2p(view.lat,view.lon,z);
// grid + scale bar
const mpp=156543.03*Math.cos(view.lat*Math.PI/180)/2**z;let step=10;for(const s of[1,2,5,10,20,50,100,200,500,1000,2000,5000])if(s/mpp>60){step=s;break}
ctx.strokeStyle=cs.getPropertyValue('--line');ctx.lineWidth=1;const gp=step/mpp*d;
{for(let x=(W/2)%gp;x<W;x+=gp){ctx.beginPath();ctx.moveTo(x,0);ctx.lineTo(x,H);ctx.stroke()}for(let y=(H/2)%gp;y<H;y+=gp){ctx.beginPath();ctx.moveTo(0,y);ctx.lineTo(W,y);ctx.stroke()}}
if($('#mTiles').checked&&view.set){const n=2**z,x0=Math.floor((cx-W/2/d)/TS),x1=Math.floor((cx+W/2/d)/TS),y0=Math.floor((cy-H/2/d)/TS),y1=Math.floor((cy+H/2/d)/TS);
for(let tx=x0;tx<=x1;tx++)for(let ty=y0;ty<=y1;ty++){if(ty<0||ty>=n)continue;const k=z+'/'+((tx%n+n)%n)+'/'+ty;let im=tiles[k];
if(!im){im=new Image();im.onload=()=>drawMap();im.src='https://tile.openstreetmap.org/'+k+'.png';tiles[k]=im}
if(im.complete&&im.naturalWidth)ctx.drawImage(im,(tx*TS-cx)*d+W/2,(ty*TS-cy)*d+H/2,TS*d,TS*d)}}
ctx.fillStyle=cs.getPropertyValue('--fg');ctx.fillRect(12*d,H-14*d,gp,3*d);ctx.font=(12*d)+'px system-ui';ctx.fillText(step+' m',12*d,H-20*d);
if(!view.set){ctx.fillText('No position yet',W/2-50*d,H/2);return}
const acc=cs.getPropertyValue('--acc'),bad=cs.getPropertyValue('--bad'),ok=cs.getPropertyValue('--ok');
const poly=(pts,close,col,fill)=>{if(!pts.length)return;ctx.beginPath();pts.forEach((p,i)=>{const[x,y]=toScr(p[0],p[1]);i?ctx.lineTo(x,y):ctx.moveTo(x,y)});if(close)ctx.closePath();
ctx.strokeStyle=col;ctx.lineWidth=2.5*d;ctx.stroke();if(fill){ctx.globalAlpha=.12;ctx.fillStyle=col;ctx.fill();ctx.globalAlpha=1}};
if(G&&G.fence.length)poly(G.fence,true,G.outside?bad:ok,true);
if(drawPts){poly(drawPts,false,acc,false);drawPts.forEach(p=>{const[x,y]=toScr(p[0],p[1]);ctx.fillStyle=acc;ctx.beginPath();ctx.arc(x,y,5*d,0,7);ctx.fill()})}
if(track.length>1){ctx.globalAlpha=.7;poly(track,false,acc,false);ctx.globalAlpha=1}
if(G&&G.home){const[x,y]=toScr(G.home[0],G.home[1]);ctx.fillStyle=cs.getPropertyValue('--fg');ctx.fillRect(x-6*d,y-6*d,12*d,12*d);ctx.fillText('Home',x+9*d,y+4*d)}
if(G&&G.fix){const[x,y]=toScr(G.lat,G.lon),a=((S&&S.hdgOk)?S.hdg:(G.course||0))*Math.PI/180;ctx.save();ctx.translate(x,y);ctx.rotate(a);ctx.fillStyle=acc;ctx.strokeStyle='#fff';ctx.lineWidth=2*d;
ctx.beginPath();ctx.moveTo(0,-14*d);ctx.lineTo(9*d,10*d);ctx.lineTo(0,5*d);ctx.lineTo(-9*d,10*d);ctx.closePath();ctx.fill();ctx.stroke();ctx.restore()}}
let CM=null;
async function loadCompass(){try{CM=await(await fetch('/api/compass')).json();
$('#cNeedle').setAttribute('transform','rotate('+(CM.found?CM.heading:0)+')');
$('#cHead').textContent=CM.found?Math.round(CM.heading)+'° '+hdgName(CM.heading):'–';
$('#cInfo').textContent=!CM.found?'No compass found. Check SDA/SCL and the Debug tab › I2C scan (QMC5883L at 0x0D).':
CM.calibrating?`Turning… span X ${CM.span[0].toFixed(0)} µT, Y ${CM.span[1].toFixed(0)} µT (both should reach about 40)`:
(!CM.calibrated?'Not calibrated yet: the heading can be off by a lot.':CM.disturbed?`Disturbed: field ${CM.horizontal.toFixed(0)} µT, calibrated ${CM.calField.toFixed(0)} µT. Steel or current nearby, heading unreliable.`:`Calibrated, field ${CM.horizontal.toFixed(0)} µT. Declination ${CM.declination>=0?'+':''}${CM.declination}°.`)+
` Raw ${CM.raw.map(v=>v.toFixed(1)).join(' / ')} µT.`;
$('#cMsg').textContent=CM.message||'';$('#cStart').hidden=CM.calibrating;$('#cFinish').hidden=$('#cCancel').hidden=!CM.calibrating;$('#cStart').disabled=!CM.found}catch(e){}
if(tab==='map')setTimeout(loadCompass,300)}
const ccal=async a=>{const r=await jpost('/api/compass/cal',{action:a});if(!r.ok)$('#cMsg').textContent=r.error||'Failed'};
$('#cStart').onclick=()=>ccal('start');$('#cFinish').onclick=()=>ccal('finish');$('#cCancel').onclick=()=>ccal('cancel');
$('#cClear').onclick=()=>{if(confirm('Forget the compass calibration?'))ccal('clear')};
let drag=null;C.onpointerdown=e=>{C.setPointerCapture(e.pointerId);drag={x:e.clientX,y:e.clientY,moved:false}};
C.onpointermove=e=>{if(!drag)return;const dx=e.clientX-drag.x,dy=e.clientY-drag.y;if(Math.abs(dx)+Math.abs(dy)>3)drag.moved=true;if(!drag.moved)return;
const[cx,cy]=ll2p(view.lat,view.lon,view.z);[view.lat,view.lon]=p2ll(cx-dx,cy-dy,view.z);view.set=true;drag.x=e.clientX;drag.y=e.clientY;drawMap()};
C.onpointerup=e=>{if(drag&&!drag.moved&&drawPts){const r=C.getBoundingClientRect();if(drawPts.length<16)drawPts.push(fromScr(e.clientX-r.left,e.clientY-r.top));drawMap()}drag=null};
C.onwheel=e=>{e.preventDefault();view.z=Math.max(3,Math.min(19,view.z+(e.deltaY<0?1:-1)));drawMap()};
$('#mZin').onclick=()=>{view.z=Math.min(19,view.z+1);drawMap()};$('#mZout').onclick=()=>{view.z=Math.max(3,view.z-1);drawMap()};
$('#mTiles').onchange=drawMap;$('#mCenter').onclick=()=>{if(G&&G.fix){view.lat=G.lat;view.lon=G.lon;view.set=true;drawMap()}};
$('#hHere').onclick=async()=>{const r=await jpost('/api/gnss/home',{action:'here'});if(!r.ok)alert(r.error||'Not set');loadGeo()};
$('#hClear').onclick=async()=>{await post('/api/gnss/home',{action:'clear'});loadGeo()};
const drawMode=on=>{drawPts=on?[]:null;['#fSave','#fUndo','#fCancel'].forEach(s=>$(s).hidden=!on);$('#fDraw').hidden=on;drawMap()};
$('#fDraw').onclick=()=>{if(!view.set){alert('No position on the map yet.');return}drawMode(true)};$('#fCancel').onclick=()=>drawMode(false);
$('#fUndo').onclick=()=>{drawPts.pop();drawMap()};
$('#fSave').onclick=async()=>{if(drawPts.length<3){alert('A geofence needs at least 3 corners.');return}
const r=await jpost('/api/gnss/fence',{pts:drawPts.map(p=>p[0].toFixed(7)+','+p[1].toFixed(7)).join(';')});if(!r.ok)alert(r.error||'Not saved');drawMode(false);loadGeo()};
$('#fClear').onclick=async()=>{if(!confirm('Remove the geofence?'))return;await post('/api/gnss/fence',{pts:''});loadGeo()};

post('/api/time',{t:Math.floor(Date.now()/1000)});
poll();startWs();
}
</script></body></html>)rawpage";
