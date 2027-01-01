// Engine-neutral lifecycle reference. No game state or navigation API is assumed.
(function(G){'use strict';
 class Controller{
  constructor({prepare,commit,draw,lock,cleanup,onError=()=>{},reducedMotion=false,assetsReady=true,initialTarget=null}){Object.assign(this,{prepare,commit,draw,lock,cleanup,onError,reducedMotion,assetsReady,current:initialTarget});this.phase='idle';this.pending=null;this.active=null;this.token=0;}
  async request(target,{mode='content',direction=1}={}){
   if(this.phase!=='idle'){this.pending={target,mode,direction};return;}
   if(target===this.current)return;
   const token=++this.token;this.phase='preparing';this.active={target,mode,direction,time_ms:0,view:null};this.lock(true,mode);
   try{const view=await this.prepare(target);if(token!==this.token)return;this.active.view=view;this.active.duration_ms=this.reducedMotion||!this.assetsReady?120:mode==='full'?450:350;this.phase='playing';this.draw({...this.active,reduced_motion:this.reducedMotion||!this.assetsReady});}
   catch(error){if(token!==this.token)return;this.onError(error);this.cleanup(this.active);this.active=null;this.phase='idle';this.lock(false,mode);this._drain();}
  }
  tick(delta_ms){if(this.phase!=='playing')return;const a=this.active;a.time_ms=Math.min(a.duration_ms,a.time_ms+Math.max(0,delta_ms));this.draw({...a,reduced_motion:this.reducedMotion||!this.assetsReady});if(a.time_ms>=a.duration_ms){this.phase='committing';try{this.commit(a.target,a.view);this.current=a.target;}catch(e){this.onError(e);}finally{this.cleanup(a);this.active=null;this.phase='idle';this.lock(false,a.mode);this._drain();}}}
  _drain(){if(!this.pending)return;const q=this.pending;this.pending=null;if(q.target!==this.current)void this.request(q.target,q);}
  skip(){if(this.phase==='playing')this.tick(this.active.duration_ms);}
  cancel(){++this.token;const a=this.active;this.pending=null;this.active=null;this.phase='idle';if(a){this.cleanup(a);this.lock(false,a.mode);}}
 }
 if(typeof module!=='undefined'&&module.exports)module.exports={Controller};G.MinorTransitionController=Controller;
})(typeof globalThis!=='undefined'?globalThis:this);
