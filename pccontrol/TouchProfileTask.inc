// Opt-in plans retain the original task's authority and response budget.
NSDictionary *TLinkExecuteProfiledTouch(int task,NSDictionary *envelope,TLinkTaskExecutionContext *context){
    TLinkTaskExecutionContext *call=TLinkNativeCallContext(context,false,false);
    auto budget=[call nativeBudget];TLinkNativeBudgetScope scope(budget);
    @try{try{
        if(budget->stopped())return zx_typedTouchStopped(budget);
        std::vector<TLinkTouchProfile::Plan> plans;
        if(!TLinkTouchProfileDecode(envelope,task,[Screen getScreenWidth],[Screen getScreenHeight],plans))return zx_typedTouchFailure(@"invalid_touch_profile_plan");
        NSString *denial=nil;if(!TLinkRootfullLicenseTaskAllowed(task,&denial))return zx_typedTouchReply(denial?:@"-1;;license_required\r\n",budget);
        for(const auto &plan:plans){
            TLinkTouchProfile::State state;
            auto emit=[&](int phase,const TLinkTouchProfile::Frame &frame){
                const int action=phase==0?TOUCH_DOWN:phase==1?TOUCH_MOVE:TOUCH_UP;
                if(plan.count==1)zx_performSingleTouch(action,plan.finger,frame.points[0].x,frame.points[0].y);
                else {CGPoint points[3];for(int n=0;n<plan.count;++n)points[n]=CGPointMake(frame.points[n].x,frame.points[n].y);
                    zx_performTouchFrame(action,plan.finger,points,plan.count);}
            };
            bool ok=false;const uint64_t started=TLinkNativeNowNs();
            @try {ok=TLinkTouchProfile::run(plan,state,emit,
                [&](uint64_t offset){return TLinkTouchProfileWait(started,offset,[&]{return budget->stopped();});},[&]{return budget->stopped();});}
            @finally {if(state.down)emit(2,state.last);}
            if(!ok)return zx_typedTouchStopped(budget);
        }
        return zx_typedTouchReply(@"0\r\n",budget);
    }catch(...){return zx_typedTouchFailure(@"native_exception");}}
    @catch(__unused NSException *exception){return zx_typedTouchFailure(@"native_exception");}
}
