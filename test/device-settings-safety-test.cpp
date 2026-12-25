#include "../shared/TLinkDeviceSettings.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>
int main(){
    using TLinkDeviceSettings::State;
    for(unsigned i=0;i<=100000;++i){const double n=double(i)/100000;
        assert(TLinkDeviceSettings::level(n));
        assert(TLinkDeviceSettings::brightness(State::Available,n,n)==State::Available);
        assert(TLinkDeviceSettings::brightness(State::Unsupported,n,n)==State::Unsupported);
        if(i<100000)assert(TLinkDeviceSettings::brightness(State::Available,n,n+0.00001)==State::Inconsistent);
    }
    const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
    for(double n:{nan,inf,-inf,-0.00001,1.00001,1e308}){
        assert(!TLinkDeviceSettings::level(n));
        assert(TLinkDeviceSettings::brightness(State::Available,n,0)==State::Unavailable);
        assert(TLinkDeviceSettings::brightness(State::Available,0,n)==State::Unavailable);
    }
    assert(TLinkDeviceSettings::brightness(State::Available,0,0.0000005)==State::Available);
    assert(TLinkDeviceSettings::brightness(State::Unavailable,0,0)==State::Unavailable);
    for(bool a:{false,true})for(bool b:{false,true}){
        assert(TLinkDeviceSettings::power(State::Available,a,b)==(a==b?State::Available:State::Inconsistent));
        assert(TLinkDeviceSettings::power(State::Unsupported,a,b)==State::Unsupported);
    }
    {TLinkDeviceSettings::Admission a,b,c,d,e;assert(a&&b&&c&&d&&!e);}
    try{TLinkDeviceSettings::Admission a;throw std::runtime_error("provider");}catch(...){}assert(!TLinkDeviceSettings::pending());
    std::vector<std::thread> workers;
    for(unsigned i=0;i<8;++i)workers.emplace_back([]{for(unsigned j=0;j<10000;++j){TLinkDeviceSettings::Admission a;assert(TLinkDeviceSettings::pending()<=4);}});
    for(auto &worker:workers)worker.join();assert(!TLinkDeviceSettings::pending());
    puts("S2a portable passed: 100k normalized brightness boundary/stability cases, NaN/Inf/invalid/unsupported, Low Power inconsistency, exception unwind and 80k concurrent admissions; zero final admissions. No settings written.");
}
