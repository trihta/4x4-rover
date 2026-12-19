const G=9.81;eval(require('fs').readFileSync(__dirname+'/core.js','utf8'));
const DEF={m:27,D:180,Kv:16,R:0.55,I0:0.8,Ilim:20,Icont:8,V:48.1,Rb:0.12,J:0.006,Ibat:24,Ah:17.5,Iaux:1.2,pps:600,ppr:90,turnCap:0.5,L:370,Tr:420,a:35,k:150,h:50,vhit:1.0,torque:0.7};
for(const [nm,mu,crr,ml] of [['concrete',0.8,0.02,0.7],['grass',0.5,0.08,0.45]]) for(const grade of [0,20]){
const p={...DEF,grade,mu,crr,muLat:ml,ramp:1.5,vcap:600/90*Math.PI*0.18*3.6,T:5};
const d=drive(p),t=turn(p),L=loads(p,d,t);
console.log(nm,grade,'v',d.vend.toFixed(1),'t90',d.t90&&d.t90.toFixed(2),'Ipk',d.Ipk.toFixed(1),'Ib',d.Ibpk.toFixed(1),'spin',d.spin,'over',d.batOver.toFixed(2),'grip%',(Math.tan(d.gradeGrip)*100).toFixed(0),'h',d.hours.toFixed(1),'turn',t.F.toFixed(0),t.grip.toFixed(0),t.I.toFixed(1),t.Ib.toFixed(1),t.yaw.toFixed(0));
if(grade==0)for(const c of L.cases)console.log('  ',c.id,c.checks.map(k=>(k.cap/Math.max(k.load,1e-9)).toFixed(1)).join(' '));
}
