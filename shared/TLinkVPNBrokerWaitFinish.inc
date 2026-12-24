    auto completion = std::make_shared<TLinkVPNBrokerCompletion>();
    TLinkVPNBrokerCompletionScope scope{completion};
    if (!completion->valid() || !budget.remaining(TLinkHelperIO::nowMs())) return expired;
    if (!ticket->start()) return @{@"ok": @0, @"code": @"vpn_broker_busy"};
    {
        TLinkVPNBrokerStarterScope starter{ticket};
        operation(^(NSDictionary *value) {
            (void)ticket->complete();
            completion->complete(value);
        });
    }
    for (;;) {
        const int remaining = budget.remaining(TLinkHelperIO::nowMs());
        if (!remaining) return expired;
        // Short slices recheck the continuous clock after device sleep.
        if (completion->wait(std::min(remaining, 250))) break;
    }
    NSDictionary *result = completion->finishChecked([&budget] {
        return budget.remaining(TLinkHelperIO::nowMs()) > 0;
    });
    return result ?: expired;
