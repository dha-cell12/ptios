#ifndef TLINK_DEVICE_SETTINGS_H
#define TLINK_DEVICE_SETTINGS_H
#include <atomic>
#include <cmath>
namespace TLinkDeviceSettings {
constexpr double BrightnessTolerance=0.000001;
enum class State {Available,Unsupported,Unavailable,Inconsistent};
inline const char *name(State s){switch(s){case State::Available:return "available";case State::Unsupported:return "unsupported";
    case State::Inconsistent:return "inconsistent";default:return "unavailable";}}
inline bool level(double n){return std::isfinite(n)&&n>=0&&n<=1;}
inline State brightness(State support,double before,double after){
    if(support!=State::Available)return support;
    if(!level(before)||!level(after))return State::Unavailable;
    return std::fabs(before-after)<=BrightnessTolerance?State::Available:State::Inconsistent;
}
inline State power(State support,bool before,bool after){return support!=State::Available?support:before==after?State::Available:State::Inconsistent;}
struct Raw {
    State brightnessSupport=State::Unsupported,powerSupport=State::Unsupported;
    double brightnessBefore=NAN,brightnessAfter=NAN;
    bool powerBefore=false,powerAfter=false;
};
inline std::atomic<unsigned> &pending(){static std::atomic<unsigned> n{0};return n;}
class Admission {
    bool held_=false;
public:
    Admission(){unsigned n=pending().load();while(n<4)if(pending().compare_exchange_weak(n,n+1)){held_=true;break;}}
    ~Admission(){if(held_)pending().fetch_sub(1);}
    explicit operator bool()const{return held_;}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
}
#endif
