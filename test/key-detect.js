// Songcraft Key Finder — 判定ロジック（key-finder.html の analyze() と同一。プラグイン側C++はこれと同じ結果になること）
const MAJ=[0,2,4,5,7,9,11], NAT=[0,2,3,5,7,8,10];
const KK_MAJ=[6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88];
const KK_MIN=[6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17];
function pearson(x,y){const n=x.length;let mx=0,my=0;for(let i=0;i<n;i++){mx+=x[i];my+=y[i]}mx/=n;my/=n;let a=0,b=0,c=0;for(let i=0;i<n;i++){const dx=x[i]-mx,dy=y[i]-my;a+=dx*dy;b+=dx*dx;c+=dy*dy}return b&&c?a/Math.sqrt(b*c):0}
// melody: [{m: midi note, d: duration in beats}] in time order
function analyze(mel){
  const hist=Array(12).fill(0);
  mel.forEach(n=>{hist[n.m%12]+=n.d});
  const used=[...new Set(mel.map(n=>n.m%12))].sort((a,b)=>a-b);
  const first=mel[0].m%12, last=mel[mel.length-1].m%12, ranking=[];
  for(const mode of ['major','minor']){
    const P=mode==='major'?KK_MAJ:KK_MIN;
    for(let t=0;t<12;t++){
      const rot=hist.map((_,i)=>P[(i-t+12)%12]);
      const corr=pearson(hist,rot);
      const rel=used.map(pc=>(pc-t+12)%12);
      const allowed=mode==='major'?MAJ:NAT.concat([9,11]);
      const outside=rel.filter(i=>!allowed.includes(i));
      const leading=mode==='minor'&&rel.includes(11);
      const score=corr+(last===t?0.25:0)+(first===t?0.05:0)-0.3*outside.length+(leading?0.1:0);
      ranking.push({t,mode,corr,outsideCount:outside.length,leading,score});
    }
  }
  ranking.sort((a,b)=>b.score-a.score);
  return {hist,used,first,last,ranking};
}
if(typeof module!=='undefined')module.exports={analyze,KK_MAJ,KK_MIN};
