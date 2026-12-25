#ifndef TLINK_DIAGNOSTIC_LOG_STREAM_H
#define TLINK_DIAGNOSTIC_LOG_STREAM_H
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <type_traits>
#include <utility>
namespace TLinkDiagnosticLogStreamCore {
constexpr size_t RowBytes=8192,EnvelopeBytes=2048,QueueRows=64,BatchRows=16;
struct Options {
    size_t pendingRows=32,pendingBytes=65536,batchRows=8,batchBytes=16384,totalBytes=262144;
    uint64_t flushMs=100,durationMs=10000;
    bool valid()const{return pendingRows>=1&&pendingRows<=QueueRows&&pendingBytes>=32768&&pendingBytes<=131072&&
        batchRows>=1&&batchRows<=BatchRows&&batchBytes>=16384&&batchBytes<=32768&&totalBytes>=32768&&totalBytes<=1048576&&
        flushMs>=50&&flushMs<=1000&&durationMs>=100&&durationMs<=60000;}
};
enum class Reason {None,Cancelled,Deadline,OwnerClosed,SourceCleared,ParentCancelled,ParentOutput,OutputLimit,CallbackFailed,Failed};
inline const char *name(Reason r){switch(r){
    case Reason::Cancelled:return "cancelled";case Reason::Deadline:return "deadline";case Reason::OwnerClosed:return "owner_closed";
    case Reason::SourceCleared:return "source_cleared";case Reason::ParentCancelled:return "parent_cancelled";case Reason::ParentOutput:return "parent_output_limit";
    case Reason::OutputLimit:return "output_limit";case Reason::CallbackFailed:return "callback_failed";case Reason::Failed:return "failed";default:return "open";}}
inline void add(uint64_t &v,uint64_t n=1){v=n>UINT64_MAX-v?UINT64_MAX:v+n;}
inline std::atomic<unsigned> &active(){static std::atomic<unsigned> value{0};return value;}
class Admission {
    bool held_=false;
public:
    Admission(){unsigned n=active().load();while(n<2)if(active().compare_exchange_weak(n,n+1)){held_=true;break;}}
    ~Admission(){release();}
    void release(){if(held_){held_=false;active().fetch_sub(1);}}
    explicit operator bool()const{return held_;}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
struct Stats {size_t queuedRows=0,queuedBytes=0,reservedRows=0,reservedBytes=0,inflightRows=0,inflightBytes=0;
    uint64_t accepted=0,dropped=0,admittedBatches=0,admittedBytes=0;Reason reason=Reason::None;bool scheduled=false,terminal=false,finished=false,deliveryAdmitted=false;};
template<class Value> class Queue {
    static_assert(std::is_nothrow_move_assignable<Value>::value,"payload handoff must not throw");
public:
    struct Item {Value value{};size_t bytes=0;};
    struct Batch {std::array<Item,BatchRows> rows{};size_t count=0,bytes=0;};
private:
    Options options_;mutable std::mutex mutex_;std::array<Item,QueueRows> slots_{};
    size_t head_=0;Stats stats_;
public:
    explicit Queue(const Options &options):options_(options){}
    ~Queue(){stop(Reason::OwnerClosed);}
    bool reserve(){std::lock_guard<std::mutex> lock(mutex_);
        if(stats_.reason!=Reason::None||stats_.finished)return false;
        if(!options_.valid()||stats_.queuedRows+stats_.reservedRows>=options_.pendingRows||
            stats_.queuedBytes+stats_.reservedBytes>options_.pendingBytes-RowBytes){add(stats_.dropped);return false;}
        ++stats_.reservedRows;stats_.reservedBytes+=RowBytes;return true;
    }
    void abandon(){std::lock_guard<std::mutex> lock(mutex_);if(stats_.reservedRows){--stats_.reservedRows;stats_.reservedBytes-=RowBytes;}}
    bool commit(Value &value,size_t bytes){std::lock_guard<std::mutex> lock(mutex_);
        if(!stats_.reservedRows)return false;
        --stats_.reservedRows;stats_.reservedBytes-=RowBytes;
        if(stats_.reason!=Reason::None||stats_.finished)return false;
        if(!bytes||bytes>RowBytes){add(stats_.dropped);return false;}
        const size_t slot=(head_+stats_.queuedRows)%QueueRows;
        slots_[slot].value=std::move(value);slots_[slot].bytes=bytes;
        ++stats_.queuedRows;stats_.queuedBytes+=bytes;add(stats_.accepted);return true;
    }
    class Reservation {
        Queue *queue_;bool held_;
    public:
        explicit Reservation(Queue &q):queue_(&q),held_(q.reserve()){}
        ~Reservation(){if(held_)queue_->abandon();}
        explicit operator bool()const{return held_;}
        bool commit(Value &value,size_t bytes){if(!held_)return false;held_=false;return queue_->commit(value,bytes);}
        Reservation(const Reservation &)=delete;Reservation &operator=(const Reservation &)=delete;
    };
    void stop(Reason reason){
        if(reason==Reason::None)return;
        // Release payloads after unlocking: ARC/custom destructors may reenter.
        std::array<Value,QueueRows> retired{};
        {std::lock_guard<std::mutex> lock(mutex_);if(stats_.reason!=Reason::None)return;stats_.reason=reason;
            for(size_t i=0;i<stats_.queuedRows;++i)retired[i]=std::move(slots_[(head_+i)%QueueRows].value);
            add(stats_.dropped,stats_.queuedRows);stats_.queuedRows=0;stats_.queuedBytes=0;head_=0;}
    }
    bool requestWork(){std::lock_guard<std::mutex> lock(mutex_);
        if(stats_.finished||stats_.terminal||stats_.scheduled)return false;
        stats_.scheduled=true;return true;
    }
    bool take(Batch &batch){std::lock_guard<std::mutex> lock(mutex_);
        if(stats_.reason!=Reason::None||stats_.finished||stats_.inflightRows||batch.count)return false;
        size_t bytes=EnvelopeBytes;
        while(stats_.queuedRows&&batch.count<options_.batchRows){const auto &front=slots_[head_];
            if(front.bytes>=options_.batchBytes-bytes)break;
            auto &row=batch.rows[batch.count++];row.value=std::move(slots_[head_].value);row.bytes=front.bytes;bytes+=row.bytes+1;
            stats_.queuedBytes-=row.bytes;--stats_.queuedRows;head_=(head_+1)%QueueRows;
        }
        batch.bytes=bytes;stats_.inflightRows=batch.count;stats_.inflightBytes=batch.count?bytes:0;stats_.deliveryAdmitted=false;return batch.count!=0;
    }
    bool admitDelivery(size_t encoded){std::lock_guard<std::mutex> lock(mutex_);
        if(stats_.reason!=Reason::None||!stats_.inflightRows||stats_.terminal||stats_.finished||stats_.deliveryAdmitted)return false;
        if(encoded>options_.batchBytes||encoded>options_.totalBytes-EnvelopeBytes||
            stats_.admittedBytes>options_.totalBytes-EnvelopeBytes-encoded)return false;
        stats_.deliveryAdmitted=true;add(stats_.admittedBatches);add(stats_.admittedBytes,encoded);return true;
    }
    void acknowledge(){std::lock_guard<std::mutex> lock(mutex_);stats_.inflightRows=0;stats_.inflightBytes=0;stats_.deliveryAdmitted=false;}
    bool completeWork(){std::lock_guard<std::mutex> lock(mutex_);stats_.scheduled=false;
        return !stats_.finished&&!stats_.terminal&&(stats_.queuedRows||stats_.reason!=Reason::None);
    }
    bool claimTerminal(){std::lock_guard<std::mutex> lock(mutex_);
        if(stats_.reason==Reason::None||stats_.terminal||stats_.finished||stats_.inflightRows)return false;
        stats_.terminal=true;return true;
    }
    void finish(){std::lock_guard<std::mutex> lock(mutex_);stats_.finished=true;stats_.scheduled=false;}
    Stats stats()const{std::lock_guard<std::mutex> lock(mutex_);return stats_;}
};
}
#endif
