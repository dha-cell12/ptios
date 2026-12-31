#import <Foundation/Foundation.h>
#include "js-sdk-v2-own-app-read-fixture.h"
#include "../shared/jsruntime/TLinkJSOwnAppReadBindings.h"
#include <cstdio>
using namespace FixtureOwnApp;
int main(){@autoreleasepool{
    for(unsigned mixed=0;mixed<2;++mixed){
        Fixture f(mixed!=0);JSContext *__strong previous=nil;JSValue *__strong escaped=nil;
        const bool ok=R::withReadAPI(f.registry,f.context.owner,f.endpoint,f.stop(),f.clock(),150,[&](JSContext *js,JSValue *api){
            previous=js;escaped=api;
            JSValue *check=[js evaluateScript:@"(function(a,m){var s=a.ui.snapshot(),f=a.ui.find('button'),p=a.ui.at(4,6),g=a.observe.elementGone('image'),present=a.observe.element('button');"
                "var v=s.value, keys=Object.keys(v.rows[0]).sort().join(',');"
                "var bad={valueOf:function(){throw Error('coercion');},toString:function(){throw Error('conversion');}};"
                "return Object.isFrozen(a)&&Object.isFrozen(a.ui)&&typeof a.ui.tap==='undefined'&&typeof device==='undefined'&&"
                "s.ok&&keys==='bounds,role'&&v.rows.length===1&&v.rows[0].role==='button'&&v.rows[0].bounds.x===2&&v.complete===!m&&v.deviceQualified===false&&"
                "f.value.state==='candidate'&&p.value.state==='candidate'&&!p.value.hitVerified&&present.value.satisfied&&g.value.satisfied===!m&&"
                "g.value.state===(m?'unknown':'absent_in_complete_registered_scope')&&a.ui.at(bad,0).code==='invalid_argument'&&"
                "a.ui.at(NaN,0).code==='invalid_argument'&&a.ui.at(0,0,0).code==='invalid_argument'&&a.ui.find(bad).code==='invalid_argument'&&"
                "a.ui.snapshot(bad).code==='invalid_argument'&&!JSON.stringify(s).match(/CANARY|com.example|86753|excluded|pid|token/);})"];
            return [[check callWithArguments:@[api,@(mixed!=0)]] toBool]&&!js.exception;
        });
        assert(ok&&f.privateReads==0&&f.publicReads==5);
        JSValue *after=[[previous evaluateScript:@"(function(a){return a.ui.snapshot().code;})"] callWithArguments:@[escaped]];
        assert([after.toString isEqual:@"cancelled"]&&!previous.exception);
    }
    for(bool mixed:{false,true}){
        Fixture f(mixed);R::DeclaredFields fields;fields.token=f.buttonToken;fields.visible=U::Proof::Verified;
        fields.label={true,"Tiếng Việt Public"};fields.value={true,""};fields.identifier={true,"public-button"};
        assert(R::withReadAPI(f.registry,f.context.owner,f.endpoint,f.stop(),f.clock(),150,[&](JSContext *js,JSValue *api){
            JSValue *probe=[js evaluateScript:@"(function(a,m){"
                "var q=a.ui.find({role:'button',text:'PUBLIC',match:'contains'}),"
                "p=a.observe.element({identifier:'public-button',match:'exact'}),"
                "g=a.observe.elementGone({text:'missing',match:'exact'}),"
                "bad=a.ui.find({role:'button',index:2.5});"
                "return q.ok&&q.value.state==='present'&&q.value.complete===!m&&"
                "(m?!q.value.candidate:q.value.candidate.role==='button')&&"
                "p.ok&&p.value.satisfied&&g.ok&&g.value.satisfied===!m&&"
                "bad.code==='invalid_argument'&&!JSON.stringify(q).match(/Public|public-button|CANARY|token/);})"];
            return [[probe callWithArguments:@[api,@(mixed)]] toBool]&&!js.exception;
        },{fields})&&f.publicReads==3&&f.privateReads==0);
    }
    {Fixture f;bool called=false;auto wrong=f.context.owner;wrong.generation++;
        assert(!R::withReadAPI(f.registry,wrong,f.endpoint,f.stop(),f.clock(),150,[&](JSContext *,JSValue *){called=true;return true;})&&!called);
        assert(!R::withReadAPI(f.registry,f.context.owner,f.endpoint,f.stop(),f.clock(),150,[&](JSContext *js,JSValue *api){
            f.consenting=false;
            auto r=[[js evaluateScript:@"(function(a){return a.ui.snapshot().code;})"] callWithArguments:@[api]];
            assert([r.toString isEqual:@"permission_denied"]);
            return true;
        })&&f.publicReads==0);
    }
    std::puts("Own-app JavaScriptCore scoped facade: actual dispatch, partial/complete semantics, no cross-app API, revocation and escaped closures PASS.");
}return 0;}
