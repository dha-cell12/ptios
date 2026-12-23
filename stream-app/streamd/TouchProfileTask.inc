static NSData *TLinkHandleProfiledTouch(int task,NSString *body){
    if(!sTLinkScriptHelperStop)return TLinkError(@"touch_profile_requires_script_owner");
    const TLinkVPNHelperChild::Stop owner=*sTLinkScriptHelperStop;
    if(body.length>700000)return TLinkError(@"touch_profile_plan_too_large");
    @try{try{
        if(owner.stopped()||TLinkNativeStopped())return TLinkError(@"touch_profile_cancelled_or_expired");
        if(![body hasPrefix:@"__touch_profile_v1:"])return TLinkError(@"invalid_touch_profile_plan");
        NSData *bytes=[[NSData alloc] initWithBase64EncodedString:[body substringFromIndex:19] options:0];
        if(!bytes||bytes.length>512*1024)return TLinkError(@"invalid_touch_profile_plan");
        id envelope=[NSJSONSerialization JSONObjectWithData:bytes options:0 error:nil];
        CGFloat scale=[UIScreen mainScreen].scale;CGSize screen=[UIScreen mainScreen].bounds.size;
        std::vector<TLinkTouchProfile::Plan> plans;
        if(!TLinkTouchProfileDecode(envelope,task,MIN(screen.width,screen.height)*scale,MAX(screen.width,screen.height)*scale,plans))return TLinkError(@"invalid_touch_profile_plan");
        auto stop=[owner]{return owner.stopped()||TLinkNativeStopped();};
        for(const auto &plan:plans){
            TLinkTouchProfile::State state;
            auto emit=[&](int phase,const TLinkTouchProfile::Frame &frame){
                const int action=phase==0?POC_TOUCH_DOWN:phase==1?POC_TOUCH_MOVE:POC_TOUCH_UP;
                if(plan.count==1)TLinkPerformSingleTouch(action,plan.finger,frame.points[0].x,frame.points[0].y);
                else {CGPoint points[3];for(int n=0;n<plan.count;++n)points[n]=CGPointMake(frame.points[n].x,frame.points[n].y);
                    TLinkPerformTouchFrame(action,plan.finger,points,plan.count);}
            };
            bool ok=false;const uint64_t started=TLinkNativeNowNs();
            @try {ok=TLinkTouchProfile::run(plan,state,emit,[&](uint64_t offset){return TLinkTouchProfileWait(started,offset,stop);},stop);}
            @finally {if(state.down)emit(2,state.last);}
            if(!ok)return TLinkError(@"touch_profile_cancelled_or_expired");
        }
        return TLinkSuccess(@"");
    }catch(...){return TLinkError(@"native_exception");}}
    @catch(__unused NSException *exception){return TLinkError(@"native_exception");}
}
