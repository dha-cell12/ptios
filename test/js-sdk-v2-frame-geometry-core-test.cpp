#include "../shared/jsruntime/TLinkJSFrameCore.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <thread>
#include <map>

namespace F=TLinkJSSDK::Frame;
namespace G=TLinkScreenGeometry;

namespace {
struct Fixture {
    F::Code authority=F::Code::OK,geometryAuthority=F::Code::OK,caller=F::Code::OK,nativeCode=F::Code::OK;
    uint64_t now=1000;
    unsigned captures=0,reads=0,releases=0,pixels=0;
    bool stopAfterRead=false,expireAfterRead=false,revokeAfterRead=false,throwOnRead=false;
    bool present=true;
    F::Format format=F::Format::BGRA;
    G::Snapshot snapshot;
    std::map<uint32_t,F::NativeValue> live;
    Fixture(){
        snapshot.captured=true;snapshot.pixels={120,80};snapshot.generation=9;snapshot.observedMs=998;
        snapshot.sample.valid=true;snapshot.contextStable=true;
        snapshot.sample.ui={40,20};snapshot.sample.fixed={20,40};snapshot.sample.nativePixels={100,80};
        snapshot.sample.scale=3;snapshot.sample.nativeScale=2.5;
    }
    F::Stop stop(){return [&]{return caller;};}
    F::Clock clock(){return [&]{return now;};}
    std::shared_ptr<F::Driver> driver(){
        auto d=std::make_shared<F::Driver>();
        d->platform=format==F::Format::BGRA?F::Platform::Rootfull:F::Platform::TrollStore;
        d->authorize=[&]{return authority;};d->authorizeDescribe=[&]{return geometryAuthority;};
        d->capture=[&](uint32_t ttl,F::NativeValue &out,const F::Stop &s){
            assert(ttl>0&&s()==F::Code::OK);
            out={++captures,120,80,format};live[out.id]=out;return F::Code::OK;
        };
        d->release=[&](uint32_t id){++releases;return int(live.erase(id));};
        d->authorizePick=[&]{++pixels;return F::Code::OK;};
        d->pick=[&](const F::NativeValue &,const std::vector<F::Point> &,std::vector<F::Color> &,const F::Stop &){
            ++pixels;return F::Code::BackendUnavailable;
        };
        d->validatePick=[&](const F::NativeValue &,const F::Stop &){++pixels;return F::Code::BackendUnavailable;};
        d->describeGeometry=[&](const F::NativeValue &expected,G::Snapshot &out,const F::Stop &s){
            ++reads;auto code=s();if(code!=F::Code::OK)return code;
            if(geometryAuthority!=F::Code::OK)return geometryAuthority;
            if(throwOnRead)throw 1;
            if(nativeCode!=F::Code::OK)return nativeCode;
            const auto it=live.find(expected.id);
            if(!present||it==live.end())return F::Code::Expired;
            if(it->second.width!=expected.width||it->second.height!=expected.height||it->second.format!=expected.format)
                return F::Code::ContextChanged;
            const auto pending=snapshot;
            if(stopAfterRead)caller=F::Code::Cancelled;
            if(expireAfterRead)now+=1000;
            if(revokeAfterRead)geometryAuthority=F::Code::LicenseRequired;
            code=s();if(code!=F::Code::OK)return code;
            if(geometryAuthority!=F::Code::OK)return geometryAuthority;
            if(!present||live.count(expected.id)==0)return F::Code::Expired;
            out=pending;return F::Code::OK;
        };
        return d;
    }
};
void validation(){
    Fixture f;
    const F::NativeValue frame{1,120,80,F::Format::BGRA};
    assert(F::validFrameGeometry(frame,f.snapshot,1000));
    auto bad=f.snapshot;
    bad.generation=0;assert(!F::validFrameGeometry(frame,bad,1000));
    bad.generation=F::MaxToken+1;assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.observedMs=1001;assert(!F::validFrameGeometry(frame,bad,1000));
    assert(!F::validFrameGeometry(frame,f.snapshot,F::MaxToken+1));
    bad=f.snapshot;bad.captured=false;assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.pixels.width++;assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.uiMappingVerified=true;assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.captureOrientation=G::Orientation::Portrait;assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.sample.interfaceOrientation=G::Orientation::Portrait;assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.sample.ui.width=std::numeric_limits<double>::quiet_NaN();assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.sample.fixed.height=0;assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.sample.nativePixels.width=100.5;assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.sample.scale=0;assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.sample.nativeScale=std::numeric_limits<double>::infinity();assert(!F::validFrameGeometry(frame,bad,1000));
    bad=f.snapshot;bad.sample.valid=false;bad.contextStable=false;assert(!F::validFrameGeometry(frame,bad,1000));
    bad.sample={};assert(F::validFrameGeometry(frame,bad,1000)); // actual missing sample, still capture metadata
    bad.contextStable=true;assert(!F::validFrameGeometry(frame,bad,1000));
    bad.contextStable=false;bad.sample.scale=std::numeric_limits<double>::quiet_NaN();
    assert(!F::validFrameGeometry(frame,bad,1000));
    auto failed=frame;failed.format=F::Format::Unknown;assert(!F::validFrameGeometry(failed,f.snapshot,1000));
    failed=frame;failed.id=0;assert(!F::validFrameGeometry(failed,f.snapshot,1000));
}
void calls(){
    for(const auto format:{F::Format::BGRA,F::Format::RGBA}){
        Fixture f;f.format=format;auto d=f.driver();
        F::Endpoint endpoint;endpoint.platform=d->platform;endpoint.authorize=d->authorize;
        endpoint.authorizeDescribe=d->authorizeDescribe;endpoint.makeRun=[d](const std::string &){return d;};
        F::installEndpoint(std::move(endpoint));const std::string platform=format==F::Format::BGRA?"rootfull":"trollstore";
        assert(F::availability(platform,"native",TLinkJSSDK::Operation::FrameGeometry)==F::Code::OK);
        assert(F::availability(platform,"helper",TLinkJSSDK::Operation::FrameGeometry)==F::Code::Unsupported);
        f.geometryAuthority=F::Code::LicenseRequired;
        assert(F::availability(platform,"native",TLinkJSSDK::Operation::FrameGeometry)==F::Code::LicenseRequired);
        f.geometryAuthority=F::Code::OK;F::Run run(d);
        const auto a=run.capture(1000,f.stop(),f.clock());assert(a.code==F::Code::OK&&f.captures==1);
        const auto first=run.geometry(a.token,f.stop(),f.clock());
        assert(first.code==F::Code::OK&&first.frame.format==format&&first.frame.width==120&&first.snapshot.generation==9);
        assert(run.admitGeometryPublication(a.token,first,f.stop(),f.clock())==F::Code::OK);
        assert(f.reads==2&&f.captures==1&&!f.releases&&!f.pixels);
        auto wrong=first;wrong.frame.id++;
        assert(run.admitGeometryPublication(a.token,wrong,f.stop(),f.clock())==F::Code::ContextChanged);
        wrong=first;wrong.frame.format=format==F::Format::BGRA?F::Format::RGBA:F::Format::BGRA;
        assert(run.admitGeometryPublication(a.token,wrong,f.stop(),f.clock())==F::Code::ContextChanged);
        const auto saved=f.snapshot;
        for(unsigned i=0;i<6;++i){
            f.snapshot=saved;
            switch(i){
                case 0:f.snapshot.generation++;break;
                case 1:f.snapshot.observedMs++;break;
                case 2:f.snapshot.contextStable=false;break;
                case 3:f.snapshot.sample.ui.width++;break;
                case 4:f.snapshot.sample.fixed.height++;break;
                case 5:f.snapshot.sample.nativeScale=3;break;
            }
            assert(run.admitGeometryPublication(a.token,first,f.stop(),f.clock())==F::Code::ContextChanged);
        }
        f.snapshot=saved;f.snapshot.sample={};f.snapshot.contextStable=false;
        const auto absent=run.geometry(a.token,f.stop(),f.clock());
        assert(absent.code==F::Code::OK&&!absent.snapshot.sample.valid&&absent.snapshot.generation==9);
        assert(run.admitGeometryPublication(a.token,first,f.stop(),f.clock())==F::Code::ContextChanged);
        assert(run.admitGeometryPublication(a.token,absent,f.stop(),f.clock())==F::Code::OK);
        f.snapshot.generation=0;
        const auto malformed=run.geometry(a.token,f.stop(),f.clock());
        assert(malformed.code==F::Code::BackendUnavailable&&!malformed.frame.id&&!malformed.snapshot.captured);
        f.snapshot=saved;
        const unsigned before=f.reads;
        f.authority=F::Code::LicenseRequired;
        assert(run.geometry(a.token,f.stop(),f.clock()).code==F::Code::LicenseRequired&&f.reads==before);
        f.authority=F::Code::OK;f.geometryAuthority=F::Code::PermissionDenied;
        assert(run.geometry(a.token,f.stop(),f.clock()).code==F::Code::PermissionDenied&&f.reads==before);
        f.geometryAuthority=F::Code::OK;f.caller=F::Code::Cancelled;
        assert(run.geometry(a.token,f.stop(),f.clock()).code==F::Code::Cancelled&&f.reads==before);
        f.caller=F::Code::OK;
        F::GeometryResult threadResult;
        std::thread otherThread([&]{threadResult=run.geometry(a.token,f.stop(),f.clock());});otherThread.join();
        assert(threadResult.code==F::Code::OwnerMismatch&&f.reads==before);
        F::Run other(d);
        assert(other.geometry(a.token,f.stop(),f.clock()).code==F::Code::OwnerMismatch&&f.reads==before);
        f.present=false;assert(run.admitGeometryPublication(a.token,first,f.stop(),f.clock())==F::Code::Expired);
        f.present=true;f.nativeCode=F::Code::ContextChanged;
        assert(run.admitGeometryPublication(a.token,first,f.stop(),f.clock())==F::Code::ContextChanged);
        f.nativeCode=F::Code::OK;f.throwOnRead=true;
        assert(run.geometry(a.token,f.stop(),f.clock()).code==F::Code::BackendUnavailable);f.throwOnRead=false;
        f.stopAfterRead=true;assert(run.admitGeometryPublication(a.token,first,f.stop(),f.clock())==F::Code::Cancelled);
        f.stopAfterRead=false;f.caller=F::Code::OK;
        f.revokeAfterRead=true;assert(run.admitGeometryPublication(a.token,first,f.stop(),f.clock())==F::Code::LicenseRequired);
        f.revokeAfterRead=false;f.geometryAuthority=F::Code::OK;
        f.expireAfterRead=true;assert(run.admitGeometryPublication(a.token,first,f.stop(),f.clock())==F::Code::Expired);
        f.expireAfterRead=false;f.now=1000;
        assert(run.geometry(a.token,f.stop(),f.clock()).code==F::Code::OK);
        f.now=2000;
        assert(run.geometry(a.token,f.stop(),f.clock()).code==F::Code::Expired&&!f.releases&&f.captures==1&&!f.pixels);
        assert(run.close(a.token).code==F::Code::OK&&f.releases==1&&f.live.empty());
        assert(run.geometry(a.token,f.stop(),f.clock()).code==F::Code::Expired);
    }
    Fixture f;auto d=f.driver();d->describeGeometry={};
    F::Run missing(d);const auto a=missing.capture(1000,f.stop(),f.clock());
    assert(missing.geometry(a.token,f.stop(),f.clock()).code==F::Code::Unsupported&&!f.reads&&!f.pixels);
}
}
int main(){
    validation();calls();
    puts("SDK v2 frame geometry PASS: immutable exact native metadata, unavailable sample, strict finite/generation, owned TTL/authority, final store join, no pixels or capture.");
}
