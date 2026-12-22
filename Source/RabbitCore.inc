R"RHCORE(globalThis.rh=(()=>{// A variation is a set of inherited addresses into the original stereo bands.
// Each generation splices independent time lines. No feedback gain or pitch oscillators.
const SR=48000, GEN=8, LANES=5, COUNT=1+GEN*LANES, STEPS=64;
const cap=(x,lo,hi)=>Math.min(hi,Math.max(lo,x));
const slot=(x,y)=>x===0?0:1+(x-1)*LANES+y;
const salt=(seed)=>()=>{seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed/4294967296};
function point(x,y) {
 x=cap(x,0,GEN);y=cap(y,0,LANES-1);
 let i=Math.floor(x),j=Math.floor(y),a=x-i,b=y-j;
 let weights={};
 for(let s=0;s<2;++s)for(let t=0;t<2;++t) {
   let w=(s?a:1-a)*(t?b:1-b); if(w===0)continue;
   let id=slot(i+s,j+t); weights[id]=(weights[id]||0)+w;
 }
 return weights;
}
function project(bank,x,y){
 let w=blend(bank,x,y), out=new Int16Array(bank[0].length),tmp=new Float32Array(out.length);
 for(let key in w){
   const a=bank[key], g=w[key];
   for(let i=0;i<a.length;++i)tmp[i]+=a[i]*g;
 }
 for(let i=0;i<out.length;++i)out[i]=Math.round(protect(tmp[i]/32768)*32768);
 return out;
}
function splitBands(pcm) {
 const edges=[58,98,157,231,337,479,670,960,1370,1920,2680,3900,5500,7950,11550,16600,SR/2];
 const size=pcm.length, full=Float32Array.from(pcm,n=>n/32768);
 const fb=[]; let last=new Float32Array(size);
 // Circular, zero-phase, complementary low-pass differences.
 function pass(a,f,dir) {
  const w=2*Math.PI*f/SR,al=Math.sin(w)*Math.SQRT1_2,c=Math.cos(w);
  const b0=(1-c)*.5/(1+al),a1=-2*c/(1+al),a2=(1-al)/(1+al);
  let pad=Math.min(size,16384);
  for(let ch=0;ch<2;ch++){
   let v=0,z=0;
   for(let i=-pad;i<size;i+=2){
    const p=(dir>0?(i<0?size+i:i):(i<0?-i-2:size-i-2))+ch;
    let u=a[p]*b0;let y=u+v;v=2*u-a1*y+z;z=u-a2*y;
    if(i>=0)a[p]=y;
   }
  }
 }
 for(const freq of edges){
  const lo=freq===SR/2?full:full.slice();
  if(lo!==full){pass(lo,freq,1);pass(lo,freq,-1)}
  const band=new Float32Array(size*2);
  for(let i=0;i<size;i++)band[i]=lo[i]-last[i];
  band.set(band.subarray(0,size),size);
  last=lo;
  let env=new Float32Array(STEPS*4),mean=0;
  for(let i=0;i<env.length;i++){
   let s=0,end=Math.floor((i+1)*size/env.length);
   for(let k=Math.floor(i*size/env.length);k<end;k++)s+=band[k]*band[k];
   env[i]=Math.sqrt(s);mean+=env[i];
  }
  for(let i=0;i<env.length;i++)env[i]/=mean/env.length+.000001;
  fb.push({band,env});
 }
 return fb;
}
// Each voice has its own edit density, temporal grammar and spectral contour.
function child(row,gen,parts,rng,previous){
 const bands=parts.length, next=[];
 const group=[1,4,2,1,2][row],pat=[
  [1,.75,1,.9,.68,.84,1,.9],[.79,.88,.98,1,.93,.94,.85,.8],
  [1,.53,.88,.96,.43,.82,1,.62],[.9,.24,1,.6,.16,1,.41,.85],
  [1,.24,.86,.37,.92,.47,1,.21]
 ][row];
 let pulse=Array.from({length:64},(_,s)=>pat[(s+(row===3?Math.floor(s/16)*3:0))%8]);
 let motive=Array.from({length:16},()=>Math.floor(rng()*16)*4);
 for(let b=0;b<bands;b++){
  let line=previous[b]?previous[b].slice():new Int32Array(STEPS);
  let low=b<3,mid=b>=3&&b<10,env=parts[b].env;
  const span=low?(row===3?2:4):group;
  let density=[.51,.37,.32,.44,.25][row]*(gen===1?1.45:.94);
  if(low)density*=[.54,.78,.78,.84,.56][row];
  for(let s=0;s<64;s+=span){
   if(rng()>density)continue;
   let winner=-1e8,chosen=0;
   const tag=s%8,shared=motive[(s>>>2)%16]+s%4;
   const wants=pulse[s];
   for(let m=0;m<9;m++){
    let src=m===0?shared:m===1?(s+4)%64:m===2?(s+63)%64:Math.floor(rng()*64);
    if(row===4 || (low && row>=2)) src=(src&60)+(row===3&&gen>2&&rng()<.41?(s+2)%4:s%4);
    if(row===3&&!low&&m<4)src=(motive[(tag+gen)%16]+(s%3))%64;
    if(row===1&&b>2)src=(src&60)+1;
    let u=4*src;
    if(!low&&row===0)u=(u+1+Math.floor(rng()*3))%256;
    if(!low&&row===1)u=(u+2)%256;
    // Either follow an inherited cut or draw directly from the clean recording.
    if(previous[b]&&rng()<.42)u=(u+previous[b][u>>2]+256)%256;
    const a=env[u],z=env[(u+2)&255],d=env[(u+255)&255];
    let change=Math.abs(a-env[s*4]),score=rng()*.93+(m===0?.33:0);
    if(row<2)score+=.76*Math.min(1.65,.6*z+.4*a)-.5*Math.abs(a-z)-.35*Math.max(0,a-1.5);
    else if(row===2)score+=.72*Math.min(1.6,change)+.25*Math.min(a,2)*wants;
    else score+=.51*Math.min(2,a)*wants+.31*Math.min(2,Math.max(0,a-d))-(1-wants)*.48*a;
    if(low&&s%4===0&&row>=2&&u%16===0)score+=.55;
    if(u===4*s)score-=.78;
    if(score>winner){chosen=u;winner=score}
   }
   let offset=(chosen-s*4+256)%256;
   if(!low&&row===0&&rng()<.46)offset=(line[(s+63)%64]+253)%256;
   for(let k=0;k<span;k++)line[k+s]=offset;
  }
  next.push(line);
 }
 return {next,pulse};
}
function synth(parts,seq,row,gen,size,reference){
 let out=new Float32Array(size), frames=size/2, unit=frames/STEPS;
 let depth=.31+.69*(1-Math.exp(-.27*gen));
 for(let b=0;b<parts.length;b++){
  let w=b/(parts.length-1),low=b<3,band=parts[b].band,line=seq.next[b];
  const target=[.16+1.37*Math.pow(w,.82),.65+.7*Math.sin(w*3.6),.96+.2*Math.sin(16*w+gen*.54),.9+.34*Math.sin(w*4),1.24-.53*w][row];
  let gain=1+depth*(target-1);
  const amount=depth*[.34,.29,.76,1.06,.85][row]*(low&&row===4?.74:1);
  let fade=Math.round(Math.min(unit*.66,SR*(low?.035:row<2?.036:row===2?.011:.006)));
  // Each edit overlaps its predecessor before the new step. Onsets stay intact.
  let fi=Math.round(fade*.8);
  for(let s=0;s<64;s++){
   let next=(s+1)%64,i=Math.round(s*unit)-fi,end=Math.round((s+1)*unit)-fi;
   let old=(s+63)%64;
   let a=2*Math.round(line[old]*frames/256),z=2*Math.round(line[s]*frames/256);
   let from=gain*(1-amount*(1-seq.pulse[old])),to=gain*(1-amount*(1-seq.pulse[s]));
   let k=i;
   for(;k<i+fade;k++){
    let m=(k-i)/fade; m=m*m*(3-2*m);
    let p=(k<0?frames+k:k)*2;
    let v=from*(1-m),h=to*m;
    out[p]+=band[p+a]*v+band[p+z]*h;out[p+1]+=band[p+1+a]*v+band[p+1+z]*h;
   }
   for(let p=2*k;p<end*2;p++)out[p]+=band[p+z]*to;
  }
 }
 let e=0;
 for(let i=0;i<size;i++)e+=out[i]*out[i];
 const gain=cap(Math.sqrt(reference/(e+1e-12)),.42,2.2);
 let pcm=new Int16Array(size);
 for(let i=0;i<size;i++){
  let x=out[i]*gain;
  if(Math.abs(x)>.77)x=Math.sign(x)*(.77+.18*Math.tanh((Math.abs(x)-.77)/.18));
  pcm[i]=Math.round(x*32767);
 }
 return pcm;
}
function grow(pcm,seed,emit,model=null,softer=null){
 let carriers=null;
 const pieces=splitBands(pcm), paths=Array.from({length:LANES},()=>[]);
 let e=0;
 for(let i=0;i<pcm.length;i++)e+=(pcm[i]/32768)**2;
 for(let gen=1;gen<=GEN;gen++){
  for(let row=0;row<LANES;row++){
   let id=slot(gen,row);
   let seq=child(row,gen,pieces,salt(seed+Math.imul(id,708479)),paths[row]);
   let data=synth(pieces,seq,row,gen,pcm.length,e);
   if(model&&(model.n||model.ref)){
    const alt=child(row,gen,pieces,salt((seed^0x51fb71)+Math.imul(id,520681)),paths[row]);
    const audio=synth(pieces,alt,row,gen,pcm.length,e);
    if(rankCandidate(model,audio,pcm)>rankCandidate(model,data,pcm)+.001){data=audio;seq=alt}
   }
   paths[row]=seq.next;
   emit(id,data);
   if(softer&&row<2){
    if(!carriers)carriers=makeCarriers(pcm,seed,model?.ref);
    softer(COUNT+2*(gen-1)+row,sustainVoice(carriers,pieces,seq,row,gen,model?.ref,e,seed+id*139));
   }
  }
 }
}
// Covariance is measured once per neighbor pair. This reduces the hole in a
// four-corner crossfade without boosting audio that is already correlated.
function measure(bank){
 const n=bank.length;
 const scale=new Float64Array(n*n);
 function gen(j){return j>=COUNT?Math.floor((j-COUNT)/2)+1:Math.ceil(j/5)}
 for(let i=0;i<n;i++){
  let a=bank[i];
  for(let j=0;j<=i;j++){
   if(Math.abs(gen(i)-gen(j))>1)continue;
   let b=bank[j],s=0;
   for(let k=0;k<a.length;k+=29)s+=a[k]*b[k];
   scale[i*n+j]=scale[j*n+i]=s;
  }
 }
 bank.cov=scale;return bank;
}
function blend(bank,x,y,held=0) {
 let w=point(x,y),e=0,total=0,cv=bank.cov;
 const n=bank.length;
 if(held>0&&n>COUNT){
  for(let key of Object.keys(w)){
   const i=Number(key),r=(i-1)%LANES;
   if(i===0||r>=2)continue;
   let to=COUNT+Math.floor((i-1)/5)*2+r;
   w[to]=w[i]*held;w[i]*=1-held;
   if(!w[i])delete w[i];
  }
 }
 if(cv){
  for(let i in w){
   total+=w[i]*cv[i*n+Number(i)];
   for(let j in w)e+=w[i]*w[j]*cv[i*n+Number(j)];
  }
  let g=Math.min(1.52,Math.sqrt((total+.001)/(e+.001)));
  for(let k in w)w[k]*=g;
 }
 return w;
}
function protect(v){
 if(Math.abs(v)<=.95)return v;
 return Math.sign(v)*(.95+.048*Math.tanh((Math.abs(v)-.95)/.048));
}

// Online pairwise logistic preference model. No external model or training service.
// Inputs are measured in the PCM, not coordinates on the pad.
const traits=['brightness','bass','stereo width','punch','downbeats','offbeats','sustain','repetition','distance','texture'];
const fresh=()=>({n:0,yes:0,w:traits.map(()=>0)});
function describe(a,ref) {
 let p=0,energy=0,d=0,low=0,side=0,h=0,orig=0,prod=0,flux=0,avg=0,peak=0;
 const bins=new Float64Array(128),len=a.length;
 let lp=0;
 for(let i=0;i<len;i+=4){
  const l=a[i]/32768,r=a[i+1]/32768,x=(l+r)*.5,m=(l-r)*.5,v=x*x+m*m;
  const u=ref[i]/32768;
  lp+=.042*(x-lp);
  low+=lp*lp;side+=m*m;
  d+=(x-p)*(x-p);p=x;
  energy+=v;prod+=l*u;orig+=u*u;h+=l*l;
  peak=Math.max(peak,v);bins[Math.floor(128*i/len)]+=v;
 }
 let base=0,off=0,drift=0,variation=0;
 for(let i=0;i<128;i++){bins[i]=Math.sqrt(bins[i]);avg+=bins[i]/128;}
 for(let i=0;i<128;i++){
  let v=bins[i]; if(i%8===0)base+=v/16;if(i%8===4)off+=v/16;
  flux+=Math.abs(v-bins[(i+127)%128])/128;
  drift+=Math.abs(v-bins[(i+32)%128])/128;
  variation+=Math.abs(v-avg)/128;
 }
 let e=energy+1e-7,z=avg+.00001;
 return [Math.log2(.012+d/e)*.68+2.2,(low/e-.45)*3,(Math.sqrt(side/e)-.19)*4,
  (Math.sqrt(peak*len/4/e)-3)*.7,(base/z-1)*1.6,(off/z-1)*2.2,
  (0.34-variation/z)*4,(.25-drift/z)*4,1-2*prod/Math.sqrt(h*orig+.00001),(.25-flux/z)*-4].map(v=>cap(v,-2.5,2.5));
}
function score(model,f){
 let sum=0;for(let i=0;i<f.length;i++)sum+=model.w[i]*f[i];return sum;
}
function train(model,f,base,sign){
 const delta=f.map((x,i)=>x-base[i]);
 const step=sign*.57/(1+Math.exp(sign*score(model,delta)))/Math.sqrt(1+model.n*.02);
 return {...model,n:model.n+1,yes:model.yes+(sign>0?1:0),w:model.w.map((w,i)=>cap(.993*w+delta[i]*step,-3,3))};
}
function validModel(m){return m&&validRef(m.ref)&&Number.isSafeInteger(m.n)&&m.n>=0&&Number.isSafeInteger(m.yes)&&m.yes>=0&&m.yes<=m.n&&Array.isArray(m.w)&&m.w.length===traits.length&&m.w.every(v=>Number.isFinite(v)&&Math.abs(v)<=3)}

// Estimate per-band attack strengths on a 96-tick quarter note, then fit a
// four-bar accent grid. Only numeric timing and level summaries are retained.
function pulseGrid(pcm){
 const size=1536,steps=new Float64Array(4*size);
 let lo=0,body=0,mid=0;
 for(let i=0;i<pcm.length;i+=2){
  const x=(pcm[i]+pcm[i+1])/65536;
  lo+=.014*(x-lo);body+=.067*(x-body);mid+=.35*(x-mid);
  const k=Math.floor(i*size/pcm.length);
  steps[k]+=lo*lo;steps[k+size]+=(body-lo)**2;steps[k+size*2]+=(mid-body)**2;
  steps[k+size*3]+=(x-mid)**2;
 }
 const flux=new Float64Array(4*size),phase=new Float64Array(96);
 for(let b=0;b<4;b++){
  let total=0;
  for(let t=0;t<size;t++){
   const k=b*size+t;
   const diff=Math.max(0,Math.sqrt(steps[k])-Math.sqrt(steps[b*size+(t+size-3)%size]));
   total+=flux[k]=diff*diff;
  }
  for(let t=0;t<size;t++)phase[t%96]+=flux[b*size+t]*(b===0?3:1)/(total+1e-6);
 }
 let beat=0,best=0;
 for(let t=0;t<96;t++){
  let v=0;for(let d=-4;d<=4;d++)v+=phase[(t+d+96)%96]*(5-Math.abs(d));
  if(v>best){best=v;beat=t}
 }
 const out=new Array(256).fill(0);
 for(let b=0;b<4;b++){
  let max=0;
  for(let j=0;j<64;j++){
   let e=0;for(let k=-8;k<=10;k++)e+=flux[b*size+((beat+j*24+k+size)%size)];
   max=Math.max(max,out[b*64+j]=Math.sqrt(e));
  }
  for(let j=b*64;j<b*64+64;j++)out[j]=Math.round(100*out[j]/(max+.0001))/100;
 }
 return out;
}
function validGrid(v){return Array.isArray(v)&&v.length===256&&v.every(x=>Number.isFinite(x)&&x>=0&&x<=1)}
function fitGrid(tracks){
 const rows=[];
 for(const t of tracks){
  const group=t.rows.filter(r=>r.grid);
  for(const r of group)rows.push({x:r.grid,w:1/group.length});
 }
 if(!rows.length)return null;
 // Alternate alignment and estimation. Preserve beat position when rotating a phrase.
 let center=rows[0].x;
 for(let it=0;it<4;it++){
  let sum=new Float64Array(256),total=0;
  for(let r of rows){
   let opt=0,high=-1;
   for(let shift=0;shift<64;shift+=4){
    let dot=0;
    for(let k=0;k<256;k++)dot+=r.x[(k&192)+((k+shift)&63)]*center[k];
    if(dot>high){high=dot;opt=shift}
   }
   for(let k=0;k<256;k++)sum[k]+=r.w*r.x[(k&192)+((k+opt)&63)];
   total+=r.w;
  }
  center=Array.from(sum,x=>x/total);
 }
 for(let b=0;b<4;b++){
  const vals=center.slice(64*b,64*b+64).sort((a,b)=>a-b),floor=vals[15],span=Math.max(.065,vals[62]-floor);
  for(let j=b*64;j<64*(b+1);j++)center[j]=Math.round(100*cap((center[j]-floor)/span,0,1)**1.28)/100;
 }
 return center.some(x=>x>.1)?center:null;
}
function scoreTable(grid){
 const a=new Float32Array(65536);
 for(let b=0;b<4;b++)for(let k=0;k<64;k++){
  let amp=grid[b*64+k];if(!amp)continue;
  const attack=[.03,.012,.062,.009][b],time=[.72,.34,.47,.16][b];
  for(let j=0;j<1800;j++){
   const x=j/256,i=((k*256+j)&16383)*4+b;
   a[i]=Math.max(a[i],amp*(1-Math.exp(-x/attack))*Math.exp(-x/time));
  }
 }
 return a;
}

// Measure the short and long envelope changes of the references, independently
// of gain. Three overlapping frequency ranges and a broadband reading.
// Each returned profile contains statistics, never a waveform.
function envelopeTraits(pcm){
 const size=pcm.length,frames=size>>>1,step=960,n=Math.floor(frames/step);
 if(n<10)return null;
 const bands=Array.from({length:4},()=>new Float64Array(n));
 let l=0,r=0,u=0,v=0;
 const a=1-Math.exp(-2*Math.PI*160/SR),b=1-Math.exp(-2*Math.PI*1780/SR);
 for(let k=0;k<n;k++){
  let bass=0,mid=0,air=0,full=0;
  for(let i=k*2*step;i<(k+1)*2*step;i+=2){
   let x=pcm[i],y=pcm[i+1];
   l+=a*(x-l);r+=a*(y-r);u+=b*(x-u);v+=b*(y-v);
   bass+=l*l+r*r;mid+=(u-l)**2+(v-r)**2;air+=(x-u)**2+(y-v)**2;full+=x*x+y*y;
  }
  bands[0][k]=bass;bands[1][k]=mid;bands[2][k]=air;bands[3][k]=full;
 }
 return bands.map(band=>{
  const arr=new Float64Array(n-1);
  let avg=0,sq=0,variation=0,change=0,rise=0;
  for(let j=0;j<arr.length;j++){
   let x=arr[j]=Math.sqrt(band[j]+band[j+1]);
   avg+=x;sq+=x*x;
   if(j>=2){let d=x-arr[j-2];variation+=Math.abs(d);rise+=Math.max(0,d)**2}
   if(j>=12)change+=Math.abs(x-arr[j-12]);
  }
  avg/=arr.length;if(avg<1)return [0,0,0,0,0];
  const f=variation/(avg*(arr.length-2));
  const s=arr.length>12?change/(avg*(arr.length-12)):f;
  const hit=Math.sqrt(rise/(arr.length-2))/avg;
  const bottom=arr.sort()[Math.floor(arr.length*.2)]/avg;
  return [f,s,hit,bottom,Math.sqrt(sq/arr.length)/(32768*Math.sqrt(4*step))];
 });
}
function combineEnvelopes(list){
 if(!list.length)return null;
 return Array.from({length:4},(_,b)=>{
  const v=list.filter(item=>item[b][4]>0.004*item[3][4]);
  return Array.from({length:5},(_,i)=>v.reduce((a,x)=>a+x[b][i]/v.length,0));
 });
}
function learnedAmount(ref){
 if(!ref?.envelopes)return 0;
 const [f,s,hit]=ref.envelopes[3];
 if(!ref.envelopes[3][4])return 0;
 const x=cap((.326-(f*.58+hit*.42))/.273,0,1);
 return Math.round(x*x*(3-2*x)*ref.knobs[2]*100)/100;
}
function validEnvelopes(e){
 return e==null||Array.isArray(e)&&e.length===4&&e.every(row=>Array.isArray(row)&&row.length===5&&row.every(x=>Number.isFinite(x)&&x>=0&&x<100));
}
// The captured input supplies the entire spectrum. Rotate each frequency by
// one shared angle for both stereo channels to release the original transients.
// The inverse uses complementary spectral regions. No feedback or room model.
function spectrumPlan(n){
 const rot=new Uint32Array(n),co=new Float64Array(n/2),si=co.slice();
 for(let k=0;k<n;k++){
  rot[k]=(rot[k>>1]>>1)|((k&1)?n/2:0);
  if(k<n/2){co[k]=Math.cos(2*Math.PI*k/n);si[k]=Math.sin(2*Math.PI*k/n)}
 }
 return function fft(a,b,dir){
  for(let i=0;i<n;i++){
   const j=rot[i];if(j<=i)continue;
   let u=a[j];a[j]=a[i];a[i]=u;u=b[j];b[j]=b[i];b[i]=u;
  }
  for(let h=1;h<n;h*=2){
   const jump=n/(2*h);
   for(let base=0;base<n;base+=2*h){
    for(let k=0,j=base;j<base+h;j++,k+=jump){
     let s=dir*si[k],c=co[k],i=j+h,r=c*a[i]-s*b[i],q=c*b[i]+s*a[i];
     a[i]=a[j]-r;b[i]=b[j]-q;a[j]+=r;b[j]+=q;
    }
   }
  }
 }
}
function blurEnvelope(a,r,passes=1){
 const n=a.length;r=Math.min(n/2-1,Math.max(0,Math.round(r)));
 if(!r)return a;
 for(let j=0;j<passes;j++){
  const b=new Float64Array(n);
  let sum=0;for(let k=-r;k<=r;k++)sum+=a[(k+n)%n];
  for(let i=0;i<n;i++){b[i]=sum/(2*r+1);sum+=a[(i+r+1)%n]-a[(i+n-r)%n]}
  a=b;
 }
 return a;
}
function multiplyCurve(a,curve,out,shift=0){
 const n=a.length/2;
 for(let j=0;j<curve.length;j++){
  const start=Math.round(n*j/curve.length),end=Math.round(n*(j+1)/curve.length);
  let v=curve[j],inc=(curve[(j+1)%curve.length]-v)/(end-start);
  for(let i=start;i<end;i++,v+=inc){
   let s=(i+shift);if(s>=n)s-=n;
   out[i*2]+=a[s*2]*v;out[i*2+1]+=a[2*s+1]*v;
  }
 }
}
const sustainRegions=[0,1,2,3,4,5,7,9,11,13,15,17];
const sustainEdges=[19,58,98,157,231,337,670,1370,2680,5500,11550,24000];
function makeCarriers(pcm,seed,ref){
 const n=pcm.length/2,N=2**Math.ceil(Math.log2(n+SR*.23));
 const fft=spectrumPlan(N),a=new Float64Array(N),b=new Float64Array(N);
 const left=new Float64Array(N),right=new Float64Array(N),random=salt(seed^0x3070f138);
 for(let i=0;i<n;i++){
  // Taper the ends of the analysis only, never the audible loop.
  let t=Math.min(1,i/400,(n-1-i)/400);
  a[i]=pcm[i*2]*t/32768;b[i]=pcm[i*2+1]*t/32768;
 }
 fft(a,b,-1);
 let basis=[];
 const {strength,root}=spectralSupport(a,b,N),focus=focusAmount(ref);
 for(let g=0;g<sustainEdges.length-1;g++){
  const lo=Math.max(1,Math.round(N*sustainEdges[g]/SR)),hi=Math.round(N*sustainEdges[g+1]/SR);
  const band=new Float32Array(n*2),power=new Float64Array(512);
  left.fill(0);right.fill(0);
  let total=0,original=0,highest=0;
  for(let k=lo;k<hi;k++)highest=Math.max(highest,strength[k]);
  for(let k=lo;k<hi;k++){
   const h=N-k,angle=random()*2*Math.PI,c=Math.cos(angle),s=Math.sin(angle);
   const hz=k*SR/N;
   const harmonic=Math.max(1,Math.round(hz/root));
   const width=.91+hz*.0014;
   const dist=(hz-harmonic*root)/width;
   const salience=Math.exp(-.5*dist*dist);
   let peak=strength[k]/(highest+1e-10);
   let amount=focus*(g<8?1:.75);
   const tonal=.038+(.87*salience+.092)*Math.pow(peak,.63);
   const factor=(1-amount)+amount*tonal;
   original+=(strength[k]/N)**2;
   // Complex packing of a real L/R pair, with conjugate rotations at +/- k.
   left[k]=(a[k]*c-b[k]*s)*factor/N;right[k]=(b[k]*c+a[k]*s)*factor/N;
   left[h]=(a[h]*c+b[h]*s)*factor/N;right[h]=(b[h]*c-a[h]*s)*factor/N;
   total+=left[k]**2+right[k]**2+left[h]**2+right[h]**2;
  }
  fft(left,right,1);
  const cross=Math.min(N-n,Math.floor(n/3));
  for(let i=0;i<n;i++){
   let l=left[i],r=right[i];
   if(i<cross){
    let angle=Math.PI*.5*i/cross,v=Math.sin(angle),q=Math.cos(angle);
    l=v*l+q*left[n+i];r=v*r+q*right[n+i];
   }
   band[i*2]=l;band[i*2+1]=r;
   power[Math.floor(i*512/n)]+=l*l+r*r;
  }
  // Tame incidental amplitude beating. A nonzero floor avoids lifting nulls.
  let average=0;
  for(let k=0;k<512;k++){power[k]*=512/(2*n);average+=power[k]/512}
  const smooth=blurEnvelope(power,512*SR*(g<2?.033:.017)/n,2);
  const weight=new Float64Array(512);
  for(let j=0;j<512;j++)weight[j]=1/Math.sqrt(.46*smooth[(j+511)%512]+.46*smooth[j]+.08*average+1e-15);
  let normalized=new Float32Array(n*2);
  multiplyCurve(band,weight,normalized);
  const reduction=cap(Math.sqrt(total/(original+1e-16)),.13,1);
  const color=1-focus*(g>=9?.78:g===8?.44:g===0?.28:.05);
  basis.push({audio:normalized,rms:Math.sqrt(original*N/(2*n))*Math.pow(reduction,.72)*color});
 }
 return basis;
}
function softContour(raw,stats,frames,row){
 // Smooth the inherited energy path until its temporal changes approach
 // the reference. Control short attacks separately from slow movement.
 const [fast,slow,hit,floor]=stats;
 const n=raw.length,hop=Math.max(1,Math.round(.04*SR*n/frames));
 let radius=Math.max(1,Math.round((row===1?.064:.046)*SR*n/frames));
 let levels,mean=0;
 for(let i=0;i<raw.length;i++)mean+=raw[i]/n;
 if(mean<1e-7)return raw;
 let target=cap(.66*fast+.34*hit,.018,.105);
 for(let i=0;i<9;i++){
  levels=blurEnvelope(raw,radius,3);
  let variation=0;
  for(let j=0;j<n;j++)variation+=Math.abs(levels[j]-levels[(j+hop)%n])/(n*mean);
  if(variation<target||radius>n/10)break;
  radius=Math.ceil(radius*1.37);
 }
 const lift=cap((floor-.58)*.41,0,.32);
 // Save slow spectral movement even where attacks are removed.
 const long=blurEnvelope(raw,n*.052,2);
 const drama=cap(1.38+slow*2.3,1,2.0);
 for(let j=0;j<n;j++){
  const relative=(levels[j]*(1-lift)+mean*lift)/mean;
  levels[j]=Math.pow(Math.max(.05,relative),.89)*Math.pow(cap(long[j]/mean,.33,2.6),drama-.58);
 }
 return levels;
}
function sustainVoice(carriers,parts,seq,row,gen,ref,reference,seed){
 const size=parts[0].band.length/2,n=size/2;
 const out=new Float32Array(size),rnd=salt(seed^0x26bab);
 const stats=ref?.envelopes;
 const depth=.31+.69*(1-Math.exp(-.27*gen));
 let energy=0;
 for(let g=0;g<carriers.length;g++){
  let carrier=carriers[g],start=sustainRegions[g],end=sustainRegions[g+1];
  if(carrier.rms<1e-8)continue;
  let group=g<3?0:g<7?1:2;
  const wanted=stats?.[group]?.[4]?stats[group]:[.045,.185,.053,.82,0];
  let level=new Float64Array(256);
  for(let j=start;j<end;j++){
   let track=seq.next[j],env=parts[j].env;
   for(let k=0;k<256;k++)level[k]+=env[(k+track[k>>2])&255]/(end-start);
  }
  let curve=softContour(level,wanted,n,row);
  let w=(start+end-1)/32;
  let mult=row===0?.16+1.37*Math.pow(w,.82):.65+.7*Math.sin(w*3.6);
  // Broad, gentle color matching. No reference audio is read here.
  let weight=1;
  if(stats&&stats[3][4]>0){
   let frac=wanted[4]/stats[3][4];
   let target=cap(frac/[.59,.51,.32][group],.62,1.5);
   weight=Math.pow(target,.62*(ref.knobs[0]||0));
  }
  const scale=carrier.rms*weight*(1+depth*(mult-1))*(.87+.26*rnd());
  for(let i=0;i<curve.length;i++)curve[i]*=scale;
  // Frequencies keep running across all edits, even at the loop boundary.
  // Vary the starting phase above the bass range only.
  const offset=g<3?0:Math.floor(n*rnd());
  multiplyCurve(carrier.audio,curve,out,offset);
 }
 for(let i=0;i<size;i++)energy+=out[i]*out[i];
 const level=Math.min(5,Math.sqrt(reference/(energy+1e-12)));
 const result=new Int16Array(size);
 for(let i=0;i<size;i++){
  let v=out[i]*level;
  if(Math.abs(v)>.80)v=Math.sign(v)*(.80+.15*Math.tanh((Math.abs(v)-.80)/.15));
  result[i]=Math.round(v*32767);
 }
 return result;
}
// Compare concentration of energy in narrow spectral peaks on the reference.
// A sustained pitched sound and a wash of wind can have the same envelope.
function spectralFocus(pcm){
 const n=8192,L=pcm.length/2;if(L<n)return null;
 const count=Math.min(8,Math.floor(L/n)),fft=spectrumPlan(n);
 let a=new Float64Array(n),b=a.slice(),result=[0,0,0],present=[0,0,0];
 let cuts=[5,35,308,2100];
 for(let t=0;t<count;t++){
  const j=count===1?0:Math.floor((L-n)*t/(count-1));
  for(let i=0;i<n;i++){
   const w=.5-.5*Math.cos(i*2*Math.PI/n);
   a[i]=w*pcm[(j+i)*2];b[i]=w*pcm[(j+i)*2+1];
  }
  fft(a,b,-1);
  for(let c=0;c<3;c++){
   let total=0,top=0,p=new Float64Array(cuts[c+1]-cuts[c]);
   for(let k=cuts[c];k<cuts[c+1];k++)total+=p[k-cuts[c]]=a[k]**2+b[k]**2+a[n-k]**2+b[n-k]**2;
   if(total<1e9)continue;
   p.sort();
   for(let i=0;i<[3,8,28][c];i++)top+=p[p.length-i-1];
   result[c]+=top/total;present[c]++;
  }
 }
 return result.map((v,i)=>v/Math.max(1,present[i]));
}
function mergeFocus(list){
 if(!list.length)return null;
 return [0,1,2].map(i=>list.reduce((s,x)=>s+x[i]/list.length,0));
}
function focusAmount(ref){
 let f=ref?.focus;if(!f)return .55;
 return cap(.7*(f[1]-.12)/.60+.3*(f[0]-.24)/.65,0,1);
}
function validFocus(a){
 return a==null||(Array.isArray(a)&&a.length===3&&a.every(v=>Number.isFinite(v)&&v>=0&&v<=1.00001));
}
// Estimate a common fundamental. Only reweight energy already in the source.
function spectralSupport(a,b,n){
 const strength=new Float64Array(n/2);
 let lowMax=0;
 for(let k=1;k<n/2;k++){
  let v=strength[k]=Math.sqrt(a[k]**2+b[k]**2+a[n-k]**2+b[n-k]**2);
  if(k*SR/n>25&&k*SR/n<260)lowMax=Math.max(lowMax,v);
 }
 const power=new Float64Array(25000);
 for(let k=1;k<n/2;k++){
  const hz=Math.round(k*SR/n);power[hz]+=strength[k]**2;
 }
 const shapes=new Float64Array(25000);
 for(let j=20;j<=4000;j++){
  let w=1+Math.floor(j*.002);
  for(let k=-w;k<=w;k++)shapes[j]+=power[j+k]*(1-Math.abs(k)/(w+1));
  shapes[j]=Math.sqrt(shapes[j])/(lowMax+1e-8);
 }
 let best=0,root=0;
 for(let i=580;i<=4000;i++){
  let f=i/20,val=0;
  for(let j=1;j<=16;j++){
   const h=j*f,k=Math.floor(h),y=shapes[k]+(h-k)*(shapes[k+1]-shapes[k]);
   val+=Math.sqrt(Math.max(0,y))/Math.sqrt(j);
  }
  if(val>best){best=val;root=f;}
 }
 return {strength,root};
}

// Reference training. Only summary vectors leave the analysis worker.
const groupings=[[0,1,2],[4,5,7],[3,6,9]];
function refVector(a,f){
 // Resolve phase from the most energetic position without assuming the file starts on beat one.
 let p=new Float64Array(8);
 for(let i=0;i<a.length;i+=16){
  let k=Math.floor(i*128/a.length)%8;
  p[k]+=Math.abs(a[i])+Math.abs(a[i+1]);
 }
 let h=0,mean=0;for(let i=0;i<8;i++){if(p[i]>p[h])h=i;mean+=p[i]/8}
 let v=f.slice();v[4]=cap((p[h]/(mean+1)-1)*1.6,0,2.5);
 v[5]=cap((p[(h+4)%8]/(mean+1)-1)*2,-2.5,2.5);
 v[8]=0;return v;
}
function referenceClock(L,R){
 // Scan amplitude changes at 200 Hz. Score the first three beat multiples.
 const length=Math.floor(L.length/240),env=new Float64Array(length);
 let prev=0,norm=0;
 for(let j=0;j<length;j++){
  let e=0;
  for(let k=j*240;k<(j+1)*240;k+=6)e+=Math.abs(L[k])+Math.abs(R[k]);
  let z=Math.sqrt(e);let t=Math.max(0,z-prev*1.015);
  prev=z;env[j]=t;norm+=t*t;
 }
 let guess=0,strength=0;
 if(length<740||norm<.000001)return null;
 function corr(lag){
  let v=0;for(let j=lag;j<length;j++)v+=env[j]*env[j-lag];return v/norm;
 }
 let lookup=Array.from({length:525},(_,i)=>corr(i));
 for(let n=700;n<=1900;n++){
  let bpm=n/10,lag=12000/bpm;
  let v=lookup[Math.round(lag)]+.57*lookup[Math.round(2*lag)]+.37*lookup[Math.round(3*lag)]-.018*Math.abs(bpm-126)/64;
  if(v>strength){strength=v;guess=bpm;}
 }
 return strength>.19?Math.round(guess):null;
}
function analyzeTrack(L,R,mode='auto',fallback=132){
 if(!R)R=L;
 if(L.length<480)throw Error('Under 10 ms');
 let bpm=mode==='auto'?referenceClock(L,R):mode==='bpm'?fallback:null;
 const bars=Math.round(48000*960/(bpm||fallback)),n=Math.min(L.length,bars);
 const m=Math.min(40,Math.max(1,Math.ceil(L.length/n-.015)));
 let pcm=new Int16Array(n*2),rows=[];
 const groove=!!bpm&&L.length>=bars*.94;
 for(let j=0;j<m;j++){
  let start=m===1?0:Math.round((L.length-n)*j/(m-1));
  let sum=0;
  for(let k=0;k<n;k++){
   let l=L[start+k],r=R[start+k];sum+=l*l+r*r;
   pcm[k*2]=Math.round(cap(l,-1,1)*32767);pcm[k*2+1]=Math.round(cap(r,-1,1)*32767);
  }
  let power=sum/n;if(power<1e-9)continue;
  let x=refVector(pcm,describe(pcm,pcm));
  rows.push({x,power,groove,grid:groove?pulseGrid(pcm):null,contour:envelopeTraits(pcm),focus:spectralFocus(pcm)});
 }
 let peak=rows.reduce((s,r)=>Math.max(s,r.power),0);
 rows=rows.filter(r=>r.power>=peak*.0001);
 if(!rows.length)throw Error('Silent reference');
 if(mode==='auto'&&groove&&rows.reduce((s,r)=>s+r.x[4]/rows.length,0)<.12)
  return analyzeTrack(L,R,'free',fallback);
 const envelopes=combineEnvelopes(rows.map(r=>r.contour).filter(Boolean));
 const focus=mergeFocus(rows.map(r=>r.focus).filter(Boolean));
 for(const r of rows){delete r.contour;delete r.focus;}
 return {rows,envelopes,focus,bpm:groove?bpm:null,seconds:L.length/48000};
}
function distRef(x,y,knobs,g){
 let d=0;
 for(let i=0;i<3;i++){
  let strength=knobs[i]*(i===1?g:1);
  for(let j of groupings[i])d+=strength*(x[j]-y[j])**2;
 }
 return d;
}
function fitReferences(tracks){
 // Balanced k-means. Each recording is worth one vote regardless of its duration.
 let rows=[];
 for(let t of tracks)for(let a of t.rows)rows.push({...a,w:1/t.rows.length/tracks.length});
 if(!rows.length)throw Error('No audio in these references');
 const distance=(a,c)=>distRef(a.x,c,[1,1,1],a.groove?1:0);
 const centers=[rows[0].x.slice()];
 let k=Math.min(5,Math.max(tracks.length,Math.round(Math.sqrt(rows.length))));
 while(centers.length<k){
  let far=0,best=null;
  for(let a of rows){
   const d=Math.min(...centers.map(c=>distance(a,c)));
   if(d>far){far=d;best=a}
  }
  if(far<.02)break;
  centers.push(best.x.slice());
 }
 let result;
 for(let it=0;it<12;it++){
  const sums=centers.map(()=>({v:new Float64Array(10),weight:0,g:0}));
  for(const r of rows){
   let best=0,min=Infinity;
   for(let j=0;j<centers.length;j++){
    let s=distance(r,centers[j]);if(s<min){min=s;best=j}
   }
   const item=sums[best];item.weight+=r.w;
   if(r.groove)item.g+=r.w;
   for(let q=0;q<10;q++)if(r.groove||!groupings[1].includes(q))item.v[q]+=r.w*r.x[q];
  }
  result=[];
  sums.forEach((s,j)=>{
   if(s.weight<1e-8)return;
   let center=Array.from(s.v,(v,q)=>cap(v/(groupings[1].includes(q)?s.g||1:s.weight),-2.5,2.5));
   centers[j]=center;result.push({center,w:s.weight,grid:s.g/s.weight});
  })
 }
 return {grid:fitGrid(tracks),count:tracks.length,windows:rows.length,pulsed:tracks.filter(t=>t.bpm).length,centers:result,focus:mergeFocus(tracks.map(t=>t.focus).filter(Boolean)),envelopes:combineEnvelopes(tracks.map(t=>t.envelopes).filter(Boolean)),knobs:[1,1,1]};
}
function affinity(ref,x){
 // A mixture keeps two contrasting sections distinct.
 let p=0;
 for(const c of ref.centers)p+=c.w/(1+distRef(x,c.center,ref.knobs,c.grid)*.32)**2;
 return Math.log(Math.max(1e-12,p));
}
function rankCandidate(profile,a,root){
 const f=describe(a,root);
 return score(profile,f)+(profile.ref?1.25*affinity(profile.ref,refVector(a,f)):0);
}
function validRef(ref){
 const vector=(x,n,b)=>Array.isArray(x)&&x.length===n&&x.every(v=>Number.isFinite(v)&&Math.abs(v)<=b);
 const number=v=>Number.isFinite(v)&&v>=0&&v<=1.000001;
 return !ref||(ref.grid==null||validGrid(ref.grid))&&validEnvelopes(ref.envelopes)&&validFocus(ref.focus)&&[ref.count,ref.windows,ref.pulsed].every(k=>Number.isSafeInteger(k)&&k>=0)&&ref.count>0&&ref.windows>=ref.count&&ref.pulsed<=ref.count&&vector(ref.knobs,3,1)&&ref.knobs.every(number)&&Array.isArray(ref.centers)&&ref.centers.length>0&&ref.centers.length<=5&&ref.centers.every(c=>c&&vector(c.center,10,2.5)&&number(c.w)&&number(c.grid));
}

// Phase belongs to the transport. The pad only sets gains.
class Mixer {
 constructor(){
  this.banks={};this.on=false;this.voices=[];this.p=0;this.n=0;this.num=0;this.end=0;this.pos=0;this.level=0;this.count=0;this.max=0;
  this.ring=new Int16Array(SR*32);this.slew=Math.round(.013*SR);
 }
 set(m){
  if(m.clear!=null)delete this.banks[m.clear];
  if(m.data){(this.banks[m.key]??=[])[m.id]=m.data;return;}
  if(m.rewind)this.p=0;
  if(m.w){
   let list=this.voices,bank=this.banks[m.key];
   if(!bank)return;
   const n=bank[0].length/2;
   if(n!==this.n){this.p=this.n?Math.floor(this.p/this.n*n):0;this.n=n;this.num=this.pos=0;}
   for(let v of list)v.target=0;
   for(let id in m.w){
    let audio=bank[id]; if(!audio)continue;
    let v=list.find(v=>v.audio===audio);
    if(!v){v={audio,gain:0,target:0,step:0};list.push(v)}
    v.target=m.w[id];
   }
   for(let v of list){if(!this.on&&this.level===0)v.gain=v.target;v.step=(v.target-v.gain)/this.slew;}
   this.end=this.slew;
   for(let j=list.length-1;j>=0;j--)if(!list[j].gain&&!list[j].target)list.splice(j,1);
  }
  if(m.play!=null){
   if(m.play&&!this.on&&m.restart){this.p=this.num=this.pos=0;}
   this.on=m.play;
  }
 }
 take(){
  const a=new Int16Array(this.num),start=(this.pos-this.num+this.ring.length)%this.ring.length;
  const count=Math.min(this.ring.length-start,this.num);
  a.set(this.ring.subarray(start,start+count));
  if(count<this.num)a.set(this.ring.subarray(0,this.num-count),count);
  return a;
 }
 block(L,R){
  const list=this.voices,ring=this.ring;
  if(!this.n||(!this.on&&!this.level)){L.fill(0);R.fill(0);return;}
  for(let k=0;k<L.length;k++){
   if(this.end){
    if(!--this.end){
     for(let i=list.length-1;i>=0;i--){
      const v=list[i];v.gain=v.target;
      if(!v.target)list.splice(i,1);
     }
    }else for(let i=0;i<list.length;i++)list[i].gain+=list[i].step;
   }
   this.level=cap(this.level+(this.on?1:-1)/384,0,1);
   if(!this.level){L[k]=R[k]=0;continue;}
   let l=0,r=0,p=this.p*2;
   for(let i=0;i<list.length;i++){
    const v=list[i],a=v.audio;
    const t=a.length===this.n*2?p:Math.floor(this.p/this.n*a.length/2)*2;
    l+=a[t]*v.gain;r+=a[t+1]*v.gain;
   }
   l=protect(l/32768)*this.level;r=protect(r/32768)*this.level;
   L[k]=l;R[k]=r;this.max=Math.max(this.max,Math.abs(l),Math.abs(r));
   if(this.on){
    ring[this.pos++]=Math.round(l*32768);ring[this.pos++]=Math.round(r*32768);
    if(this.pos===ring.length)this.pos=0;
    if(this.num<this.n*2)this.num+=2;
   }
   if(++this.p===this.n)this.p=0;
  }
 }
}

// Four independent articulation scores, in sixteenths. A through F are accents.
const rhythms=[
 ['F00900D000A00C00','0000C0000000E000','0009000E0900000B','30A0407B50F0408A'],
 ['F0000000D0000000','00000000F0000000','000C00A0000D0090','004000C000700090'],
 ['F000D000E000C000','0000D0000000F000','00D900B500C700AE','50F040D640F050D8'],
 ['F00B00D00A00E000','00000D00000E000C','00D00A00C00E00D0','A00C00A00C00A00C']
];
function envelopes(){
 const tables=[];
 for(let pattern=0;pattern<4;pattern++){
  const N=64*256,t=new Float32Array(N*4);
  for(let b=0;b<4;b++)for(let step=0;step<64;step++){
   let bar=step>>4,i=step%16;
   if(pattern===3&&b>0)i=step%3===0?0:1;
   let amp=pattern===3&&b>0?(i===0?1:0):parseInt(rhythms[pattern][b][i],16)/15;
   if(b===2&&bar===1)amp=parseInt(rhythms[pattern][b][(i+2)%16],16)/15;
   if(bar===3&&i>=13&&b===3)amp=[.62,.79,1][i-13];
   if(bar===3&&b===0&&step===63&&pattern!==2)amp=.6;
   if(!amp)continue;
   const time=[.72,.34,pattern===1?1.25:.47,.16][b];
   const attack=[.03,.012,.062,.009][b];
   for(let j=0;j<1800;j++){
    const x=j/256;
    let e=amp*(1-Math.exp(-x/attack))*Math.exp(-x/time);
    const ix=((step*256+j)%N)*4+b;t[ix]=Math.max(t[ix],e);
   }
  }
  tables.push(t);
 }
 return tables;
}
// Live input only. Randomize phase, keep stereo relations and integrate energy
// across frames. No echo, feedback or dry-path lookahead.
class Cloud {
 constructor(){
  const N=4096;this.n=N;this.fft=spectrumPlan(N);this.seed=95;
  for(let name of ['l','r','a','b','ol','or','win','avg'])this[name]=new Float64Array(N);
  for(let i=0;i<N;i++)this.win[i]=.5-.5*Math.cos(2*Math.PI*i/N);
  this.p=0;this.age=0;
 }
 clear(){for(let name of ['l','r','ol','or','avg'])this[name].fill(0);this.age=this.p=0}
 feed(l,r){
  const i=this.p;
  this.l[i]=l;this.r[i]=r;this.L=this.ol[i];this.R=this.or[i];
  this.ol[i]=this.or[i]=0;this.p=(i+1)&4095;
  if(!(this.p&1023))this.frame();
 }
 frame(){
  let {n,a,b,l,r,p,avg,win,fft,ol,or}=this;
  for(let j=0;j<n;j++){let k=(p+j)&4095;a[j]=l[k]*win[j];b[j]=r[k]*win[j]}
  fft(a,b,-1);a[0]=b[0]=a[n/2]=b[n/2]=0;
  for(let k=1;k<n/2;k++){
   const h=n-k,v=a[k]**2+b[k]**2+a[h]**2+b[h]**2;
   avg[k]+=(v-avg[k])*(this.age<5?.28:.071);
   this.seed=(Math.imul(this.seed,1664525)+1013904223)>>>0;
   let phase=this.seed*(Math.PI/2147483648),scale=Math.min(50,Math.sqrt(avg[k]/(v+1e-12)));
   let c=scale*Math.cos(phase),s=scale*Math.sin(phase);
   let u=a[k];a[k]=u*c-b[k]*s;b[k]=u*s+b[k]*c;
   u=a[h];a[h]=u*c+b[h]*s;b[h]=b[h]*c-u*s;
  }
  fft(a,b,1);
  for(let j=0;j<n;j++){
   const k=(j+p)&4095,t=win[j]*1.24/n;ol[k]+=a[j]*t;or[k]+=b[j]*t
  }
  this.age++;
 }
}
class Passage{
 constructor(){
  this.table=envelopes();this.cloud=new Cloud();this.filters=new Float64Array(12);
  this.x=this.goal=0;this.pat=0;this.weights=Float64Array.of(1,0,0,0,0);
  this.lows=new Float64Array(8192);this.loc=0;
 }
 set(m){
  if(m.learned)this.table[4]=m.learned;
  if(m.arm!=null)this.cloud.clear();
  if(m.travel!=null){this.goal=m.travel;this.pat=m.pattern===4&&!this.table[4]?0:m.pattern||0}
 }
 prime(v){if(v.pattern===4&&validGrid(v.grid))this.table[4]=scoreTable(v.grid);this.x=this.goal=v.travel||0;this.pat=v.pattern||0;this.weights.fill(0);this.weights[this.pat]=1}
 step(l,r,phase,live){
  this.x+=(this.goal-this.x)*.003;
  if(Math.abs(this.x-this.goal)<1e-7)this.x=this.goal;
  const x=this.x;
  if(live){
   this.cloud.feed(l,r);
   if(x>0){
    let v=Math.min(1,x),a=Math.cos(v*1.57079632679),b=Math.sin(v*1.57079632679);
    l=a*l+b*this.cloud.L;r=a*r+b*this.cloud.R;
   }
  }
  // Complementary two-pole low passes. All four bands come from this same audio.
  const f=this.filters;
  for(let j=0;j<12;j+=4){
   let c=j===0?.019:j===4?.079:.322;
   f[j]+=c*(l-f[j]);f[j+1]+=c*(r-f[j+1]);
   f[j+2]+=c*(f[j]-f[j+2]);f[j+3]+=c*(f[j+1]-f[j+3]);
  }
  const ptr=this.loc;this.lows[ptr]=f[2];this.lows[ptr+1]=f[3];this.loc=(ptr+2)&8191;
  if(x<=1){this.L=l;this.R=r;if(this.weights[this.pat]!==1){this.weights.fill(0);this.weights[this.pat]=1;}return}
  let i=(phase*16384)|0,j=i*4,next=(j+4)&65535,frac=phase*16384-i;
  let bass=0,snap=0,mid=0,top=0;
  for(let p=0;p<5;p++){
   let w=this.weights[p]+=.0015*((p===this.pat?1:0)-this.weights[p]);
   if(w<1e-7)continue;
   const t=this.table[p],a=w*(1-frac),b=w*frac;bass+=a*t[j]+b*t[next];snap+=a*t[j+1]+b*t[next+1];mid+=a*t[j+2]+b*t[next+2];top+=a*t[j+3]+b*t[next+3];
  }
  let m=x-1;
  // Space opens between attacks progressively. The high register articulates first.
  const loMix=m*m,hiMix=1-(1-m)**2;
  const low=1+loMix*(bass*2.8-.985);
  const body=1+m*(mid*2.05+snap*1.2-.97);
  const edge=1+hiMix*(snap*2.28+mid*.78-.985);
  const air=1+hiMix*(top*3.1+snap*.41-.99);
  // Start a low transient from the preceding low waveform with a quick pitch fall.
  const v=(phase*64)%1,fall=1/(1+v*10);
  const delay=490*fall,k=delay|0,q=(ptr-2*k)&8191,u=(q-2)&8191;
  const bump=loMix*bass*fall*1.65*Math.min(1,v*48,(1-v)*10);
  const a=low*f[2]+body*(f[6]-f[2])+edge*(f[10]-f[6])+air*(l-f[10])+bump*(this.lows[q]+(this.lows[u]-this.lows[q])*(delay-k));
  const b=low*f[3]+body*(f[7]-f[3])+edge*(f[11]-f[7])+air*(r-f[11])+bump*(this.lows[q+1]+(this.lows[u+1]-this.lows[q+1])*(delay-k));
  const makeup=1+.73*m;this.L=a*makeup;this.R=b*makeup;
 }
}
function articulate(pcm,v){
 if(!(v.travel>1))return pcm;
 const pass=new Passage();pass.prime(v);
 const n=pcm.length/2,out=new Int16Array(pcm.length);
 for(let i=-8192;i<n;i++){
  const k=(i+n)%n;
  pass.step(pcm[k*2]/32768,pcm[k*2+1]/32768,k/n,false);
  if(i>=0){out[2*i]=Math.round(32768*protect(pass.L));out[2*i+1]=Math.round(32768*protect(pass.R))}
 }
 return out;
}
function travelWeights(bank,w,v){
 if(!v.travel||bank.length<=COUNT)return w;
 const t=Math.min(1,v.travel);
 // Anchor the input at the study's Bloom voice, then follow the pad.
 const x=3+(Math.max(1,v.x)-3)*Math.min(1,v.x);
 const y=1-(1-Math.min(1,v.y))*Math.min(1,v.x);
 const haze=blend(bank,x,y,1);
 const out={};
 if(t<1)for(let k in w)out[k]=w[k]*Math.cos(t*Math.PI/2);
 for(let k in haze)out[k]=(out[k]||0)+haze[k]*Math.sin(t*Math.PI/2);
 let power=0,total=0,g=0,n=bank.length;
 for(let i in out){
  total+=out[i]*bank.cov[i*n+Number(i)];g+=out[i];
  for(let j in out)power+=out[i]*out[j]*bank.cov[i*n+Number(j)];
 }
 let fix=cap(Math.sqrt((total/g+.001)/(power+.001)),.64,1.25);
 for(let k in out)out[k]*=fix;
 return out;
}
function trajectory(bar){
 const ease=x=>x*x*(3-2*x);
 return bar<=2?0:bar<6?ease((bar-2)/4):bar<=8?1:bar<12?1+ease((bar-8)/4):2;
}

// A causal band delay network. All read heads point at the present or the past.
// The score for a fresh live map assumes a flat source. A captured root gets
// full band analysis, then renders competing candidates for the learned model.
const B=9,MAX=SR*16;
function liveMap(seed,n){
 const table=[],flat=Array.from({length:B},()=>({env:new Float32Array(256).fill(1)}));
 let last=Array.from({length:5},()=>[]);
 for(let g=0;g<=GEN;g++)for(let j=0;j<5;j++){
  if(!g&&j>0)continue;
  let id=slot(g,j);
  let seq=child(j,g,flat,salt(seed+Math.imul(id,708479)),last[j]);
  if(g)last[j]=seq.next;
  let at=new Int32Array(64*B),vol=new Float32Array(64*B);
  const z=g===0?0:.29+.71*(1-Math.exp(-g*.28));
  for(let s=0;s<64;s++)for(let b=0;b<B;b++){
   let k=s*B+b,off=(256-seq.next[b][s])%256;
   // Keep the live window responsive even at slow tempos.
   if(g&&off>128)off=1+(off-1)%128;
   const t=b/(B-1);
   let tint=[.26+1.8*t,.7+.76*Math.sin(t*3.5),.99+.29*Math.sin(13*t+g*.52),1.0+.49*Math.sin(t*4),1.23-.58*t][j];
   if(g&&b>2&&off===0&&j<=1)off=((s+g+b)%6+1)*2;
   at[k]=g?Math.round(off*n/256):0;
   vol[k]=(1+z*(tint-1))*(1-z*[.45,.36,.86,1,.91][j]*(1-seq.pulse[s]));
  }
  table.push({at,vol});
 }
 return table;
}
class Stream {
 constructor(){
  this.ring=new Float32Array(B*2*MAX);
  this.s=new Float64Array(B*2);
  this.a=[70,133,264,500,975,2050,4300,9050].map(f=>1-Math.exp(-6.283185*f/SR));
  this.p=0;this.filled=0;this.map=null;
  this.g=new Float64Array(COUNT);this.goal=this.g.slice();this.d=this.g.slice();
  this.g[0]=this.goal[0]=1;this.left=0;this.ix=new Int16Array(COUNT);this.ix[0]=0;this.count=1;
  this.i=0;this.n=349091;this.inPeak=0;this.open=false;this.mix=0;this.dest=0;
 }
 set(m){
  if(m.arm!=null){this.open=m.arm;this.filled=0;this.s.fill(0);this.i=0;this.inPeak=0;}
  if(m.map){this.map=m.map;this.n=m.frames;this.i=0;}
  if(m.zero)this.i=0;
  if(m.live!=null)this.dest=m.live?1:0;
  if(m.xy){
   this.goal.fill(0);for(let id in m.xy)this.goal[id]=m.xy[id];
   this.count=0;
   for(let j=0;j<COUNT;j++){
    this.d[j]=(this.goal[j]-this.g[j])/624;
    if(this.goal[j]||this.g[j]>1e-7)this.ix[this.count++]=j;
    else this.g[j]=0;
   }
   this.left=624;
  }
 }
 run(input,outL,outR,engine){
  let L=input[0],R=input[1]||L,ring=this.ring;
  for(let k=0;k<outL.length;k++){
   engine.fade=cap(engine.fade+(engine.on?1:-1)/512,0,1);
   let l=L?L[k]:0,r=R?R[k]:0;
   this.inPeak=Math.max(this.inPeak,Math.abs(l),Math.abs(r));
   if(this.open){
    let u=0,v=0,q=this.p*(B*2);
    for(let b=0;b<B-1;b++){
     let t=b*2,coeff=this.a[b];
     const a=this.s[t]+=coeff*(l-this.s[t]),c=this.s[t+1]+=coeff*(r-this.s[t+1]);
     ring[q+t]=a-u;ring[q+t+1]=c-v;u=a;v=c;
    }
    ring[q+B*2-2]=l-u;ring[q+B*2-1]=r-v;
    if(this.filled<MAX)this.filled++;
   }
   this.mix=cap(this.mix+Math.sign(this.dest-this.mix)/960,0,1);
   let sl=0,sr=0;
   if(this.map&&this.mix>0&&this.open){
    const now=64*this.i/this.n,step=now|0;
    let fade=cap((now-step)*4.5,0,1);fade*=fade*(3-2*fade);
    for(let j=0;j<this.count;j++){
     const id=this.ix[j];
     if(this.left)this.g[id]+=this.d[id];
     const amt=this.g[id];
     if(id===0){sl+=l*amt;sr+=r*amt;continue;}
     const plan=this.map[id];
     for(let h=0;h<2;h++){
      const gain=amt*(h?1-fade:fade);
      if(gain<1e-7)continue;
      let p0=((step+64-h)%64)*B;
      for(let b=0;b<B;b++){
       const tag=p0+b,delay=plan.at[tag];
       if(delay>=this.filled)continue;
       let ptr=this.p-delay; if(ptr<0)ptr+=MAX;
       let a=ptr*(B*2)+b*2,gain2=gain*plan.vol[tag];
       sl+=ring[a]*gain2;sr+=ring[a+1]*gain2;
      }
     }
    }
    if(this.left&&!--this.left){
     this.count=0;this.g.set(this.goal);
     for(let j=0;j<COUNT;j++)if(this.g[j])this.ix[this.count++]=j;
    }
   }
   if(this.open){if(++this.p===MAX)this.p=0;if(++this.i===this.n)this.i=0;}
   if(this.mix>0){
    const v=engine.fade*this.mix;
    outL[k]=protect(outL[k]*(1-this.mix)+sl*v);
    outR[k]=protect(outR[k]*(1-this.mix)+sr*v);
   }
  }
 }
}
class Rack {
 constructor(){
  this.flow=new Passage();this.deck=new Mixer();this.stream=new Stream();this.time=0;this.fade=0;this.on=false;
  this.post=new Int16Array(MAX*2);this.pre=new Int16Array(MAX*2);this.pos=0;this.rec=0;this.num=0;this.raw=0;this.peak=0;this.here=false;this.n=349091;
 }
 set(m){
  if(m.play===true&&!this.on)this.num=this.rec=0;
  if(m.play!=null)this.on=m.play;
  if(m.arm!=null)this.raw=0;
  if(m.live!=null)this.here=m.live;
  if(m.frames)this.n=m.frames;
  if(m.clearTape)this.num=0;
  if(m.align!=null&&this.deck.n){this.deck.p=((this.time-m.align)%this.deck.n+this.deck.n)%this.deck.n;}
  this.flow.set(m);this.deck.set(m);this.stream.set(m);
 }
 take(raw=false){
  const source=raw?this.pre:this.post;
  const count=Math.min(this.n*2,raw?this.raw:this.num);
  const x=new Int16Array(count);let st=((raw?this.pos:this.rec)-count+source.length)%source.length;
  let lim=Math.min(count,source.length-st);
  x.set(source.subarray(st,st+lim));if(lim<count)x.set(source.subarray(0,count-lim),lim);
  return x;
 }
 block(ins,L,R){

  const start=this.here?this.stream.i:this.deck.p;
  this.deck.block(L,R);
  this.stream.run(ins,L,R,this);
  let a=ins[0],b=ins[1]||a;
  for(let i=0;i<L.length;i++){
   let p=this.pos;this.time++;
   if((this.on||this.flow.x>0)&&(this.here||this.flow.x||this.flow.goal)){
    this.flow.step(L[i],R[i],((start+i)%this.n)/this.n,this.here);
    const fadeStop=this.on?1:this.here?this.fade:this.deck.level;L[i]=protect(this.flow.L)*fadeStop;R[i]=protect(this.flow.R)*fadeStop;
   }
   if(this.on){this.post[this.rec++]=Math.round(L[i]*32768);this.post[this.rec++]=Math.round(R[i]*32768);if(this.rec===this.post.length)this.rec=0;}
   if(this.stream.open&&a){this.pre[p]=Math.round(cap(a[i],-1,.99996)*32768);this.pre[p+1]=Math.round(cap(b[i],-1,.99996)*32768);this.raw=Math.min(MAX*2,this.raw+2)}
   else this.raw=0;
   this.peak=Math.max(this.peak,Math.abs(L[i]),Math.abs(R[i]));
   if(this.on)this.num=Math.min(MAX*2,this.num+2);
   this.pos=(p+2)%(MAX*2);
  }
 }
 meter(){
  const a={t:this.here?this.stream.i/this.stream.n:this.deck.p/(this.deck.n||1),peak:this.peak,input:this.stream.inPeak,cap:this.num/(this.n*2),raw:this.raw/(this.n*2)};
  this.peak=this.stream.inPeak=0;return a;
 }
}
return {analyzeTrack,fitReferences,train,fresh,validModel,describe,measure,grow,atmosphere:{"n":0,"yes":0,"w":[0,0,0,0,0,0,0,0,0,0],"ref":{"count":1,"windows":1,"pulsed":0,"centers":[{"center":[-0.4136927610759962,-0.015815916679426556,0.7202527564175787,0.18427168335384397,0,0,0.8438487720326439,0,0,-0.7552548290980988],"w":1,"grid":0}],"focus":[0.7457028408011912,0.736362712044498,0.6532296732942519],"envelopes":[[0.10795998183156098,0.18657650783283244,0.10914623104877615,0.761443889129729,0.13581545783296126],[0.04854291216055726,0.15091638900168833,0.06203384815786187,0.837223534655001,0.12147757927236454],[0.05407983538073536,0.1996946692367885,0.08454332308644466,0.7700192017726767,0.06501321014618662],[0.06112010463683707,0.12940891826058581,0.06246183033192589,0.8581375772276875,0.20362807258452129]],"knobs":[1,1,1]}}}})())RHCORE"
