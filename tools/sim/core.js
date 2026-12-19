function drive(p){
  const r=p.D/2000, Kvr=p.Kv*2*Math.PI/60, Kt=1/Kvr, W=p.m*G, N=W/4;
  const th=Math.atan(p.grade/100), meq=p.m+4*p.J/(r*r);
  const Fres=W*(Math.sin(th)+p.crr*Math.cos(th)), Fgrip=p.mu*N*Math.cos(th);
  const vcap=p.vcap/3.6, dt=0.002, out=[];
  let v=0,ws=0,t=0,cmd=0,integ=0,Ipk=0,Ibpk=0,spin=false,batOver=0,t90=null,d=0,I=0,Ib=0,Vb=p.V;
  const n=Math.round(p.T/dt);
  for(let i=0;i<=n;i++){
    cmd=Math.min(1,cmd+p.ramp*dt);
    const vt=cmd*vcap, E=v/r/Kvr;
    integ=Math.max(-0.3,Math.min(0.3,integ+0.6*(vt-ws)*dt));          // speed loop on hall pulses
    const dw=Math.max(0,Math.min(1,(vt/r/Kvr)/p.V+0.25*(vt-ws)+integ));
    d+=Math.max(-4*dt,Math.min(4*dt,dw-d));
    for(let k=0;k<4;k++){I=(d*Vb-E)/p.R;I=Math.max(0,Math.min(I,p.Ilim));Vb=p.V-p.Rb*4*d*I;}
    const Ispin=Fgrip*r/Kt+p.I0;                                          // above this the tyre slips
    if(I>Ispin){I=Ispin;spin=true;ws=Math.max(v,(d*Vb-I*p.R)*Kvr*r);}else ws=v;
    const F=Math.min(Kt*Math.max(0,I-p.I0)/r,Fgrip);
    v=Math.max(0,v+(4*F-Fres)/meq*dt);
    Ib=4*d*I;Ipk=Math.max(Ipk,I);Ibpk=Math.max(Ibpk,Ib);if(Ib>p.Ibat)batOver+=dt;
    if(t90===null&&cmd>=1&&v>=0.9*vcap)t90=t;
    if(i%25==0)out.push([t,v*3.6,I,Ib,ws*3.6]);
    t+=dt;
  }
  const Fcur=4*Kt*(p.Ilim-p.I0)/r, Fcont=4*Kt*(p.Icont-p.I0)/r;
  const grade=F=>solveGrade(x=>F-W*(Math.sin(x)+p.crr*Math.cos(x)));
  const Tw=W*p.crr/4*r, Ic=Tw/Kt+p.I0, wc=vcap/r;
  const Ibc=4*(Ic*(wc/Kvr)+Ic*Ic*p.R)/p.V, hours=p.Ah*0.8/Math.max(Ibc+p.Iaux,0.01);
  return {Kt,vend:v*3.6,t90,Ipk,Ibpk,spin,batOver,out,gradeCur:grade(Fcur),gradeGrip:Math.atan(Math.max(0,p.mu-p.crr)),gradeCont:grade(Fcont),Ibc,hours};
}
function solveGrade(f){
  if(f(0)<0)return 0;let lo=0,hi=80*Math.PI/180;if(f(hi)>=0)return hi;
  for(let i=0;i<50;i++){const m=(lo+hi)/2;if(f(m)>=0)lo=m;else hi=m}return lo}
function turn(p){
  const r=p.D/2000, Kt=60/(2*Math.PI*p.Kv), Kvr=1/Kt, W=p.m*G, N=W/4;
  const F=p.muLat*W*p.L/(4*p.Tr), grip=p.mu*N, I=F*r/Kt+p.I0;
  const wheelV=p.vcap/3.6*p.turnCap, E=wheelV/r/Kvr;
  const Ib=4*(I*E+I*I*p.R)/p.V;
  return {F,grip,I,Ib,ratio:F/grip,yaw:2*wheelV/(p.Tr/1000)*180/Math.PI};
}
function loads(p,dr,tu){
  const r=p.D/2000, Kt=60/(2*Math.PI*p.Kv), W=p.m*G, N=W/4;
  const k=p.k*1000, arm=(p.a+8)/1000, s=0.062;
  const mw=p.m/2*G, h=p.h/1000;
  const Fdrop=mw+Math.sqrt(mw*mw+2*k*mw*h);              // peak tyre force on each landing wheel
  const Fbump=p.vhit*Math.sqrt(k*p.m/2);
  const Tstall=Kt*(p.Ilim-p.I0);
  const Fp=p.torque/(0.25*0.004);
  const A9021=Math.PI/4*(144-20.25), A125=Math.PI/4*(81-20.25);
  const Zax=0.85*Math.PI*4096/32, wflat=2*Math.sqrt(8.15*8.15-5.55*5.55);
  const N_=x=>Math.round(x).toLocaleString('en')+' N', MPa=x=>x.toFixed(1)+' MPa';
  const cases=[
    {id:'static',Fz:N,Fy:0,Fx:0,T:0},
    {id:'turn',Fz:N,Fy:p.muLat*N,Fx:tu.F,T:tu.F*r},
    {id:'stall',Fz:N,Fy:0,Fx:Math.min(Tstall/r,p.mu*N),T:Tstall},
    {id:'drop',Fz:Fdrop,Fy:0,Fx:0,T:0},
    {id:'bump',Fz:N,Fy:0,Fx:Fbump,T:Tstall},
  ];
  for(const c of cases){
    const Mx=c.Fz*arm+c.Fy*r, Mz=c.Fx*arm;
    c.R2v=Mx/s; c.R1v=c.Fz+c.R2v; c.R2h=Mz/s; c.R1h=c.Fx+c.R2h;
    const extra=0.61*c.R2v, Mnose=Math.hypot(c.Fz*p.a/1000+c.Fy*r,c.Fx*p.a/1000);
    c.checks=[
      {name:'Clamp halves stay shut',why:'extra pull on the inner clamp bolt vs. its tightening force',load:extra,cap:Fp,fmt:N_},
      {name:'Heat-set insert',why:'total pull on the inner M4×30 vs. insert pull-out',load:Fp+extra,cap:2000,fmt:N_},
      {name:'PETG under clamp-bolt washer',why:'Ø12 DIN 9021 washer pressing on the bottom half',load:(Fp+extra)/A9021,cap:40,fmt:MPa},
      {name:'PETG under neck-bolt washer',why:'Ø9 DIN 125 washer in the bore seat',load:(Fp+c.R2v)/A125,cap:40,fmt:MPa},
      {name:'Neck bolt T-nut',why:'pull on the slide-in nut in the cross member',load:Fp+c.R2v,cap:1500,fmt:N_},
      {name:'Bore wall at the nose',why:'axle pressing into the top half',load:Math.hypot(c.R1v,c.R1h)/(16.3*15),cap:40,fmt:MPa},
      {name:'Clamp sliding on the frame',why:'push along travel vs. 2 frame bolts (friction + bolt bearing)',load:c.R1h,cap:2*(0.3*Fp+1440),fmt:N_},
      {name:'D-flat edge',why:'axle twisting against the flat',load:(c.T/(0.667*wflat/1000))/(2*43),cap:40,fmt:MPa},
      {name:'Steel axle at the nose',why:'bending stress, D-shaped Ø16',load:Mnose*1000/Zax,cap:350,fmt:MPa},
    ];
  }
  return {cases,Fp,Fdrop,Fbump,Tstall};
}
