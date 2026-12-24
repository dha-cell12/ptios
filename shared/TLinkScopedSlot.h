#ifndef TLINK_SCOPED_SLOT_H
#define TLINK_SCOPED_SLOT_H
#include <utility>

// Each caller retains its existing external inline TLS getter. Save an owning
// copy of the parent, then install the incoming value. Move restoration must
// publish the parent before the replaced value's deleter can reenter the slot.
template<class Value,Value &(*Current)()>
class TLinkScopedSlot {
    Value previous_;
public:
    explicit TLinkScopedSlot(Value value):previous_(Current()){Current()=std::move(value);}
    ~TLinkScopedSlot(){Current()=std::move(previous_);}
    TLinkScopedSlot(const TLinkScopedSlot &)=delete;
    TLinkScopedSlot &operator=(const TLinkScopedSlot &)=delete;
};
#endif
