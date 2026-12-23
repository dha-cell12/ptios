#pragma once
#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "TLinkTouchProfileNative.h"
static inline NSString *TLinkTouchProfilePreludeSource(){return [NSString stringWithUTF8String:R"TLINKPROFILE(
(function(g){
  'use strict';
  var d=g.device, mode=g._tlinkTouchProfileMode, call=g._tlinkTouchProfileCall;
  if(!d||typeof call!=='function')throw new Error('touch_profile_backend_missing');
  var names=['tap','longPress','swipe','gesture','zoom','batch'], originals={}, descriptors={}, installed=false;
  var cfg={preset:'exact',radius:3,timingJitter:0.1,varyExplicitTiming:false,debug:false}, state=1, seed=1, last=null, sequence=0, fallbacks=0;
  var own=Object.prototype.hasOwnProperty;
  function has(o,k){return o!=null&&own.call(o,k);}
  function finite(v){return typeof v==='number'&&isFinite(v);}
  function number(v){var n=Number(v);if(!isFinite(n))throw new Error('touch_profile_invalid_number');return n;}
  function integer(v){return v<0?Math.ceil(v):Math.floor(v);}
  function copy(o){var r={};if(o)for(var k in o)if(has(o,k))r[k]=o[k];return r;}
  function random(){var x=state;x^=x<<13;x^=x>>>17;x^=x<<5;state=x>>>0;return state/4294967296;}
  function rounded(v){var scale=mode==='troll'?1:100;return Math.round(v*scale)/scale;}
  function duration(v){v=number(v);if(mode==='troll')v=v>20?v:Math.max(0,v)*1000;return Math.round(Math.min(60000,Math.max(0,v)));}
  function options(name,a){var i=name==='tap'?2:name==='longPress'?3:name==='swipe'?5:name==='gesture'?1:name==='zoom'?4:1;
    return a[i]&&typeof a[i]==='object'?a[i]:{};}
  function bounds(o,screen){
    var b={x:0,y:0,width:number(screen.width),height:number(screen.height)};
    if(b.width<=0||b.height<=0)throw new Error('touch_profile_screen_unavailable');
    if(o.targetRect!=null){var r=o.targetRect;
      if(!r||typeof r!=='object'||!finite(r.x)||!finite(r.y)||!finite(r.width)||!finite(r.height)||r.width<=0||r.height<=0)throw new Error('touch_profile_invalid_target_rect');
      var x=Math.max(0,r.x),y=Math.max(0,r.y),right=Math.min(b.width,r.x+r.width),bottom=Math.min(b.height,r.y+r.height);
      b={x:x,y:y,width:right-x,height:bottom-y};if(b.width<=0||b.height<=0)throw new Error('touch_profile_invalid_target_rect');
    }return b;
  }
  function within(frames,b){for(var i=0;i<frames.length;i++)for(var j=0;j<frames[i].length;j++){
    var q=frames[i][j];if(!finite(q[0])||!finite(q[1])||q[0]<b.x||q[1]<b.y||q[0]>=b.x+b.width||q[1]>=b.y+b.height)return false;
  }return true;}
  function point(p){var x,y;if(Array.isArray(p)&&p.length===2){x=p[0];y=p[1];}
    else if(p&&typeof p==='object'){x=p.x;y=p.y;}else throw new Error('touch_profile_invalid_point');
    return [rounded(number(x)),rounded(number(y))];}
  function make(name,a,o,screen,exact,batch){
    var p={task:name==='tap'||name==='longPress'?62:name==='swipe'?63:64,durationMs:0,finger:0,fingerCount:1,zoom:false,frames:[]};
    var explicit=false, steps=0, pts=[],x1=0,y1=0,x2=0,y2=0,bend=0;
    var radius=exact?0:has(o,'radius')?number(o.radius):cfg.radius;
    if(radius<0||radius>30)throw new Error('touch_profile_radius_out_of_range');
    if(name==='tap'||name==='longPress'){
      pts=[point([a[0],a[1]])];explicit=name==='longPress'||has(o,'durationMs');
      p.durationMs=name==='tap'?(has(o,'durationMs')?Math.round(number(o.durationMs)):50):duration(a[2]);
    }else if(name==='swipe'){
      pts=[point([a[0],a[1]]),point([a[2],a[3]])];explicit=batch?has(o,mode==='troll'?'durationMs':'duration'):a.length>4&&a[4]!=null;
      p.durationMs=batch?Math.round(number(a[4])):a[4]==null?300:duration(a[4]);
      var dx=pts[1][0]-pts[0][0],dy=pts[1][1]-pts[0][1],length=Math.sqrt(dx*dx+dy*dy);
      bend=exact?0:(random()-random())*Math.min(3,length*0.01);
      steps=Math.max(2,Math.min(120,Math.floor(p.durationMs/16)));
    }else if(name==='gesture'){
      if(!Array.isArray(a[0])||a[0].length<2||a[0].length>512)throw new Error('touch_profile_invalid_gesture');
      for(var n=0;n<a[0].length;n++)pts.push(point(a[0][n]));
      p.finger=has(o,'finger')?integer(number(o.finger)):0;explicit=has(o,'duration')||has(o,'durationMs');
      if(batch||mode==='root')p.durationMs=integer(number(has(o,'duration')?o.duration:has(o,'durationMs')?o.durationMs:300));
      else p.durationMs=has(o,'durationMs')?integer(number(o.durationMs)):Math.round(number(has(o,'duration')?o.duration:0.3)*1000);
    }else if(name==='zoom'){
      x1=Math.round(number(a[0])*100)/100;y1=Math.round(number(a[1])*100)/100;
      var start=Math.round(number(a[2])*100)/100,end=Math.round(number(a[3])*100)/100;
      p.zoom=true;p.fingerCount=has(o,'fingerCount')?integer(number(o.fingerCount)):2;
      p.finger=has(o,'baseFinger')?integer(number(o.baseFinger)):0;steps=has(o,'steps')?integer(number(o.steps)):20;
      p.durationMs=has(o,'durationMs')?integer(number(o.durationMs)):300;explicit=has(o,'durationMs');
      var angle=has(o,'angleDegrees')?Math.round(number(o.angleDegrees)*100)/100:0;
      if((p.fingerCount!==2&&p.fingerCount!==3)||steps<2||steps>120||start<=0||end<=0||start===end||angle< -360||angle>360||p.durationMs<50||p.durationMs>5000)throw new Error('touch_profile_invalid_zoom');
      for(var s=0;s<=steps;s++){var frame=[],r=start+(end-start)*s/steps;
        for(var f=0;f<p.fingerCount;f++){var theta=angle*Math.PI/180+2*Math.PI*f/p.fingerCount;frame.push([x1+Math.cos(theta)*r,y1+Math.sin(theta)*r]);}p.frames.push(frame);}
    }else throw new Error('touch_profile_unknown_method');
    if(p.durationMs<0||p.durationMs>60000||p.finger<0||p.finger+p.fingerCount>20)throw new Error('touch_profile_invalid_timing_or_finger');
    if(!exact&&(!explicit||o.varyExplicitTiming===true||cfg.varyExplicitTiming)){
      var factor=1+(random()-random())*cfg.timingJitter;p.durationMs=Math.round(p.durationMs*factor);
      p.durationMs=Math.max(p.zoom?50:0,Math.min(p.zoom?5000:60000,p.durationMs));
    }
    function build(ox,oy,curve){var frames=[];
      if(name==='swipe'){
        var vx=pts[1][0]-pts[0][0],vy=pts[1][1]-pts[0][1],len=Math.sqrt(vx*vx+vy*vy);
        for(var i=0;i<=steps;i++){var t=i/steps,e=exact?t:t*t*t*(10+t*(-15+6*t)),w=4*e*(1-e)*curve;
          frames.push([[rounded(pts[0][0]+vx*e+(len?-vy/len*w:0)+ox),rounded(pts[0][1]+vy*e+(len?vx/len*w:0)+oy)]]);}
      }else if(name==='zoom'){
        for(var j=0;j<p.frames.length;j++){var row=[];for(var k=0;k<p.fingerCount;k++)row.push([p.frames[j][k][0]+ox,p.frames[j][k][1]+oy]);frames.push(row);}
      }else for(var q=0;q<pts.length;q++)frames.push([[rounded(pts[q][0]+ox),rounded(pts[q][1]+oy)]]);
      return frames;
    }
    var b=bounds(o,screen),base=build(0,0,0);if(!within(base,b))throw new Error('touch_profile_target_out_of_bounds');
    var selected=null;
    for(var attempt=0;attempt<16;attempt++){
      var ox=radius?rounded((random()-random())*radius):0,oy=radius?rounded((random()-random())*radius):0;
      if(ox*ox+oy*oy>radius*radius)continue;
      var candidate=build(ox,oy,bend);if(within(candidate,b)){selected=candidate;break;}
    }
    p.frames=selected||base;return p;
  }
  function invoke(name,args){
    if(cfg.preset==='exact')return originals[name].apply(d,args);
    var a=Array.prototype.slice.call(args),o=options(name,a);
    if(o.touchProfile==='exact')return originals[name].apply(d,args);
    if(name==='batch'){
      var check=a[0];if(!Array.isArray(check)||!check.length||check.length>256)return fallback(name,args);
      for(var b=0;b<check.length;b++)if(!check[b]||typeof check[b]!=='object'||Array.isArray(check[b])||check[b].touchProfile==='exact')return fallback(name,args);
    }
    var screen=d.getScreenSize();if(!screen||screen.ok===false||!finite(screen.width)||!finite(screen.height)||screen.width<=0||screen.height<=0)return fallback(name,args);
    var saved=state,plans=[],total=0;
    try{
      if(name==='batch'){
        var commands=a[0];if(!Array.isArray(commands)||commands.length>256||!commands.length)return fallback(name,args);
        for(var c=0;c<commands.length;c++)if(!commands[c]||typeof commands[c]!=='object'||Array.isArray(commands[c])||commands[c].touchProfile==='exact')return fallback(name,args);
        for(var k=0;k<commands.length;k++){
          var cmd=commands[k],rawKind=mode==='troll'?(cmd.type==null?(cmd.kind==null?'tap':cmd.kind):cmd.type):cmd.type;
          var kind=String(rawKind||'').toLowerCase(),ca,co=copy(o),durationKey=mode==='troll'?'durationMs':'duration';
          for(var key in cmd)if(has(cmd,key))co[key]=cmd[key];
          if(kind==='tap')ca=[cmd.x,cmd.y];
          else if(kind==='swipe')ca=[cmd.x1,cmd.y1,cmd.x2,cmd.y2,has(cmd,durationKey)?cmd[durationKey]:300];
          else if(kind==='gesture')ca=[cmd.points,cmd];else throw new Error('touch_profile_invalid_batch_command');
          if(kind==='tap'){delete co.durationMs;if(has(cmd,durationKey))co.durationMs=cmd[durationKey];}
          var plan=make(kind,ca,co,screen,cmd.touchProfile==='exact',true);total+=plan.frames.length;
          if(total>8192){state=saved;return fallback(name,args);}plans.push(plan);
        }
      }else {var plan=make(name,a,o,screen,false,false);plans=[plan];total=plan.frames.length;}
      var envelope={v:1,plans:plans};
      if(total>8192||JSON.stringify(envelope).length>262144){state=saved;return fallback(name,args);}
      var nativeArgs=name==='batch'?[a[0]]:a.slice(0,name==='tap'?2:name==='longPress'?3:name==='swipe'?5:name==='gesture'?2:5);
      nativeArgs.push({__tlinkTouchProfileV1:envelope});sequence++;last=cfg.debug?JSON.parse(JSON.stringify(envelope)):null;
    }catch(error){state=saved;throw error;}
    return call(name,nativeArgs);
  }
  function fallback(name,args){last=null;fallbacks++;return originals[name].apply(d,args);}
  function install(){
    if(installed)return;
    var changed=[];
    try{for(var n=0;n<names.length;n++){var name=names[n];if(typeof d[name]!=='function')continue;
      originals[name]=d[name];descriptors[name]=Object.getOwnPropertyDescriptor(d,name);
      (function(key){Object.defineProperty(d,key,{configurable:true,enumerable:true,writable:true,value:function(){return invoke(key,arguments);}});})(name);changed.push(name);
    }}catch(error){for(var i=changed.length-1;i>=0;i--){var key=changed[i];if(descriptors[key])Object.defineProperty(d,key,descriptors[key]);else delete d[key];}throw error;}
    installed=true;
  }
  d.setTouchProfile=function(value){
    var o=typeof value==='string'?{preset:value}:copy(value),preset=o.preset||'exact';
    if(preset!=='exact'&&preset!=='natural-light')throw new Error('touch_profile_unknown_preset');
    var next={preset:preset,radius:has(o,'radius')?number(o.radius):3,timingJitter:has(o,'timingJitter')?number(o.timingJitter):0.1,varyExplicitTiming:o.varyExplicitTiming===true,debug:o.debug===true};
    if(next.radius<0||next.radius>30||next.timingJitter<0||next.timingJitter>0.1)throw new Error('touch_profile_options_out_of_range');
    var nextSeed=has(o,'seed')?number(o.seed):preset==='exact'?seed:Math.floor(Math.random()*4294967296);
    if(nextSeed<0||nextSeed>4294967295||nextSeed!==Math.floor(nextSeed))throw new Error('touch_profile_invalid_seed');
    if(preset!=='exact')install();cfg=next;seed=nextSeed;state=(seed>>>0)||1831565813;last=null;sequence=0;fallbacks=0;
    return d.getTouchProfile();
  };
  d.getTouchProfile=function(){var out=copy(cfg);out.seed=seed;out.sequence=sequence;out.exactFallbacks=fallbacks;if(last)out.lastPlan=JSON.parse(JSON.stringify(last));return out;};
})(this);
)TLINKPROFILE"];}
static inline void TLinkInstallTouchProfile(JSContext *context,NSString *mode,NSDictionary *(^invoke)(NSString *,NSArray *)){
    context[@"_tlinkTouchProfileMode"]=mode;
    context[@"_tlinkTouchProfileCall"]=^NSDictionary *(NSString *method,NSArray *arguments){
        if(!TLinkTouchProfileTask(method)||![arguments isKindOfClass:[NSArray class]])return @{@"ok":@(false),@"error":@"invalid_touch_profile_method"};
        return invoke(method,arguments);
    };
    [context evaluateScript:TLinkTouchProfilePreludeSource() withSourceURL:[NSURL URLWithString:@"tlinkauto://touch-profile-v1.js"]];
}
