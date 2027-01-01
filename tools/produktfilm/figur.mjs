// 3MF model XML (stdin) -> binary mesh, one group per filament colour
import fs from 'fs'; import readline from 'readline';
const out=process.argv[2]; const wanted=process.argv[3];
let V=new Float32Array(1<<23),nv=0; const T=[0,1,2,3].map(()=>({a:new Uint32Array(1<<22),n:0})); let on=false;
const code={'8':1,'0C':2,'1C':3}; const odd={};
const rl=readline.createInterface({input:process.stdin,crlfDelay:Infinity});
for await(const l of rl){
 if(l.startsWith('<object')) on=l.includes(`id="${wanted}"`);
 if(!on) continue;
 if(l.startsWith('<vertex ')){const m=l.split('"'); if(nv+3>V.length){const n=new Float32Array(V.length*2);n.set(V);V=n} V[nv++]=+m[1];V[nv++]=+m[3];V[nv++]=+m[5]}
 else if(l.startsWith('<triangle ')){const m=l.split('"'); let c=0; if(m.length>7){c=code[m[7]]; if(c===undefined){odd[m[7]]=(odd[m[7]]||0)+1;c=0}}
  const t=T[c]; if(t.n+3>t.a.length){const n=new Uint32Array(t.a.length*2);n.set(t.a);t.a=n} t.a[t.n++]=+m[1];t.a[t.n++]=+m[3];t.a[t.n++]=+m[5]}
}
const lo=[1e9,1e9,1e9],hi=[-1e9,-1e9,-1e9]; for(let i=0;i<nv;i++){const k=i%3;if(V[i]<lo[k])lo[k]=V[i];if(V[i]>hi[k])hi[k]=V[i]}
const head=new Uint32Array([nv/3,...T.map(t=>t.n)]);
fs.writeFileSync(out,Buffer.concat([Buffer.from(head.buffer),Buffer.from(V.buffer,0,nv*4),...T.map(t=>Buffer.from(t.a.buffer,0,t.n*4))]));
console.log(out,'verts',nv/3,'tris',T.map(t=>t.n/3),'bbox',lo,hi,'odd',odd);
