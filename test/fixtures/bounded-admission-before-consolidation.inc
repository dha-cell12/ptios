// Complete admission owners from d9dc19b3; no policy/field changes.
namespace PriorBoundedAdmission {
class TLinkImageComputeGate {
    std::atomic<unsigned> active_{0};
public:
    bool enter() {
        unsigned active = active_.load(std::memory_order_relaxed);
        while (active < 2) if (active_.compare_exchange_weak(active, active + 1, std::memory_order_acquire)) return true;
        return false;
    }
    void leave() { active_.fetch_sub(1, std::memory_order_release); }
};
class TLinkOCRAdmission {
    std::atomic<unsigned> &active_;
    bool admitted_ = false;
public:
    explicit TLinkOCRAdmission(std::atomic<unsigned> &active) : active_(active) {
        unsigned count = active.load();
        while (count < 2) if (active.compare_exchange_weak(count,count+1)) { admitted_ = true; break; }
    }
    ~TLinkOCRAdmission() { if (admitted_) active_.fetch_sub(1); }
    explicit operator bool() const { return admitted_; }
    TLinkOCRAdmission(const TLinkOCRAdmission &) = delete;
    TLinkOCRAdmission &operator=(const TLinkOCRAdmission &) = delete;
};
class TLinkEventPollLease {
    std::atomic<int> &active_;
    std::atomic<bool> ended_{false}, cancelled_{false};
    bool admitted_ = false;
public:
    explicit TLinkEventPollLease(std::atomic<int> &active, int limit = 8) : active_(active) {
        int count = active.load();
        while (count < limit) if (active.compare_exchange_weak(count, count + 1)) { admitted_ = true; break; }
    }
    ~TLinkEventPollLease() { cancel(); }
    bool admitted() const { return admitted_; }
    bool cancelled() const { return cancelled_.load(); }
    bool finish() {
        if (ended_.exchange(true)) return false;
        if (admitted_) active_.fetch_sub(1);
        return true;
    }
    void cancel() { cancelled_.store(true); finish(); }
    TLinkEventPollLease(const TLinkEventPollLease &) = delete;
    TLinkEventPollLease &operator=(const TLinkEventPollLease &) = delete;
};
class TLinkLicenseAuthorityAdmission {
    std::atomic<unsigned> active_{0};
public:
    bool acquire() {
        unsigned value = active_.load();
        while (value < 8) if (active_.compare_exchange_weak(value, value + 1)) return true;
        return false;
    }
    void release() { active_.fetch_sub(1); }
    unsigned active() const { return active_.load(); }
};
}
