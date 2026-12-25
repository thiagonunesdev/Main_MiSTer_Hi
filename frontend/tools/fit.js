// One drawing for every size: where the pixels of a smaller one begin, so that its lines fall on whole pixels.
// one master drawing (n x n, 0..1) put on w x h pixels: the edges of its strokes go to the edges of pixels
function cuts(n, w, at){ // at(line, i) -> value ; returns w+1 boundaries
 const pre=[];for(let l=0;l<n;l++){const a=new Float64Array(n+1);for(let i=0;i<n;i++)a[i+1]=a[i]+at(l,i);pre.push(a)}
 const both=(a,b)=>cost(a,b)+cost(n-b,n-a);
 const avg=n/w, memo=new Map();
 const cost=(a,b)=>{const k=a*200+b;if(memo.has(k))return memo.get(k);let s=0;for(let l=0;l<n;l++){const p=(pre[l][b]-pre[l][a])/(b-a);s+=p*(1-p)}s=s*(b-a)/avg+ (b-a-avg)**2/avg/avg*2.2;memo.set(k,s);return s};
 const run=(count,end,c,last)=>{const mx=Math.max(2,Math.ceil(avg*1.9));let best=[new Float64Array(n+1).fill(1e9)],from=[];best[0][0]=0;
  for(let k=1;k<=count;k++){const B=new Float64Array(n+1).fill(1e9),F=new Int32Array(n+1);for(let e=1;e<=end;e++)for(let a=Math.max(0,e-mx);a<e;a++){if(best[k-1][a]>=1e9)continue;const off=(e-k*avg)/avg;if(Math.abs(off)>.55)continue;const v=best[k-1][a]+c(a,e)+off*off*8*(c===both?2:1);if(v<B[e]){B[e]=v;F[e]=a}}best.push(B);from.push(F)}
  let be=-1,bv=1e9;for(let e=0;e<=end;e++){const v=best[count][e]+last(e);if(v<bv){bv=v;be=e}}const r=[be];for(let k=count;k>0;k--)r.unshift(r[0]=from[k-1][r[0]])&&0;return{v:bv,e:be,best,from}};
 const path=(r,count)=>{const o=[r.e];let e=r.e;for(let k=count;k>0;k--){e=r.from[k-1][e];o.unshift(e)}return o};
 const free=run(w,n,cost,e=>e==n?0:1e9);
 const hw=w>>1, m=n/2;
 const sym=run(hw,m,both,e=>w&1?(e<m?cost(e,n-e):1e9):(e==m?0:1e9));
 const ps=path(sym,hw); const full=ps.concat(ps.slice().reverse().map(v=>n-v).slice(w&1?0:1));
 return sym.v<free.v*1.35+1?full:path(free,w);
}
function fit(M,n,w,h,k=1.7){const X=cuts(n,w,(l,i)=>M[l*n+i]),Y=cuts(n,h,(l,i)=>M[i*n+l]);const o=[];
 for(let j=0;j<h;j++){const r=[];for(let i=0;i<w;i++){let s=0;for(let y=Y[j];y<Y[j+1];y++)for(let x=X[i];x<X[i+1];x++)s+=M[y*n+x];s/=(Y[j+1]-Y[j])*(X[i+1]-X[i]);r.push(Math.max(0,Math.min(1,(s-.5)*k+.5)))}o.push(r)}return o}

module.exports={fit,cuts};
