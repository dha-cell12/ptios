#include "../shared/TLinkLicenseRetry.h"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <limits>

int main(){
    using TLinkLicenseRetry::Window;
    using TLinkLicenseRetry::Deadline;
    const auto maximum=std::numeric_limits<std::uint64_t>::max();
    assert(TLinkLicenseRetry::FailureCount(std::numeric_limits<std::int64_t>::max())==16);
    assert(TLinkLicenseRetry::FailureCount(std::numeric_limits<std::int64_t>::min())==std::numeric_limits<std::int64_t>::min()+1);
    for(std::int64_t prior=-100;prior<1000;++prior){
        assert(TLinkLicenseRetry::FailureCount(prior)==(prior+1>16?16:prior+1));
    }
    assert(Deadline(maximum,0)==maximum&&Deadline(maximum,1)==maximum);
    assert(Deadline(maximum-1,1)==maximum&&Deadline(maximum-1,2)==maximum);
    std::uint32_t random=97;
    for(unsigned n=0;n<100000;++n){
        random=random*1664525U+1013904223U;
        const std::uint64_t delay=1+random%21600001,mono=1000+(random>>2),wall=100000000+random;
        Window window;window.start(Deadline(wall,delay),mono,delay);
        // Both forward and backward wall changes cannot shorten/renew a local
        // failure's delay, including after the deadline has already expired.
        assert(!window.allows(wall+delay,0,mono));
        assert(!window.allows(wall+delay,maximum,mono+delay-1));
        assert(window.allows(wall+delay,0,mono+delay));
        assert(window.allows(wall+delay,0,mono+delay+1));
        Window imported;
        assert(!imported.allows(wall+delay,wall,mono));
        assert(!imported.allows(wall+delay,maximum,mono+delay-1));
        assert(imported.allows(wall+delay,0,mono+delay));
        assert(imported.allows(wall+delay,0,mono+delay+1));
        // Any fresh changed epoch discards the old anchor; a missing/zero file
        // clears it. Recreated objects always import the persisted wall delay.
        assert(!imported.allows(wall+delay+1,wall,mono+delay+2));
        assert(imported.allows(0,0,0));
        assert(!imported.allows(wall+delay,wall,mono));
        Window restart;assert(restart.allows(wall,wall+1,mono));
        assert(restart.allows(wall,0,mono+1));
        const std::uint64_t near=maximum-(random%1000);
        const std::uint64_t increment=(random>>3)%2000;
        const std::uint64_t expected=increment>maximum-near?maximum:near+increment;
        assert(Deadline(near,increment)==expected);
    }
    Window invalid;invalid.start(200,10,100);
    assert(!invalid.allows(200,100,Window::Invalid));
    assert(invalid.allows(200,200,Window::Invalid));
    invalid.start(200,100,100);assert(!invalid.allows(200,0,99));
    assert(invalid.allows(200,200,99));
    Window edge;edge.start(maximum,maximum-2,1);
    assert(!edge.allows(maximum,maximum,maximum-2));
    assert(edge.allows(maximum,0,maximum-1));
    assert(edge.allows(maximum,maximum,Window::Invalid));
    Window zero;zero.start(100,0,0);assert(zero.allows(100,0,0));
    puts("License retry core passed: 100k local/import/restart wall-jump lifecycles, changed/zero identities, non-renewing expiry, invalid/regressed clocks, saturating UINT64 deadlines and checked signed failure counts.");
}
