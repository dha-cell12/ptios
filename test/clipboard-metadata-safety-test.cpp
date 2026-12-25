#include "../shared/TLinkClipboardMetadata.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <thread>
#include <vector>
namespace C=TLinkClipboardMetadata;
static C::Raw observed(){C::Raw raw;raw.availability=C::State::Available;raw.observed=raw.generationKnown=raw.typesKnown=true;
    raw.generationBefore=raw.generationAfter=5;raw.itemsBefore=raw.itemsAfter=1;raw.typeCount=1;raw.kinds=C::Text;return raw;}
static void redacted(const C::Snapshot &s){assert(!s.metadataKnown&&!s.kindsKnown&&!s.generation&&!s.items&&!s.kinds);}
static void cases(){
    size_t count=0;const auto entries=C::types(count);for(size_t i=0;i<count;++i)assert(C::classify(entries[i].identifier)==entries[i].kind);
    assert(C::classify("com.private.app.secret-format")==C::Other&&C::classify(std::string(C::MaxTypeLength+1,'x'))==C::Other);
    const auto labels=C::labels(count);assert(count==8);uint32_t mask=0;for(size_t i=0;i<count;++i){assert(labels[i].bit&&!(mask&labels[i].bit));mask|=labels[i].bit;}assert(mask==C::AllKinds);
    for(unsigned fault=0;fault<15;++fault){auto raw=observed();switch(fault){
        case 0:raw.availability=C::State::Unsupported;break;case 1:raw.availability=C::State::Unavailable;break;case 2:raw.availability=C::State::Denied;break;
        case 3:raw.observed=false;break;case 4:raw.generationKnown=false;break;case 5:raw.generationBefore=-1;break;case 6:raw.generationAfter=-1;break;
        case 7:raw.itemsBefore=-1;break;case 8:raw.itemsAfter=C::MaxItems+1;break;case 9:raw.typesKnown=false;break;case 10:raw.typeCount=C::MaxTypes+1;break;
        case 11:raw.kinds=256;break;case 12:raw.typeCount=0;break;case 13:raw.kinds=0;break;case 14:raw.availability=C::State::Inconsistent;break;}
        redacted(C::normalize(raw));
    }
    for(unsigned fault=0;fault<4;++fault){auto raw=observed();if(fault==0)raw.generationAfter++;if(fault==1)raw.generationAfter=0;
        if(fault==2)raw.itemsAfter=2;if(fault==3)raw.itemsBefore=raw.itemsAfter=0;
        auto result=C::normalize(raw);assert(result.availability==C::State::Inconsistent);redacted(result);}
    {auto raw=observed();raw.itemsBefore=raw.itemsAfter=0;raw.typeCount=raw.kinds=0;auto s=C::normalize(raw);assert(s.metadataKnown&&s.kindsKnown&&!s.items&&!s.kinds);}
    {auto raw=observed();raw.typeCount=raw.kinds=0;auto s=C::normalize(raw);assert(s.metadataKnown&&!s.kindsKnown&&s.items==1);}
    {auto raw=observed();raw.generationBefore=raw.generationAfter=std::numeric_limits<int64_t>::max();auto s=C::normalize(raw);assert(s.metadataKnown&&s.generation==uint64_t(INT64_MAX));}
    {auto raw=observed();raw.typeCount=C::MaxTypes;raw.itemsBefore=raw.itemsAfter=C::MaxItems;raw.kinds=C::AllKinds;auto s=C::normalize(raw);assert(s.metadataKnown&&s.kinds==C::AllKinds&&s.items==uint64_t(C::MaxItems));}
    {auto raw=observed();raw.kinds=C::Text|C::Image;auto s=C::normalize(raw);assert(s.availability==C::State::Unavailable);redacted(s);}
    {C::Admission a,b,c;C::BindingAdmission x,y,z;assert(a&&b&&!c&&C::pending()==2&&x&&y&&!z&&C::bindingPending()==2);}assert(!C::pending()&&!C::bindingPending());
    try{C::Admission a;C::BindingAdmission b;assert(a&&b);throw 1;}catch(int){}assert(!C::pending()&&!C::bindingPending());
}
static void cycle(uint64_t n){auto raw=observed();raw.generationBefore=raw.generationAfter=int64_t(n);auto s=C::normalize(raw);
    assert(s.metadataKnown&&s.generation==n&&s.kinds==C::Text&&s.items==1);
    raw.availability=C::State::Denied;redacted(C::normalize(raw));}
int main(){cases();for(uint64_t n=0;n<100000;++n){C::Admission a;C::BindingAdmission b;assert(a&&b);cycle(n);}assert(!C::pending()&&!C::bindingPending());
    std::vector<std::thread> workers;for(unsigned n=0;n<8;++n)workers.emplace_back([n]{for(unsigned i=0;i<10000;++i){C::Admission a;C::BindingAdmission b;cycle(uint64_t(n)*10000+i);}});
    for(auto &worker:workers)worker.join();assert(!C::pending()&&!C::bindingPending());
    puts("C1a core passed: 100k metadata/redaction/admission lifecycles, 80k independent concurrent snapshots, empty/mixed/custom type categories, strict counts/caps, generation/reset/item drift, unknown/denied redaction and unwind. No clipboard content/device actions.");
}
