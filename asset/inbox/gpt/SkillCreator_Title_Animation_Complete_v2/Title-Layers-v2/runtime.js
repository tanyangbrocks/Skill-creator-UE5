(function(root){
const sm=(a,b,x)=>{let t=Math.max(0,Math.min(1,(x-a)/(b-a)));return t*t*(3-2*t)};
function state(layer,t,mode='idle',reduced=false){let s={dx:0,dy:0,alpha:1,rotation_deg:0},id=layer.id;if(mode==='static'||reduced)return s;let u=mode==='entry'?Math.max(0,t-2.6):t,start=sm(0,1,u);if(mode==='entry'){let times=id==='G01_lettering'?[0,.65]:id==='G02_deity'?[.85,1.6]:id==='G03_fissure'?[1.2,1.85]:id==='G04_puncture'?[1.4,1.9]:id==='G06_pearl'?[.8,1.3]:id.startsWith('G05')?[1.65+Number(id.slice(-1))*.07,2.35]:id.startsWith('G07')?[1.85,2.45]:[.55,1.45];s.alpha*=sm(...times,t)}
if(id==='G02_deity')s.alpha*=.97+.03*Math.sin(2*Math.PI*u/14);
if(id==='G06_pearl')s.alpha*=.925+.075*Math.sin(2*Math.PI*u/5.5);
if(id==='V02_halo_inner')s.rotation_deg=360*u/120;
if(id.startsWith('G05_shard_')){let j=Number(id.slice(-1))-1,A=[1,1,3,3,3,3][j],T=[9,10,7,9,11,8][j];s.dx=start*A*Math.sin(2*Math.PI*u/T+j);s.dy=start*.6*A*Math.cos(2*Math.PI*u/T+j)}
if(id.startsWith('G07_fairy_')){let j=Number(id.slice(-1))-1;s.dx=start*1.5*Math.sin(2*Math.PI*u/8+2*j);s.dy=start*2.5*Math.sin(2*Math.PI*u/10+2*j)}
if(id.startsWith('V04_mote_')){let j=Number(id.slice(-1))-1,T=[5,6,7,5.5,6.5,8][j];s.alpha*=.8+.2*Math.sin(2*Math.PI*u/T+j);}
return s}
function glitch(t,mode,reduced){if(mode==='static'||reduced)return[0,0,0];let u=mode==='entry'?Math.max(0,t-2.6):t,q=u%12;if(q<1||q>=1.18)return[0,0,0];return q<1.06?[6,-5,4]:q<1.12?[-4,6,-3]:[0,0,0]}
root.TitleMotion={state,glitch};if(typeof module!=='undefined')module.exports=root.TitleMotion;
})(typeof window!=='undefined'?window:globalThis);
