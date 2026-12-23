#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace TLinkTouchProfile {
struct Point {double x=0,y=0;};
struct Frame {std::array<Point,3> points{};};
struct Plan {int task=0,duration=0,finger=0,count=1;bool zoom=false;std::vector<Frame> frames;};
inline bool valid(const Plan &p,double width,double height){
    if(!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0||p.duration<0||p.duration>60000||
       p.finger<0||p.count<1||p.count>3||p.finger+p.count>20||p.frames.empty()||p.frames.size()>512)return false;
    if(p.task!=62&&p.task!=63&&p.task!=64)return false;
    if(p.zoom){if(p.task!=64||(p.count!=2&&p.count!=3)||p.duration<50||p.duration>5000||p.frames.size()<2||p.frames.size()>121)return false;}
    else if(p.count!=1||(p.task==62&&p.frames.size()!=1)||(p.task!=62&&p.frames.size()<2))return false;
    for(const auto &frame:p.frames)for(int n=0;n<p.count;++n){const auto &q=frame.points[n];
        if(!std::isfinite(q.x)||!std::isfinite(q.y)||q.x<0||q.y<0||q.x>=width||q.y>=height)return false;}
    return true;
}
// The caller releases state.last in an unconditional cleanup boundary, including
// a partial/throwing DOWN. Wait receives absolute offsets from one start sample.
struct State {bool down=false;Frame last;};
template<class Emit,class Wait,class Stop> bool run(const Plan &p,State &state,Emit emit,Wait wait,Stop stop){
    if(stop())return false;
    state.last=p.frames.front();state.down=true;emit(0,state.last);
    const uint64_t total=uint64_t(p.duration)*1000000;
    if(p.frames.size()==1)return wait(total)&&!stop();
    const uint64_t intervals=p.frames.size()-1;
    for(size_t i=1;i<p.frames.size();++i){
        if(!wait(total/intervals*i+(total%intervals)*i/intervals)||stop())return false;
        state.last=p.frames[i];emit(1,state.last);
        if(stop())return false;
    }
    return true;
}
}
