(function(G){'use strict';
 const cl=(v,a=0,b=1)=>Math.max(a,Math.min(b,v)),sm=t=>{t=cl(t);return t*t*(3-2*t)},mix=(a,b,t)=>a+(b-a)*t;
 function createRenderer({createCanvas,images,config:C}){
  const cache=new Map(),T=C.motion.tangent,baseN=C.motion.normal_forward,pivot=[1024,512];
  function scene(w,h,mode,next){let key=[w,h,mode,next].join('_');if(cache.has(key))return cache.get(key);let c=createCanvas(w,h),g=c.getContext('2d'),s=w/1000;
   let bg=g.createRadialGradient(w*.48,h*.5,0,w*.5,h*.5,w*.75);bg.addColorStop(0,'#18103e');bg.addColorStop(1,'#08051e');g.fillStyle=bg;g.fillRect(0,0,w,h);g.strokeStyle='#684375';g.lineWidth=Math.max(1,s);g.beginPath();g.roundRect(w*.018,h*.025,w*.964,h*.95,20*s);g.stroke();
   g.save();g.globalAlpha=.22;g.strokeStyle='#9858be';for(let j=0;j<4;j++){g.beginPath();g.moveTo(0,h*(.92+j*.01));g.bezierCurveTo(w*.3,h*.82,w*.72,h*1.03,w,h*.85);g.stroke();}g.restore();
   const headerNext=mode==='full'&&next;g.fillStyle='#f5dbba';g.font=`${27*s}px "Noto Serif CJK TC",serif`;g.fillText(headerNext?'天賦與起始能力':'選擇你的種族',w*.055,h*.112);
   g.font=`${16*s}px "Noto Serif CJK TC",serif`;const steps=['種族','天賦','外貌'];for(let i=0;i<3;i++){let x=w*(.50+i*.14),active=i===(headerNext?1:0);g.strokeStyle=active?'#ffa76e':'#705482';g.fillStyle=active?'#f9d5ac':'#b6a4c9';g.beginPath();g.roundRect(x,h*.065,w*.11,h*.066,12*s);g.stroke();g.fillText(steps[i],x+w*.033,h*.109);}
   g.strokeStyle='#47305e';g.beginPath();g.moveTo(w*.05,h*.157);g.lineTo(w*.95,h*.157);g.stroke();
   const labels=next?['靈感','洞察','韌性']:['人族','精靈','龍裔'];for(let i=0;i<3;i++){let x=w*(.095+i*.29),y=h*.29,cw=w*.23,ch=h*.36;g.fillStyle=i===0?'#281841':'#18112e';g.strokeStyle=i===0?'#e9a083':'#725180';g.beginPath();g.roundRect(x,y,cw,ch,13*s);g.fill();g.stroke();g.save();g.translate(x+cw/2,y+ch*.38);g.strokeStyle=i===0?'#ffb785':'#ba83d7';g.lineWidth=1.4*s;g.beginPath();for(let k=0;k<4;k++){let a=k*Math.PI/2;let px=Math.cos(a)*24*s,py=Math.sin(a)*32*s;if(k)g.lineTo(px,py);else g.moveTo(px,py);}g.closePath();g.stroke();g.restore();g.fillStyle='#e9d8e9';g.font=`${23*s}px "Noto Serif CJK TC",serif`;g.fillText(labels[i],x+cw*.32,y+ch*.76);}
   g.font=`${16*s}px "Noto Serif CJK TC",serif`;g.fillStyle='#beaec9';g.fillText('返回',w*.065,h*.908);g.strokeStyle='#d28d9b';g.beginPath();g.roundRect(w*.79,h*.855,w*.145,h*.075,17*s);g.stroke();g.fillStyle='#f5d4b9';g.fillText(headerNext?'確認天賦':'下一步',w*.818,h*.905);
   cache.set(key,c);return c;
  }
  function metrics(w,h,mode){const p=C.profiles[mode],r=p.clip,clip=[r[0]*w,r[1]*h,r[2]*w,r[3]*h],cw=clip[2],ch=clip[3],span=Math.abs(T[0])*cw+Math.abs(T[1])*ch,k=p.overscan*span/1536,halfQ=(Math.abs(baseN[0])*cw+Math.abs(baseN[1])*ch)/2;
   // Master visible bounds projected on N relative to registration pivot: conservative [-300,+210].
   return {p,clip,k,cx:clip[0]+cw/2,cy:clip[1]+ch/2,halfQ,start:-halfQ-210*k-24,end:halfQ+300*k+24,feather:p.coverage_softness_fraction*Math.min(cw,ch)};
  }
  function distance(t,m){return mix(m.start,m.end,sm((t-.035)/.93));}
  function render(canvas,{mode='content',time_ms=0,direction=1,show_ui=true,bg='#0b0729',reduced_motion=false}={}){
   const w=canvas.width,h=canvas.height,base=canvas.getContext('2d'),m=metrics(w,h,mode),p=m.p,t=cl(time_ms/p.duration_ms),n=baseN.map(v=>v*(direction<0?-1:1)),D=distance(t,m);let g=base;g.clearRect(0,0,w,h);
   if(reduced_motion){if(show_ui){g.drawImage(scene(w,h,mode,false),0,0);g.save();g.beginPath();g.rect(...m.clip);g.clip();g.globalAlpha=sm(time_ms/120);g.drawImage(scene(w,h,mode,true),0,0);g.restore();}else{g.fillStyle=bg;g.fillRect(0,0,w,h);}return {mode,t:cl(time_ms/120),reduced_motion:true,clip:m.clip};}
   if(show_ui){g.drawImage(scene(w,h,mode,false),0,0);const fresh=createCanvas(w,h),f=fresh.getContext('2d');f.drawImage(scene(w,h,mode,true),0,0);const mask=createCanvas(w,h),a=mask.getContext('2d');a.save();a.beginPath();a.rect(...m.clip);a.clip();
    if(t>=1){a.fillStyle='#fff';a.fillRect(...m.clip);}else if(t>0){let grad=a.createLinearGradient(m.cx+n[0]*(D-m.feather/2),m.cy+n[1]*(D-m.feather/2),m.cx+n[0]*(D+m.feather/2),m.cy+n[1]*(D+m.feather/2));grad.addColorStop(0,'#fff');grad.addColorStop(1,'rgba(255,255,255,0)');a.fillStyle=grad;a.fillRect(...m.clip);}a.restore();f.globalCompositeOperation='destination-in';f.drawImage(mask,0,0);g.drawImage(fresh,0,0);
   }else{g.fillStyle=bg;g.fillRect(0,0,w,h);}
   const effect=createCanvas(w,h);g=effect.getContext('2d');const globalFade=sm(t/.09)*(1-sm((t-.86)/.14));g.save();g.beginPath();g.rect(...m.clip);g.clip();
   for(const asset of C.assets.filter(a=>a.id!=='ST_05').sort((a,b)=>a.z-b.z)){
    let lag=asset.id==='ST_03'?p.lag_ms.black:asset.id==='ST_04'?p.lag_ms.white:0,dd=distance(cl((time_ms-lag)/p.duration_ms),m),opacity=asset.id==='ST_03'?p.ink_opacity:asset.id==='ST_04'?p.white_opacity:asset.id==='ST_02'?p.ridge_opacity:p.art_opacity;
    // Static master already includes the wake. Lag is intentionally small and fades out before completion.
    g.save();g.globalAlpha=globalFade*opacity*(asset.id==='ST_02'?.90+.10*Math.sin(t*Math.PI):1);g.translate(m.cx+n[0]*dd,m.cy+n[1]*dd);g.scale(m.k,m.k);
    if(direction<0){const nx=baseN[0],ny=baseN[1];g.transform(1-2*nx*nx,-2*nx*ny,-2*nx*ny,1-2*ny*ny,0,0);}g.translate(-pivot[0],-pivot[1]);g.drawImage(images[asset.id],...asset.offset_in_common);g.restore();
   }
   let seed=C.seed;const rand=()=>{seed=(1664525*seed+1013904223)>>>0;return seed/4294967296;};const atlas=images.ST_05;
   for(let i=0;i<p.particle_count;i++){let b=.16+rand()*.33,l=.25+rand()*.22,u=rand()-.5,sgn=rand()<.5?-1:1,vel=28+rand()*48,size=mix(p.particle_cell_px[0],p.particle_cell_px[1],rand())*w/1000,spin=sgn*(.45+rand()*.8),phase=rand()*Math.PI*2,age=(t-b)/l;if(age<0||age>1)continue;let spawnD=distance(b,m),along=u*(Math.abs(T[0])*m.clip[2]+Math.abs(T[1])*m.clip[3])*.9,x=m.cx+T[0]*along+n[0]*(spawnD-18)+T[0]*sgn*vel*age*w/1000-n[0]*age*26,y=m.cy+T[1]*along+n[1]*(spawnD-18)+T[1]*sgn*vel*age*w/1000-n[1]*age*26,cell=i%4;
    g.save();g.globalAlpha=.7*sm(age/.13)*(1-sm((age-.35)/.65));g.translate(x,y);g.rotate(phase+spin*age);g.drawImage(atlas,cell%2*256,(cell/2|0)*256,256,256,-size/2,-size/2,size,size);g.restore();
   }g.restore();
   if(mode==='content'){
    const mask=createCanvas(w,h),a=mask.getContext('2d'),[x,y,cw,ch]=m.clip,f=12*w/1586;a.fillStyle='#fff';a.fillRect(x,y,cw,ch);a.globalCompositeOperation='destination-in';
    for(const [x0,y0,x1,y1] of [[x,y,x+f,y],[x+cw,y,x+cw-f,y],[x,y,x,y+f],[x,y+ch,x,y+ch-f]]){let grad=a.createLinearGradient(x0,y0,x1,y1);grad.addColorStop(0,'rgba(255,255,255,0)');grad.addColorStop(1,'#fff');a.fillStyle=grad;a.fillRect(x,y,cw,ch);}
    g.globalCompositeOperation='destination-in';g.drawImage(mask,0,0);
   }
   base.drawImage(effect,0,0);return {mode,t,clip:m.clip,scale:m.k,distance:D,direction};
  }
  return {render,metrics,scene};
 }
 const api={createRenderer};if(typeof module!=='undefined'&&module.exports)module.exports=api;G.MinorTransition=api;
})(typeof globalThis!=='undefined'?globalThis:this);
