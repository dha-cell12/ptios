#include "../shared/TLinkDiagnosticLogStream.h"
#include "diagnostic-log-stream-fixture-counter.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>
using namespace TLinkDiagnosticLogStreamCore;
static std::atomic<unsigned> live{0};
struct Payload {unsigned value;explicit Payload(unsigned n):value(n){++live;}~Payload(){--live;}};
using Value=std::shared_ptr<Payload>;
using Core=Queue<Value>;
static bool offer(Core &q,unsigned n,size_t bytes=32){Core::Reservation slot(q);if(!slot)return false;auto p=std::make_shared<Payload>(n);return slot.commit(p,bytes);}
static void fixtureCounterCases(){
    auto parse=[](const std::u16string &text,uint64_t &out){
        return TLinkDiagnosticStreamFixture::parseCounter(text.size(),[&](size_t i){return text[i];},out);
    };
    uint64_t out=17;
    assert(parse(u"0",out)&&out==0);
    assert(parse(u"9",out)&&out==9);
    assert(parse(u"9223372036854775808",out)&&out==UINT64_C(9223372036854775808));
    assert(parse(u"18446744073709551615",out)&&out==UINT64_MAX);
    for(const auto *invalid:{u"",u"00",u"01",u"-1",u"+1",u" 1",u"1 ",u"1.0",u"1e2",u"18446744073709551616",u"100000000000000000000",u"\uFF11\uFF12"}){
        out=17;assert(!parse(invalid,out)&&out==17);
    }
    out=17;assert(!parse(std::u16string{u'1',u'\0',u'2'},out)&&out==17);
}
int main(){
    fixtureCounterCases();
    Options options;assert(options.valid());
    for(unsigned n=0;n<14;++n){Options bad;
        if(n==0)bad.pendingRows=0;if(n==1)bad.pendingRows=65;if(n==2)bad.pendingBytes=32767;if(n==3)bad.pendingBytes=131073;
        if(n==4)bad.batchRows=0;if(n==5)bad.batchRows=17;if(n==6)bad.batchBytes=16383;if(n==7)bad.batchBytes=32769;
        if(n==8)bad.totalBytes=32767;if(n==9)bad.totalBytes=1048577;if(n==10)bad.flushMs=49;if(n==11)bad.flushMs=1001;
        if(n==12)bad.durationMs=99;if(n==13)bad.durationMs=60001;assert(!bad.valid());
    }
    {Core q(options);for(unsigned n=0;n<32;++n)assert(offer(q,n));assert(!offer(q,32));
        auto s=q.stats();assert(s.queuedRows==32&&s.queuedBytes==1024&&s.dropped==1&&!s.reservedRows);
        assert(q.requestWork()&&!q.requestWork());
        {Core::Batch b;assert(q.take(b)&&b.count==8);for(unsigned n=0;n<8;++n)assert(b.rows[n].value->value==n);
            assert(q.admitDelivery(1024)&&!q.admitDelivery(1024));Core::Batch second;assert(!q.take(second));
            q.stop(Reason::Cancelled);assert(!q.claimTerminal()&&b.rows[0].value->value==0);
            q.acknowledge();assert(q.claimTerminal()&&!q.claimTerminal());q.finish();assert(!q.requestWork()&&!offer(q,99));
        }assert(!q.stats().queuedRows&&!q.stats().inflightRows&&!q.stats().reservedRows);
    }assert(!live);
    // Fixed reservation accounting unwinds without allocating a queue node.
    {Core q(options);try{Core::Reservation r(q);assert(r&&q.stats().reservedBytes==RowBytes);throw 1;}catch(int){}
        assert(!q.stats().reservedRows&&!q.stats().reservedBytes);Core::Reservation r(q);assert(r);q.stop(Reason::OwnerClosed);
        auto p=std::make_shared<Payload>(7);assert(!r.commit(p,32)&&p);assert(!q.stats().reservedRows);
    }assert(!live);
    // Payload destruction can reenter; stop must not release it under the lock.
    {Core q(options);bool destroyed=false;Core::Reservation r(q);assert(r);
        Value p(new Payload(4),[&](Payload *v){assert(q.stats().reason==Reason::Cancelled);q.stop(Reason::Failed);destroyed=true;delete v;});
        assert(r.commit(p,32)&&!p);q.stop(Reason::Cancelled);assert(destroyed&&q.stats().reason==Reason::Cancelled);
    }assert(!live);
    {Options small=options;small.totalBytes=32768;Core q(small);
        assert(offer(q,0));{Core::Batch b;assert(q.take(b)&&q.admitDelivery(16000));q.acknowledge();}
        assert(offer(q,1));{Core::Batch b;assert(q.take(b)&&!q.admitDelivery(16000));q.stop(Reason::OutputLimit);q.acknowledge();}
        assert(q.claimTerminal()&&!q.claimTerminal()&&q.stats().admittedBytes==16000);q.finish();
    }assert(!live);
    {Options small=options;small.pendingBytes=32768;Core q(small);
        for(unsigned n=0;n<4;++n)assert(offer(q,n,RowBytes));assert(!offer(q,5,RowBytes));
        Core::Batch b;assert(q.take(b)&&b.count==1&&b.bytes<=small.batchBytes);
        q.stop(Reason::Cancelled);assert(!q.admitDelivery(1000));q.acknowledge();
    }assert(!live);
    for(unsigned n=0;n<100000;++n){Core q(options);
        for(unsigned i=0;i<n%9;++i)assert(offer(q,i));
        {Core::Reservation r(q);assert(r);}assert(!q.stats().reservedRows);
        {Core::Batch b;if(q.take(b)){assert(b.count<=8);if(n%2){q.stop(Reason::Cancelled);assert(!q.admitDelivery(2048));}
                else assert(q.admitDelivery(2048));q.acknowledge();}}
        q.stop(Reason::Deadline);assert(q.claimTerminal()&&!q.claimTerminal());q.finish();assert(!q.completeWork());
    }assert(!live);
    {Options many=options;many.totalBytes=1048576;Core q(many);std::vector<std::thread> workers;
        for(unsigned t=0;t<6;++t)workers.emplace_back([&,t]{for(unsigned n=0;n<10000;++n){offer(q,t*10000+n);
            auto s=q.stats();assert(s.queuedRows+s.reservedRows<=many.pendingRows&&s.queuedBytes+s.reservedBytes<=many.pendingBytes);}});
        for(unsigned t=0;t<2;++t)workers.emplace_back([&]{for(unsigned n=0;n<10000;++n){Core::Batch b;if(q.take(b)){
            if(!q.admitDelivery(1024)&&q.stats().reason==Reason::None)q.stop(Reason::OutputLimit);q.acknowledge();}}});
        for(auto &worker:workers)worker.join();q.stop(Reason::Cancelled);
        assert(!q.stats().reservedRows&&!q.stats().reservedBytes&&!q.stats().queuedRows&&!q.stats().inflightRows);
        std::atomic<unsigned> ends{0};std::thread a([&]{for(unsigned n=0;n<1000;++n)if(q.claimTerminal())++ends;});
        std::thread b([&]{for(unsigned n=0;n<1000;++n)if(q.claimTerminal())++ends;});a.join();b.join();assert(ends==1);q.finish();
    }assert(!live);
    {Admission a,b,c;assert(a&&b&&!c&&active()==2);a.release();a.release();assert(active()==1);}assert(!active());
    uint64_t count=UINT64_MAX-1;add(count,5);assert(count==UINT64_MAX);
    puts("L2b portable passed: fixed bounded queue/byte reservations, drop-new, FIFO batches, one drain ticket and terminal claim, stop before/after delivery admission, 100k cancellation/expiry lifecycles, provider unwind/reentrant destruction, cumulative output cap and 80k concurrent producer/consumer operations; zero final payloads/admissions.");
}
