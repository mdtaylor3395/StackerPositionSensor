#pragma once
// Web UI, served at "/". Talks to /api/status, /api/config, /api/network.
static const char PAGE_HTML[] = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Compass</title>
<style>
:root{--bg:#0f1419;--card:#182029;--line:#2a3542;--fg:#e6edf3;--mut:#8b98a5;--acc:#4aa3ff;--ok:#3fb950;--warn:#d29922;--bad:#f85149}
*{box-sizing:border-box}body{margin:0;font:14px/1.4 system-ui,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--fg)}
header{display:flex;flex-wrap:wrap;gap:10px;align-items:center;padding:12px 18px;border-bottom:1px solid var(--line);position:sticky;top:0;background:var(--bg);z-index:2}
header h1{font-size:18px;margin:0 12px 0 0}
.pill{padding:2px 9px;border-radius:99px;font-size:12px;border:1px solid var(--line);color:var(--mut)}
.pill.ok{color:var(--ok);border-color:#2e5f38}.pill.bad{color:var(--bad);border-color:#6e2b2b}.pill.warn{color:var(--warn);border-color:#6b5420}
.sp{flex:1}
main{display:grid;grid-template-columns:repeat(auto-fit,minmax(340px,1fr));gap:16px;padding:16px 18px;max-width:1400px;margin:0 auto}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:16px}
.card h2{font-size:13px;letter-spacing:.06em;text-transform:uppercase;color:var(--mut);margin:0 0 12px}
.wide{grid-column:1/-1}
.big{font-size:44px;font-weight:600;font-variant-numeric:tabular-nums;line-height:1}
.mut{color:var(--mut)}.num{font-variant-numeric:tabular-nums}
table{width:100%;border-collapse:collapse}td,th{padding:5px 6px;border-bottom:1px solid var(--line);text-align:left}
th{color:var(--mut);font-weight:500;font-size:12px}td.r,th.r{text-align:right}
.row{display:flex;gap:16px;align-items:center;flex-wrap:wrap}
label{display:block;color:var(--mut);font-size:12px;margin:10px 0 4px}
input,select{background:#0f1419;color:var(--fg);border:1px solid var(--line);border-radius:6px;padding:6px 8px;font:inherit;width:100%}
input[type=range]{padding:0}input[type=checkbox]{width:auto}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:0 12px}.grid3{display:grid;grid-template-columns:repeat(3,1fr);gap:0 10px}
button{background:#22303d;color:var(--fg);border:1px solid var(--line);border-radius:6px;padding:7px 14px;font:inherit;cursor:pointer}
button:hover{border-color:var(--acc)}button.pri{background:var(--acc);border-color:var(--acc);color:#04111f;font-weight:600}
button.dng{color:var(--bad)}button:disabled{opacity:.4;cursor:default}
.btns{display:flex;gap:8px;flex-wrap:wrap;margin-top:14px}
.bar{height:8px;background:#0f1419;border-radius:4px;overflow:hidden;border:1px solid var(--line)}.bar>i{display:block;height:100%;background:var(--acc);width:0}
.msg{margin-top:10px;font-size:13px;min-height:1.2em}
svg text{fill:var(--fg);font-size:11px;text-anchor:middle;dominant-baseline:central}
#rose{transition:transform .25s linear;transform-box:view-box;transform-origin:0 0}
.hint{font-size:12px;color:var(--mut);margin-top:6px}
</style></head><body>
<header><h1>Compass</h1>
<span class="pill" id="pLink">link</span><span class="pill" id="pAcc">accel</span><span class="pill" id="pMag">mag</span><span class="pill" id="pCal">calibration</span><span class="pill" id="pGps">GPS</span>
<span class="sp"></span><span class="mut num" id="hIp"></span><span class="mut num" id="hUp"></span></header>
<main>

<section class="card"><h2>Heading</h2>
<div class="row">
<svg viewBox="-110 -110 220 220" width="220" height="220">
<circle r="104" fill="#0f1419" stroke="#2a3542"/>
<g id="rose"></g>
<path d="M0,-108 L-7,-94 L7,-94Z" fill="#f85149"/>
<line x1="0" y1="-60" x2="0" y2="60" stroke="#2a3542"/><line x1="-60" y1="0" x2="60" y2="0" stroke="#2a3542"/>
</svg>
<div><div class="mut">True heading</div><div class="big" id="hdg">--</div>
<div class="mut" style="margin-top:10px">Magnetic <span class="num" id="mhdg">--</span></div>
<div class="mut">Field <span class="num" id="fld">--</span> mG</div></div>
</div></section>

<section class="card"><h2>GPS heading (RTK)</h2>
<div class="row">
<svg viewBox="-70 -70 140 140" width="140" height="140">
<circle r="64" fill="#0f1419" stroke="#2a3542"/>
<text y="-54" style="font-size:13px;font-weight:700;fill:#f85149">N</text><text x="54" style="fill:#8b98a5">E</text><text y="54" style="fill:#8b98a5">S</text><text x="-54" style="fill:#8b98a5">W</text>
<g id="garr"><line x1="0" y1="36" x2="0" y2="-38" stroke="#4aa3ff" stroke-width="5" stroke-linecap="round"/><path d="M0,-50 L-10,-32 L10,-32Z" fill="#4aa3ff"/><circle cy="36" r="5" fill="#8b98a5"/></g></svg>
<div><div class="mut">Base → rover heading</div><div class="big" id="ghdg">--</div>
<div class="mut" style="margin-top:10px">± <span class="num" id="gacc">--</span>° · <span id="grtk">--</span></div></div>
</div>
<table style="margin-top:12px">
<tr><td class="mut">Baseline length</td><td class="r num" id="glen"></td></tr>
<tr><td class="mut">Baseline pitch (rover up +)</td><td class="r num" id="gpit"></td></tr>
<tr><td class="mut">Rover from base N / E / D (m)</td><td class="r num" id="gned"></td></tr>
<tr><td class="mut">Satellites base / rover</td><td class="r num" id="gsv"></td></tr>
<tr><td class="mut">Base position</td><td class="r num" id="gpos"></td></tr>
<tr><td class="mut">Heading before offset</td><td class="r num" id="graw"></td></tr>
<tr><td class="mut">Data age</td><td class="r num" id="gage"></td></tr></table>
<div class="msg" id="gMsg" style="color:var(--warn)"></div>
<div class="grid2"><div><label>GPS heading offset (°)</label><input id="f116" type="number" step="0.1" min="-360" max="360"></div>
<div class="btns" style="align-items:end"><button class="pri" onclick="saveGps()">Save</button></div></div>
<div class="hint">Heading points from the base antenna (0x42) to the rover antenna (0x43). Use 180 if they are mounted the other way round. Only trust the heading while it is shown as RTK fixed (status bit 2).</div>
</section>

<section class="card"><h2>Attitude</h2>
<div class="row">
<svg viewBox="-70 -70 140 140" width="140" height="140">
<circle r="64" fill="#0f1419" stroke="#2a3542"/><circle r="21" fill="none" stroke="#2a3542"/><circle r="42" fill="none" stroke="#2a3542"/>
<line x1="0" y1="-64" x2="0" y2="64" stroke="#2a3542"/><line x1="-64" y1="0" x2="64" y2="0" stroke="#2a3542"/>
<circle id="bub" r="8" fill="#4aa3ff"/><text y="-56" style="font-size:9px;fill:#8b98a5">FWD</text></svg>
<div><div class="mut">Pitch</div><div class="big" style="font-size:30px" id="pit">--</div>
<div class="mut" style="margin-top:8px">Roll</div><div class="big" style="font-size:30px" id="rol">--</div></div>
</div>
<table style="margin-top:12px"><tr><th></th><th class="r">X</th><th class="r">Y</th><th class="r">Z</th></tr>
<tr><td>Accel, body (mg)</td><td class="r num" id="ax"></td><td class="r num" id="ay"></td><td class="r num" id="az"></td></tr>
<tr><td>Mag, body (mG)</td><td class="r num" id="mx"></td><td class="r num" id="my"></td><td class="r num" id="mz"></td></tr>
<tr><td class="mut">Accel, raw sensor</td><td class="r num mut" id="rax"></td><td class="r num mut" id="ray"></td><td class="r num mut" id="raz"></td></tr>
<tr><td class="mut">Mag, raw sensor</td><td class="r num mut" id="rmx"></td><td class="r num mut" id="rmy"></td><td class="r num mut" id="rmz"></td></tr>
</table><div class="hint">Bubble shows the high side. Level &amp; flat: pitch 0, roll 0, accel Z about +1000 mg.</div></section>

<section class="card"><h2>Calibration</h2>
<div id="calIdle"><div>Mount the compass where it will live, press <b>Start</b>, then slowly rotate it through every orientation (roll it over, stand it on each edge, turn it upside down) until all three bars fill. Then press <b>Finish</b>.</div></div>
<div id="calRun" style="display:none">
<div class="row"><b style="color:var(--warn)">Calibrating</b><span class="mut num" id="calT"></span></div>
<div class="grid3" style="margin-top:8px">
<div><label>X span</label><div class="bar"><i id="bx"></i></div></div>
<div><label>Y span</label><div class="bar"><i id="by"></i></div></div>
<div><label>Z span</label><div class="bar"><i id="bz"></i></div></div></div></div>
<div class="btns"><button class="pri" id="cStart" onclick="cmd(1)">Start</button><button id="cFin" onclick="cmd(2)">Finish</button>
<button id="cCan" onclick="cmd(3)">Cancel</button><button class="dng" onclick="if(confirm('Clear stored calibration?'))cmd(4)">Clear</button></div>
<div class="msg" id="calMsg"></div>
<table style="margin-top:8px"><tr><th></th><th class="r">X</th><th class="r">Y</th><th class="r">Z</th></tr>
<tr><td>Hard-iron offset (mG)</td><td class="r num" id="h0"></td><td class="r num" id="h1"></td><td class="r num" id="h2"></td></tr>
<tr><td>Soft-iron scale</td><td class="r num" id="s0"></td><td class="r num" id="s1"></td><td class="r num" id="s2"></td></tr></table>
</section>

<section class="card"><h2>Settings</h2>
<div class="grid2">
<div><label>Magnetic declination (° east +)</label><input id="f100" type="number" step="0.1" min="-180" max="180"></div>
<div><label>Heading offset (°)</label><input id="f101" type="number" step="0.1" min="-360" max="360"></div></div>
<label>Smoothing: <span id="fltV"></span>%</label><input id="f108" type="range" min="0" max="95" oninput="$('fltV').textContent=this.value">
<label>Accelerometer axes → body X (forward), Y (left), Z (up)</label>
<div class="grid3"><select id="f110"></select><select id="f111"></select><select id="f112"></select></div>
<label>Magnetometer axes → body X (forward), Y (left), Z (up)</label>
<div class="grid3"><select id="f113"></select><select id="f114"></select><select id="f115"></select></div>
<div class="hint">Each sensor axis must be used once. If you change the magnetometer mapping, run calibration again.</div>
<div class="btns"><button class="pri" onclick="saveSettings()">Save</button><button onclick="zeroHeading()">Zero heading here</button><button onclick="loadForms(true)">Revert</button></div>
<div class="msg" id="setMsg"></div></section>

<section class="card"><h2>Network</h2>
<label style="display:flex;gap:8px;align-items:center;color:var(--fg);font-size:14px"><input type="checkbox" id="nDhcp" onchange="netToggle()"> Use DHCP</label>
<div class="grid2" id="nStatic">
<div><label>IP address</label><input id="nIp"></div><div><label>Subnet mask</label><input id="nMask"></div>
<div><label>Gateway</label><input id="nGw"></div><div><label>DNS</label><input id="nDns"></div></div>
<table style="margin-top:12px"><tr><td class="mut">Current IP</td><td class="num" id="nCur"></td></tr><tr><td class="mut">MAC</td><td class="num" id="nMac"></td></tr>
<tr><td class="mut">Modbus TCP</td><td class="num" id="nMb"></td></tr></table>
<div class="btns"><button class="pri" onclick="saveNet()">Save &amp; reboot</button><button onclick="reboot()">Reboot</button></div>
<div class="hint">If a bad static address locks you out, send <b>n</b> on the USB serial port (115200 baud) to go back to DHCP.</div>
<div class="msg" id="netMsg"></div></section>

<section class="card wide"><h2>Modbus map</h2>
<div class="mut" style="margin-bottom:8px">0-based addresses, port 502, any unit ID. Live data (compass 0–14, GPS 20–37; 15–19 read as 0) is readable as Input Registers (FC4) and Holding Registers (FC3). Settings (100–116) are Holding Registers (FC3 read, FC6/FC16 write) and are saved to flash. All values are 16-bit, signed unless marked.</div>
<table id="map"><tr><th>Addr</th><th>Type</th><th>Name</th><th class="r">Raw</th><th class="r">Value</th><th>Units / notes</th></tr></table></section>
</main>
<script>
const $=id=>document.getElementById(id);
const LIVE=[[0,'True heading',10,'°, 0–3599, unsigned'],[1,'Pitch',10,'°, nose up +'],[2,'Roll',10,'°, right side down +'],[3,'Magnetic heading',10,'°, no declination'],
[4,'Mag X',1,'mG'],[5,'Mag Y',1,'mG'],[6,'Mag Z',1,'mG'],[7,'Accel X',1,'mg'],[8,'Accel Y',1,'mg'],[9,'Accel Z',1,'mg'],[10,'Field |B|',1,'mG'],
[11,'Status',0,'bits: 0 accel ok, 1 mag ok, 2 calibrating, 3 cal stored, 4 cal rejected'],[12,'Sample counter',1,'20 Hz, unsigned, wraps'],[13,'Uptime high word',1,'s, unsigned'],[14,'Uptime low word',1,'s, unsigned']];
const CFG=[[100,'Declination',10,'°, east +'],[101,'Heading offset',10,'°'],[102,'Hard-iron X',1,'mG'],[103,'Hard-iron Y',1,'mG'],[104,'Hard-iron Z',1,'mG'],
[105,'Scale X',1000,'×1000'],[106,'Scale Y',1000,'×1000'],[107,'Scale Z',1000,'×1000'],[108,'Smoothing',1,'% 0–95'],[109,'Command',0,'write 1 start cal, 2 finish, 3 cancel, 4 clear'],
[110,'Accel map → body X',0,'±1=X ±2=Y ±3=Z'],[111,'Accel map → body Y',0,''],[112,'Accel map → body Z',0,''],[113,'Mag map → body X',0,''],[114,'Mag map → body Y',0,''],[115,'Mag map → body Z',0,''],
[116,'GPS heading offset',10,'°, added to GPS heading']];
const GPSR=[[20,'GPS heading',10,'°, 0–3599, unsigned, base→rover + offset; use only when status bit 2 set'],[21,'GPS heading accuracy',100,'°, unsigned'],
[22,'Baseline length',1,'mm, unsigned'],[23,'Baseline pitch',10,'°, rover above base +'],[24,'Rover from base, north',1,'mm'],[25,'Rover from base, east',1,'mm'],[26,'Rover from base, down',1,'mm'],
[27,'RTK solution',0,'0 none, 1 float, 2 fixed'],[28,'GPS status',0,'bits: 0 base ok, 1 rover ok, 2 heading valid, 3 rel. pos valid, 4 RTK float, 5 RTK fixed, 6 base 3D fix, 7 rover 3D fix, 8 corrections missing, 9 stale'],
[29,'Base satellites',1,'unsigned'],[30,'Rover satellites',1,'unsigned'],[31,'Base latitude high word',0,'int32 deg×1e7'],[32,'Base latitude low word',0,''],
[33,'Base longitude high word',0,'int32 deg×1e7'],[34,'Base longitude low word',0,''],[35,'Base horizontal accuracy',1,'mm, unsigned (standalone fix)'],
[36,'Rel. position age',1,'ms, unsigned'],[37,'GPS update counter',1,'unsigned, wraps']];
const AX={1:'+X',[-1]:'−X',2:'+Y',[-2]:'−Y',3:'+Z',[-3]:'−Z'};
let S=null,cont=0,lastH=null,formsLoaded=false,busy=false;

// compass rose
(function(){let g='';for(let d=0;d<360;d+=5){const L=d%30?(d%10?4:8):13,a=d*Math.PI/180,s=Math.sin(a),c=-Math.cos(a);
g+=`<line x1="${s*100}" y1="${c*100}" x2="${s*(100-L)}" y2="${c*(100-L)}" stroke="${d%90?'#5b6875':'#e6edf3'}" stroke-width="${d%30?1:2}"/>`;
if(d%30==0){const t={0:'N',90:'E',180:'S',270:'W'}[d]||d,r=76;g+=`<text x="${s*r}" y="${c*r}" transform="rotate(${d} ${s*r} ${c*r})" style="${d%90?'':'font-size:15px;font-weight:700;'}${d==0?'fill:#f85149':''}">${t}</text>`}}
$('rose').innerHTML=g;})();
for(const id of[110,111,112,113,114,115])$('f'+id).innerHTML=[1,-1,2,-2,3,-3].map(v=>`<option value="${v}">${AX[v]}</option>`).join('');
$('map').innerHTML+=[...LIVE.map(r=>[...r,'IR/HR']),...GPSR.map(r=>[...r,'IR/HR']),...CFG.map(r=>[...r,'HR'])].map(r=>`<tr><td class="num">${r[0]}</td><td>${r[4]}</td><td>${r[1]}</td><td class="r num" id="mr${r[0]}"></td><td class="r num" id="mv${r[0]}"></td><td class="mut">${r[3]}</td></tr>`).join('');

const f1=v=>(v/10).toFixed(1);
function pill(id,cls,txt){const e=$(id);e.className='pill '+cls;e.textContent=txt}
function fmt(r,raw){if(r[2]===0){if(r[0]==11)return '0b'+raw.toString(2).padStart(5,'0');if(r[0]==28)return '0b'+raw.toString(2).padStart(10,'0');
 if(r[0]==27)return ['none','float','fixed'][raw]||raw;return r[0]>=110?AX[raw]||raw:''}
 return r[2]==1?raw:(raw/r[2]).toFixed(r[2]==1000?3:(r[2]==100?2:1))}

function render(s){
 S=s;const L=s.live,c=s.cfg,st=L[11];
 const h=L[0]/10;if(lastH===null)cont=h;else cont+=((h-lastH+540)%360)-180;lastH=h;
 $('rose').style.transform=`rotate(${-cont}deg)`;
 $('hdg').textContent=f1(L[0])+'°';$('mhdg').textContent=f1(L[3])+'°';$('fld').textContent=L[10];
 $('pit').textContent=f1(L[1])+'°';$('rol').textContent=f1(L[2])+'°';
 let bx=-L[2]/10*2.1,by=-L[1]/10*2.1;const m=Math.hypot(bx,by);if(m>56){bx*=56/m;by*=56/m}
 $('bub').setAttribute('cx',bx);$('bub').setAttribute('cy',by);
 ['mx','my','mz','ax','ay','az'].forEach((k,i)=>$(k).textContent=L[4+i]);
 ['rax','ray','raz'].forEach((k,i)=>$(k).textContent=s.raw.acc[i].toFixed(0));
 ['rmx','rmy','rmz'].forEach((k,i)=>$(k).textContent=s.raw.mag[i].toFixed(0));
 pill('pLink',s.net.link?'ok':'bad',s.net.link?'link up':'no link');
 pill('pAcc',st&1?'ok':'bad',st&1?'accel ok':'accel missing');pill('pMag',st&2?'ok':'bad',st&2?'mag ok':'mag missing');
 pill('pCal',st&4?'warn':(st&8?'ok':'warn'),st&4?'calibrating':(st&8?'calibrated':'not calibrated'));
 $('hIp').textContent=s.net.current+(s.net.dhcp?' (DHCP)':' (static)');
 const up=L[13]*65536+L[14];$('hUp').textContent='up '+Math.floor(up/3600)+'h '+Math.floor(up%3600/60)+'m';
 // calibration
 const ca=s.cal.active;$('calIdle').style.display=ca?'none':'';$('calRun').style.display=ca?'':'none';
 $('cStart').disabled=ca;$('cFin').disabled=!ca;$('cCan').disabled=!ca;
 if(ca){$('calT').textContent=`${s.cal.elapsed}s / ${s.cal.timeout}s`;
  const B=Math.max(250,Math.hypot(...s.raw.mag));['bx','by','bz'].forEach((k,i)=>$(k).style.width=Math.min(100,s.cal.span[i]/(2*B)*100)+'%');}
 else if(s.cal.rejected)$('calMsg').innerHTML='<span style="color:var(--bad)">Last calibration was rejected: not enough rotation on at least one axis. Try again and cover more orientations.</span>';
 for(let i=0;i<3;i++){$('h'+i).textContent=c[102+i];$('s'+i).textContent=(c[105+i]/1000).toFixed(3)}
 // map
 LIVE.forEach(r=>{$('mr'+r[0]).textContent=L[r[0]];$('mv'+r[0]).textContent=fmt(r,L[r[0]])});
 CFG.forEach(r=>{$('mr'+r[0]).textContent=c[r[0]];$('mv'+r[0]).textContent=fmt(r,c[r[0]])});
 // GPS
 const G=s.gpsLive,gs=G[8],gv=!!(gs&4),both=(gs&3)==3;
 pill('pGps',gv?'ok':(both?'warn':'bad'),gv?'GPS RTK fixed':(!both?'GPS missing':(gs&16?'GPS RTK float':'GPS no RTK')));
 $('ghdg').textContent=f1(G[0])+'°';$('ghdg').style.opacity=gv?1:.35;
 $('garr').setAttribute('transform',`rotate(${G[0]/10})`);$('garr').style.opacity=gv?1:.35;
 $('gacc').textContent=G[1]>=65535?'--':(G[1]/100).toFixed(2);$('grtk').textContent=['no RTK','RTK float','RTK fixed'][G[7]]||'';
 $('glen').textContent=(G[2]/1000).toFixed(3)+' m';$('gpit').textContent=f1(G[3])+'°';
 $('gned').textContent=[G[4],G[5],G[6]].map(v=>(v/1000).toFixed(3)).join(' / ');
 $('gsv').textContent=G[9]+' / '+G[10];
 $('gpos').textContent=s.gps.lat||s.gps.lon?`${s.gps.lat.toFixed(7)}, ${s.gps.lon.toFixed(7)} ±${(G[15]/1000).toFixed(1)} m`:'--';
 $('graw').textContent=s.gps.hdgRaw.toFixed(2)+'°';$('gage').textContent=G[16]>=65535?'--':G[16]+' ms';
 const gm=[];if(!(gs&1))gm.push('Base module (0x42) not found.');if(!(gs&2))gm.push('Rover module (0x43) not found. One-time setup: connect only one module and send g on the USB serial port.');
 if(both&&(gs&256))gm.push('Rover is missing base corrections: check the base TX2 → rover RX2 wire.');if(both&&(gs&512))gm.push('No data from rover.');
 if(both&&!(gs&512)&&!(gs&64))gm.push('Base has no 3D fix yet: check the antenna sky view.');
 $('gMsg').textContent=gm.join(' ');
 GPSR.forEach(r=>{const v=G[r[0]-20];$('mr'+r[0]).textContent=v;$('mv'+r[0]).textContent=fmt(r,v)});
 $('nCur').textContent=s.net.current;$('nMac').textContent=s.net.mac;$('nMb').textContent=s.net.current+':502';
 if(!formsLoaded)loadForms(false);
}
function loadForms(msg){if(!S)return;const c=S.cfg;
 $('f100').value=f1(c[100]);$('f101').value=f1(c[101]);$('f108').value=c[108];$('fltV').textContent=c[108];
 for(let a=110;a<=115;a++)$('f'+a).value=c[a];
 $('f116').value=f1(c[116]);
 const n=S.net;$('nDhcp').checked=n.dhcp;$('nIp').value=n.ip;$('nMask').value=n.mask;$('nGw').value=n.gw;$('nDns').value=n.dns;netToggle();
 formsLoaded=true;if(msg)$('setMsg').textContent='';}
function netToggle(){$('nStatic').style.opacity=$('nDhcp').checked?.4:1;$('nStatic').querySelectorAll('input').forEach(e=>e.disabled=$('nDhcp').checked)}

async function post(url,body){const r=await fetch(url,{method:'POST',body});const j=await r.json();if(!r.ok)throw new Error(j.error||r.status);return j}
async function sendCfg(pairs){const j=await post('/api/config',Object.entries(pairs).map(([k,v])=>k+'='+v).join('&'));render(j);return j}
async function cmd(n){$('calMsg').textContent='';try{await sendCfg({109:n});if(n==2){const ok=!S.cal.rejected;$('calMsg').innerHTML=ok?'<span style="color:var(--ok)">Calibration saved.</span>':''}if(n==4)$('calMsg').textContent='Calibration cleared.'}catch(e){$('calMsg').textContent='Error: '+e.message}}
async function saveGps(){try{await sendCfg({116:Math.round($('f116').value*10)});formsLoaded=false;loadForms();$('gMsg').innerHTML='<span style="color:var(--ok)">Saved.</span>'}catch(e){$('gMsg').textContent='Error: '+e.message}}
function validMap(v){return new Set(v.map(Math.abs)).size==3}
async function saveSettings(){
 const am=[110,111,112].map(a=>+$('f'+a).value),mm=[113,114,115].map(a=>+$('f'+a).value);
 if(!validMap(am)||!validMap(mm)){$('setMsg').innerHTML='<span style="color:var(--bad)">Each axis mapping must use X, Y and Z once.</span>';return}
 const p={100:Math.round($('f100').value*10),101:Math.round($('f101').value*10),108:$('f108').value};
 [110,111,112,113,114,115].forEach((a,i)=>p[a]=i<3?am[i]:mm[i-3]);
 try{await sendCfg(p);formsLoaded=false;loadForms();$('setMsg').innerHTML='<span style="color:var(--ok)">Saved.</span>'}catch(e){$('setMsg').textContent='Error: '+e.message}}
async function zeroHeading(){if(!S)return;let o=S.cfg[101]-S.live[3];o=((o+1800)%3600+3600)%3600-1800;
 try{await sendCfg({101:o});formsLoaded=false;loadForms();$('setMsg').innerHTML='<span style="color:var(--ok)">Heading offset set so the current direction reads 0.0° magnetic.</span>'}catch(e){$('setMsg').textContent='Error: '+e.message}}
const ipOk=s=>/^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/.test(s)&&s.split('.').every(x=>+x<=255);
async function saveNet(){
 const d=$('nDhcp').checked,f={ip:$('nIp').value.trim(),mask:$('nMask').value.trim(),gw:$('nGw').value.trim(),dns:$('nDns').value.trim()};
 if(!d)for(const[k,v]of Object.entries(f))if(!ipOk(v)){$('netMsg').innerHTML=`<span style="color:var(--bad)">Invalid ${k}: ${v}</span>`;return}
 if(!confirm(d?'Switch to DHCP and reboot? The address may change: check your router\'s DHCP leases or the USB serial output.':`Use static IP ${f.ip} and reboot?`))return;
 try{await post('/api/network','dhcp='+(d?1:0)+'&'+Object.entries(f).map(([k,v])=>k+'='+v).join('&'));
  $('netMsg').innerHTML=d?'Rebooting with DHCP…':`Rebooting… open <a style="color:var(--acc)" href="http://${f.ip}/">http://${f.ip}/</a>`}catch(e){$('netMsg').textContent='Error: '+e.message}}
async function reboot(){if(!confirm('Reboot the compass?'))return;try{await post('/api/reboot','');$('netMsg').textContent='Rebooting…'}catch(e){}}

async function poll(){if(!busy){busy=true;try{const r=await fetch('/api/status');render(await r.json())}catch(e){pill('pLink','bad','offline')}busy=false}}
setInterval(poll,250);poll();
</script></body></html>)rawliteral";
