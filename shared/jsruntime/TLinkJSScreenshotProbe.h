#pragma once
#include "TLinkJSFrameCore.h"

namespace TLinkJSSDK { namespace Frame {
inline ScreenshotResult screenshotFailure(Code code){ScreenshotResult result;result.code=code;return result;}
// Capture one owned private frame, encode its exact pixels, retire it before
// handing the charged immutable encoded payload to the pinned file transaction.
// Never publish bytes/success if native release or authority fails.
template<class Capture,class Encode>
inline ScreenshotResult captureScreenshot(Run &run,const ScreenshotPlan &plan,const Stop &stop,Capture capture,Encode encode){
    try{
        Code code=run.admitScreenshotProbe(plan,stop);if(code!=Code::OK)return screenshotFailure(code);
        const auto frame=capture();if(frame.code!=Code::OK)return screenshotFailure(frame.code);
        if(!frame.token)return screenshotFailure(Code::BackendUnavailable);
        struct Guard{
            Run &run;uint64_t token;bool attempted=false;
            ~Guard(){if(!attempted)run.close(token);}
            CloseResult close(){attempted=true;return run.close(token);}
        } guard{run,frame.token,false};
        code=run.admitScreenshotProbe(plan,stop);
        auto encoded=code==Code::OK?encode(frame.token):screenshotFailure(code);
        const auto cleanup=guard.close();
        if(encoded.code!=Code::OK)return screenshotFailure(encoded.code);
        if(cleanup.code!=Code::OK)return screenshotFailure(cleanup.code);
        code=run.admitScreenshotProbe(plan,stop);
        return code==Code::OK?std::move(encoded):screenshotFailure(code);
    }catch(...){return screenshotFailure(Code::BackendUnavailable);}
}
}}
