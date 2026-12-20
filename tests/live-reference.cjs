// Run in a temporary directory with an absolute path to v0.5 HTML.
const fs=require('fs'),s=fs.readFileSync(process.argv[2],'utf8');
let [core,,,media]=Array.from(s.matchAll(/<script[^>]*>([^]*?)<\/script>/g),m=>m[1]);
let {AUDIO,Rack,liveMap,point}=new Function(core+'\n'+media+';return {AUDIO,Rack,liveMap,point}')();
const file=Buffer.from(AUDIO.bed,'base64').subarray(44);
fs.writeFileSync('demo.raw',file);
let n=file.length/4,pcm=new Int16Array(file.buffer,file.byteOffset,n*2);
let L=new Float32Array(128),R=L.slice(),u=L.slice(),v=L.slice();
for(let travel of [0,1,2]){
 let q=new Rack(),out=new Float32Array(2*n);
 q.set({arm:true,live:true,play:true,map:liveMap(1681,n),frames:n,xy:point(3,1),pattern:0,travel});
 for(let i=0;i<n;i+=128){
  for(let k=0;k<128;k++){L[k]=pcm[2*(i+k)%pcm.length]/32768;R[k]=pcm[(2*(i+k)+1)%pcm.length]/32768}
  q.block([L,R],u,v);
  for(let k=0;k<128;k++){out[2*(i+k)]=u[k];out[2*(i+k)+1]=v[k]}
 }
 fs.writeFileSync('live'+travel+'.raw',Buffer.from(out.buffer));
}
