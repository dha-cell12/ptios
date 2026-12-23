import assert from 'node:assert/strict';
import vm from 'node:vm';
export function checkTouchProfileJS(source){
  function create(mode='root',screen={ok:true,width:1000,height:2000}){
    const calls=[],plans=[];let bounds=0;const d={getScreenSize(){bounds++;return screen;}};
    for(const name of ['tap','longPress','swipe','gesture','zoom','batch','runTask'])d[name]=function(...args){calls.push({name,args});return {ok:true,raw:'legacy',name};};
    const original=d.tap;const context={device:d,_tlinkTouchProfileMode:mode,_tlinkTouchProfileCall(name,args){plans.push(JSON.parse(JSON.stringify({name,args})));return {ok:true,raw:'0\r\n'};}};
    vm.runInNewContext(source,context);return {d,calls,plans,original,bounds:()=>bounds};
  }
  const cold=create();assert.equal(cold.d.tap,cold.original);cold.d.tap(1,2);assert.equal(cold.bounds(),0);assert.equal(cold.plans.length,0);
  cold.d.setTouchProfile('exact');cold.d.swipe(1,2,3,4,300);assert.equal(cold.bounds(),0);
  cold.d.setTouchProfile({preset:'natural-light',seed:1234});cold.d.tap(100,200,{touchProfile:'exact'});assert.equal(cold.plans.length,0);
  const e=create();e.d.setTouchProfile({preset:'natural-light',seed:1234,debug:true});
  const run=d=>{d.tap(100,200);d.longPress(100,200,500);d.swipe(100,200,700,1000,300);d.gesture([[100,200],{x:110,y:240}],{durationMs:400,finger:2});d.zoom(500,700,30,80,{durationMs:300,fingerCount:3});};
  const f=create();f.d.setTouchProfile({preset:'natural-light',seed:1234,debug:true});run(e.d);run(f.d);assert.deepEqual(e.plans,f.plans);
  assert.equal(e.plans[0].args.at(-1).__tlinkTouchProfileV1.plans[0].durationMs>=45,true);
  assert.equal(e.plans[1].args.at(-1).__tlinkTouchProfileV1.plans[0].durationMs,500);
  assert.equal(e.plans[2].args.at(-1).__tlinkTouchProfileV1.plans[0].durationMs,300);
  for(const mode of ['root','troll']){
    const r=create(mode);r.d.setTouchProfile({preset:'natural-light',seed:42});
    r.d.swipe(100,200,800,200);const defaultSwipe=r.plans.pop().args.at(-1).__tlinkTouchProfileV1.plans[0];
    assert.ok(defaultSwipe.durationMs>=270&&defaultSwipe.durationMs<=330);
    for(let n=0;n<10000;n++){
      r.d.tap(100,200);const tap=r.plans.pop().args.at(-1).__tlinkTouchProfileV1.plans[0];
      const [x,y]=tap.frames[0][0];assert.ok((x-100)**2+(y-200)**2<=9.000001);assert.ok(tap.durationMs>=45&&tap.durationMs<=55);
      r.d.swipe(100,200,800,200,mode==='root'?300:0.3);const swipe=r.plans.pop().args.at(-1).__tlinkTouchProfileV1.plans[0];
      assert.equal(swipe.durationMs,300);let previous=-Infinity;
      for(const row of swipe.frames){const q=row[0];assert.ok(q[0]>=previous-1e-7&&q[0]>=0&&q[0]<1000&&q[1]>=0&&q[1]<2000);previous=q[0];}
      assert.ok(Math.abs(swipe.frames.at(-1)[0][0]-swipe.frames[0][0][0]-700)<1e-6);
    }
    r.d.setTouchProfile('exact');const before=r.bounds();r.d.tap(100,200);assert.equal(r.bounds(),before);
  }
  const batch=create();batch.d.setTouchProfile({preset:'natural-light',seed:77});
  batch.d.batch([{type:'tap',x:100,y:100},{type:'swipe',x1:100,y1:100,x2:500,y2:500,duration:300},{type:'gesture',points:[[100,100],[200,200]],duration:400}]);
  assert.equal(batch.plans[0].args[1].__tlinkTouchProfileV1.plans.length,3);
  const count=batch.plans.length;batch.d.batch(['62100;;100',{type:'tap',x:100,y:100}]);assert.equal(batch.plans.length,count);
  const tsBatch=create('troll');tsBatch.d.setTouchProfile({preset:'natural-light',seed:17});
  tsBatch.d.batch([{x:100,y:200,durationMs:80},{kind:'swipe',x1:100,y1:200,x2:200,y2:300,durationMs:400}]);
  assert.deepEqual(tsBatch.plans[0].args[1].__tlinkTouchProfileV1.plans.map(p=>p.durationMs),[80,400]);
  batch.d.batch([{type:'tap',x:100,y:100}],{radius:0,targetRect:{x:100,y:100,width:1,height:1}});
  assert.deepEqual(batch.plans.pop().args[1].__tlinkTouchProfileV1.plans[0].frames[0][0],[100,100]);
  for(const fingers of [2,3]){const z=create();z.d.setTouchProfile({preset:'natural-light',seed:11});z.d.zoom(500,700,30,80,{steps:120,fingerCount:fingers,durationMs:400});
    const plan=z.plans[0].args.at(-1).__tlinkTouchProfileV1.plans[0];assert.equal(plan.frames.length,121);
    for(const [index,radius]of [[0,30],[120,80]]){const frame=plan.frames[index];const cx=frame.reduce((s,p)=>s+p[0],0)/fingers,cy=frame.reduce((s,p)=>s+p[1],0)/fingers;
      assert.ok((cx-500)**2+(cy-700)**2<=9.000001);for(const [x,y]of frame)assert.ok(Math.abs(Math.hypot(x-cx,y-cy)-radius)<1e-6);}
  }
  const exactBounds=batch.bounds();batch.d.batch(['62100;;100']);assert.equal(batch.bounds(),exactBounds);
  batch.d.batch([{type:'tap',x:100,y:100,touchProfile:'exact'}]);assert.equal(batch.plans.length,count);
  assert.throws(()=>batch.d.batch([{type:'tap',x:100,y:100},{type:'swipe',x1:NaN,y1:100,x2:200,y2:200,duration:300}]));assert.equal(batch.plans.length,count);
  batch.d.tap(1,1,{targetRect:{x:0,y:0,width:2,height:2}});const point=batch.plans.at(-1).args.at(-1).__tlinkTouchProfileV1.plans[0].frames[0][0];assert.ok(point[0]>=0&&point[0]<2&&point[1]>=0&&point[1]<2);
  assert.throws(()=>batch.d.tap(50,50,{targetRect:{x:0,y:0,width:2,height:2}}));
  const cfg=batch.d.getTouchProfile();assert.throws(()=>batch.d.setTouchProfile({preset:'natural-light',radius:31}));assert.deepEqual(batch.d.getTouchProfile(),cfg);
  const missing=create('root',{ok:false});missing.d.setTouchProfile({preset:'natural-light',seed:1});missing.d.tap(1,2);assert.equal(missing.plans.length,0);assert.equal(missing.calls.length,1);
  const debug=e.d.getTouchProfile();debug.lastPlan.plans[0].frames[0][0][0]=-99;assert.notEqual(e.d.getTouchProfile().lastPlan.plans[0].frames[0][0][0],-99);
  e.d.runTask(10,'unchanged');assert.equal(e.calls.at(-1).name,'runTask');
  const edge=create();edge.d.setTouchProfile({preset:'natural-light',seed:19});
  for(const [x,y]of [[0,0],[999,0],[0,1999],[999,1999]]){edge.d.tap(x,y);const p=edge.plans.pop().args.at(-1).__tlinkTouchProfileV1.plans[0].frames[0][0];assert.ok(p[0]>=0&&p[0]<1000&&p[1]>=0&&p[1]<2000);}
  edge.d.setTouchProfile({preset:'natural-light',seed:19});
  const huge=Array.from({length:256},()=>({type:'gesture',points:Array.from({length:512},(_,n)=>[100+n,100]),duration:100}));
  edge.d.batch(huge);assert.equal(edge.d.getTouchProfile().exactFallbacks,1);assert.equal(edge.plans.length,0);
  const fresh=create();fresh.d.setTouchProfile({preset:'natural-light',seed:19});
  edge.d.tap(100,100);fresh.d.tap(100,100);assert.deepEqual(edge.plans.at(-1),fresh.plans.at(-1));
  console.log('Touch profile JS passed: exact passthrough/no screen reads, deterministic seeds, 20k bounded tap/swipe pairs across root/TrollStore, explicit timing, gesture/zoom, atomic batch preflight, RAW/exact fallback, target bounds, config/debug isolation and unavailable-screen fallback.');
}
