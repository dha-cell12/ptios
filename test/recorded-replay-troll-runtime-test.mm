#import <Foundation/Foundation.h>
#include "../shared/TLinkRecordedReplay.h"
#include "../shared/jsruntime/TLinkJSTouchNative.h"
#include <cassert>
#include <iostream>

using namespace TLinkJSSDK::Touch;
@interface TLinkScriptSession : NSObject {
@public
    std::shared_ptr<const TLinkRecordedReplay::Plan> recordedReplay;
}
@property(nonatomic,copy) NSString *sessionId;
@property(nonatomic,assign) NSInteger currentRun;
@property(nonatomic,assign) uint64_t frameRunGeneration;
@property(nonatomic,assign) BOOL frameRunOpen;
@property(nonatomic,assign) BOOL stopRequested;
@property(nonatomic,assign) BOOL licenseRevoked;
@property(nonatomic,assign) double speed;
@end
@implementation TLinkScriptSession
@end
static TLinkScriptSession *currentSession=nil;
static TLinkScriptSession *TLinkCurrentScriptSession(){return currentSession;}
static NSObject *TLinkVisualFeedbackLock(){static NSObject *lock=[NSObject new];return lock;}
static BOOL sTLinkTouchIndicatorEnabled=YES;
static NSMutableArray *sTLinkVisualEvents=nil;
static uint64_t sTLinkNextVisualEventId=1,sTLinkLastVisualEventId=0;
static unsigned long long TLinkNowMs(){return 42;}
static std::vector<TLinkTouchPoint> effects;
static bool uncertainNext=false,licensed=true;
static double width=100,height=200;
// Controlled dispatch double for the actual production adapter, with the
// same broker Frame/permitDispatch/recordDispatch semantics. No HID/device.
static bool POCPerformTouchFrame(const TLinkTouchPoint *points,int count){
    InputBroker::Frame frame(processInputBroker(),points,count);
    if(!frame)return false;
    frame.dispatching();
    if(!permitDispatch()){
        recordDispatch(Delivery::Rejected);frame.notDispatched();return false;
    }
    assert(count==1&&points[0].index==19);effects.push_back(points[0]);
    if(uncertainNext){uncertainNext=false;recordDispatch(Delivery::Uncertain);return false;}
    recordDispatch(Delivery::Accepted);frame.commit();return true;
}
#include "../stream-app/streamd/TLinkRecordedReplayTroll.inc"
int main(){
    @autoreleasepool{
        const char raw[]="180\n1011190010000200\n180\n1010190010000200\n";
        auto plan=std::make_shared<TLinkRecordedReplay::Plan>();
        assert(TLinkRecordedReplay::parse(reinterpret_cast<const uint8_t *>(raw),sizeof(raw)-1,100,200,2,*plan)==Code::OK);
        NativeEndpoint endpoint;
        endpoint.platform=NativePlatform::TrollStore;
        endpoint.authorize=[](){return licensed?Code::OK:Code::LicenseRequired;};
        endpoint.geometry=[](double &w,double &h){w=width;h=height;return true;};
        endpoint.emit=[](Phase,unsigned,const TLinkJSSDK::Touch::Point&,bool){return Delivery::Rejected;};
        installNativeEndpoint(std::move(endpoint));
        TLinkScriptSession *session=[TLinkScriptSession new];
        session->recordedReplay=plan;session.sessionId=@"1";session.currentRun=1;
        session.frameRunGeneration=3;session.frameRunOpen=YES;session.speed=1;
        currentSession=session;
        auto result=TLinkRunRecordedReplay(session,1);
        assert(result.code==Code::OK&&result.completed==2&&result.cleanupComplete&&effects.size()==2);
        assert(effects[0].type==1&&effects[1].type==0&&sTLinkVisualEvents.count==2&&sTLinkLastVisualEventId==2);
        assert([sTLinkVisualEvents[0][@"source"] isEqual:@"native-recorded-replay"]);
        effects.clear();licensed=false;
        result=TLinkRunRecordedReplay(session,1);assert(result.code==Code::LicenseRequired&&effects.empty());licensed=true;
        width=101;result=TLinkRunRecordedReplay(session,1);assert(result.code==Code::ContextChanged&&effects.empty());width=100;
        session.stopRequested=YES;result=TLinkRunRecordedReplay(session,1);assert(result.code==Code::Cancelled&&effects.empty());session.stopRequested=NO;
        result=TLinkRunRecordedReplay(session,2);assert(result.code==Code::OwnerMismatch&&effects.empty());
        currentSession=[TLinkScriptSession new];
        result=TLinkRunRecordedReplay(session,1);assert(result.code==Code::OwnerMismatch&&effects.empty());currentSession=session;
        uncertainNext=true;result=TLinkRunRecordedReplay(session,1);
        assert(result.code==Code::OutcomeUncertain&&result.cleanupComplete&&effects.size()==2&&effects[1].type==0);
        effects.clear();result=TLinkRunRecordedReplay(session,1);assert(result.code==Code::OK&&effects.size()==2);
        currentSession=nil;
        std::cout<<"Recorded replay TrollStore actual native adapter controlled broker/identity/license/geometry/cleanup PASS\n";
    }
}
