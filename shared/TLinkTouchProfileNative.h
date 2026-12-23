#pragma once
#import <Foundation/Foundation.h>
#include "TLinkTouchProfile.h"
#include "TLinkNativeBudget.h"
#include <algorithm>
#include <thread>
inline int TLinkTouchProfileTask(NSString *method){
    if([method isEqualToString:@"tap"]||[method isEqualToString:@"longPress"])return 62;
    if([method isEqualToString:@"swipe"])return 63;
    if([method isEqualToString:@"gesture"]||[method isEqualToString:@"zoom"])return 64;
    if([method isEqualToString:@"batch"])return 65;return 0;
}
inline bool TLinkTouchProfileNumber(id value,double &out){
    if(![value isKindOfClass:[NSNumber class]])return false;
    out=[value doubleValue];return std::isfinite(out);
}
inline bool TLinkTouchProfileInteger(id value,int &out){
    double number=0;if(!TLinkTouchProfileNumber(value,number)||number<0||number>60000||number!=std::floor(number))return false;
    out=(int)number;return true;
}
inline bool TLinkTouchProfileDecode(id envelope,int task,double width,double height,std::vector<TLinkTouchProfile::Plan> &out){
    if(![envelope isKindOfClass:[NSDictionary class]]||![envelope[@"v"] isEqual:@1])return false;
    id list=envelope[@"plans"];if(![list isKindOfClass:[NSArray class]]||[list count]>256||![list count]||(task!=65&&[list count]!=1))return false;
    size_t frames=0;std::vector<TLinkTouchProfile::Plan> plans;plans.reserve([list count]);
    for(id raw in list){
        if(![raw isKindOfClass:[NSDictionary class]])return false;
        TLinkTouchProfile::Plan plan;
        if(!TLinkTouchProfileInteger(raw[@"task"],plan.task)||!TLinkTouchProfileInteger(raw[@"durationMs"],plan.duration)||
           !TLinkTouchProfileInteger(raw[@"finger"],plan.finger)||!TLinkTouchProfileInteger(raw[@"fingerCount"],plan.count))return false;
        plan.zoom=[raw[@"zoom"] isEqual:@(true)];
        if(task!=65&&task!=plan.task)return false;
        id rows=raw[@"frames"];if(![rows isKindOfClass:[NSArray class]]||![rows count]||[rows count]>512||[rows count]>8192-frames)return false;
        frames+=[rows count];plan.frames.reserve([rows count]);
        for(id row in rows){
            if(![row isKindOfClass:[NSArray class]]||[row count]!=(NSUInteger)plan.count||plan.count<1||plan.count>3)return false;
            TLinkTouchProfile::Frame frame;
            for(int n=0;n<plan.count;++n){id xy=row[n];if(![xy isKindOfClass:[NSArray class]]||[xy count]!=2||
                !TLinkTouchProfileNumber(xy[0],frame.points[n].x)||!TLinkTouchProfileNumber(xy[1],frame.points[n].y))return false;}
            plan.frames.push_back(frame);
        }
        if(!TLinkTouchProfile::valid(plan,width,height))return false;plans.push_back(std::move(plan));
    }
    out=std::move(plans);return true;
}
template<class Stop> bool TLinkTouchProfileWait(uint64_t started,uint64_t offset,Stop stop){
    for(;;){
        if(stop())return false;
        const uint64_t now=TLinkNativeNowNs();if(now<started)return false;
        if(now-started>=offset)return true;
        const uint64_t amount=std::min<uint64_t>(offset-(now-started),5000000);
        if(!TLinkNativeWaitNs(amount))return false;
    }
}
