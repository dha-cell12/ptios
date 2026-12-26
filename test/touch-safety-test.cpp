// Compiles both production touch injectors against a retain-counted HID test double.
// This checks our ownership bookkeeping; private-API retain semantics still need device validation.
#include <cassert>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif
#include "../shared/TLinkTouchPayload.h"
#include "../shared/TLinkTouchInputBroker.h"
#include "../shared/TLinkNativeTouchFrames.h"
#include "../shared/TLinkNativeZoom.h"

using UInt8 = uint8_t;
#define TOUCH_UP 0
#define TOUCH_DOWN 1
#define TOUCH_MOVE 2
#define MAX_FINGER_INDEX kTLinkTouchMaxFingerCount
#define NOT_VALID 0
#define VALID 1
#define VALID_AT_NEXT_APPEND 2
#define EVENT_VALID_INDEX 0
#define EVENT_TYPE_INDEX 1
#define EVENT_X_INDEX 2
#define EVENT_Y_INDEX 3
static int eventsToAppend[MAX_FINGER_INDEX][4];
static float device_screen_width = 1000;
static float device_screen_height = 2000;
static const int kCFAllocatorDefault = 0;

struct Sample { int type; int index; float x; float y; };
struct Event {
    int refs = 1;
    Sample sample = {};
    std::vector<Event *> children;
};
using IOHIDEventRef = Event *;
static int liveEvents = 0;
static int createAttempts = 0;
static int failAt = -1;
static int dispatchCount = 0;
static std::vector<Sample> lastFrame;
static uint64_t mach_absolute_time() { return 0; }
static Event *createEvent() {
    if (++createAttempts == failAt) return nullptr;
    ++liveEvents;
    return new Event;
}
template <typename... Args> static Event *IOHIDEventCreateDigitizerEvent(Args...) { return createEvent(); }
static Event *IOHIDEventCreateDigitizerFingerEvent(int, uint64_t, int index, int, int mask,
                                                  float x, float y, float, float, float, int, int, int) {
    Event *event = createEvent();
    if (event) event->sample = {mask == 3 ? TOUCH_DOWN : (mask == 4 ? TOUCH_MOVE : TOUCH_UP), index, x, y};
    return event;
}
static void IOHIDEventSetFloatValue(Event *event, int, float) { assert(event && event->refs > 0); }
static void IOHIDEventSetIntegerValue(Event *event, int, int) { assert(event && event->refs > 0); }
static void IOHIDEventAppendEvent(Event *parent, Event *child) {
    assert(parent && child && child->refs == 1);
    ++child->refs;
    parent->children.push_back(child);
}
static void CFRelease(Event *event) {
    assert(event && event->refs > 0);
    if (--event->refs == 0) {
        for (auto *child : event->children) CFRelease(child);
        --liveEvents;
        delete event;
    }
}
static void postIOHIDEvent(Event *event) {
    lastFrame.clear();
    for (const auto *child : event->children) {
        assert(child->refs == 1); // Parent owns the only remaining reference at dispatch.
        lastFrame.push_back(child->sample);
    }
    ++dispatchCount;
}
static TLinkJSSDK::Touch::Delivery sdkDelivery=TLinkJSSDK::Touch::Delivery::Accepted;
static TLinkJSSDK::Touch::Delivery postSDKIOHIDEvent(Event *event){
    if(sdkDelivery==TLinkJSSDK::Touch::Delivery::Accepted&&!TLinkJSSDK::Touch::permitDispatch())return TLinkJSSDK::Touch::Delivery::Rejected;
    if(sdkDelivery==TLinkJSSDK::Touch::Delivery::Accepted&&!TLinkJSSDK::Touch::permitDispatch())return TLinkJSSDK::Touch::Delivery::Rejected;
    if(sdkDelivery==TLinkJSSDK::Touch::Delivery::Accepted)postIOHIDEvent(event);
    return sdkDelivery;
}

#ifdef TLINK_TEST_TROLLSTORE
#define POC_TOUCH_UP TOUCH_UP
#define POC_TOUCH_DOWN TOUCH_DOWN
#define POC_TOUCH_MOVE TOUCH_MOVE
#define sScreenWidth device_screen_width
#define sScreenHeight device_screen_height
#define sEventsToAppend eventsToAppend
#define POCPostEvent postIOHIDEvent
#define POCPostSDKEvent postSDKIOHIDEvent
#define POCPerformTouchFromRawData performTouchFromRawData
#define POCPerformTouchFrame performTouchFrame
#endif
#include "TouchInjectionUnderTest.inc"
using CGFloat = double;
struct CGPoint {CGFloat x, y;};
static CGPoint CGPointMake(CGFloat x,CGFloat y){return {x,y};}
static std::atomic<uint64_t> sTLinkZoomFrameCount{0};
#ifdef TLINK_TEST_TROLLSTORE
static unsigned indicatorCalls=0;
struct Indicator {CGFloat x,y;int type;const char *source;};
static std::vector<Indicator> indicators;
static void TLinkRecordTouchIndicator(CGFloat x,CGFloat y,int type,const char *source){
    ++indicatorCalls;indicators.push_back({x,y,type,source});
}
#define zx_performSingleTouch TLinkPerformSingleTouch
#define zx_performTouchFrame TLinkPerformTouchFrame
#define zx_zoomPoints TLinkZoomPoints
#include "TrollTouchHelpersUnderTest.inc"
#else
#include "TaskTouchHelpersUnderTest.inc"
#endif
#include "ZoomPointsUnderTest.inc"
#include "fixtures/native-zoom-before-consolidation.inc"

static std::string field(int type, int index, int x = 12345, int y = 67890) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%d%02d%05d%05d", type, index, x, y);
    return buffer;
}
static bool inject(const std::string &payload) {
    const bool result = performTouchFromRawData(reinterpret_cast<const UInt8 *>(payload.data()), payload.size());
    assert(liveEvents == 0);
    return result;
}
static void reset() {
    assert(liveEvents == 0);
    std::memset(eventsToAppend, 0, sizeof(eventsToAppend));
    lastFrame.clear();
    createAttempts = 0;
    failAt = -1;
    dispatchCount = 0;
    sdkDelivery=TLinkJSSDK::Touch::Delivery::Accepted;
    sTLinkZoomFrameCount.store(0);
#ifdef TLINK_TEST_TROLLSTORE
    indicatorCalls=0;indicators.clear();
#endif
}
static void rejected(const std::string &payload) {
    int before[MAX_FINGER_INDEX][4];
    std::memcpy(before, eventsToAppend, sizeof(before));
    const int attempts = createAttempts;
    const int dispatched = dispatchCount;
    assert(!inject(payload));
    assert(createAttempts == attempts); // Reject before creating any HID object.
    assert(dispatchCount == dispatched);
    assert(std::memcmp(before, eventsToAppend, sizeof(before)) == 0);
}

static void testValidAndState() {
    reset();
    assert(inject("1" + field(TOUCH_DOWN, 0)));
    assert(lastFrame.size() == 1 && lastFrame[0].index == 0 && lastFrame[0].type == TOUCH_DOWN);
    assert(std::fabs(lastFrame[0].x - 1.234f) < 0.000001f); // Same integer-pixel truncation as before.
    assert(std::fabs(lastFrame[0].y - 3.3945f) < 0.000001f);
    assert(inject("1" + field(TOUCH_DOWN, 19, 0, 99999) + "\r\n"));
    assert(lastFrame.size() == 2); // Newly updated finger plus unchanged active finger 0.
    assert(lastFrame[0].index == 19 && lastFrame[1].index == 0);
    assert(inject("2" + field(TOUCH_MOVE, 0) + field(TOUCH_MOVE, 19) + "\n"));
    assert(lastFrame.size() == 2);
    assert(inject("2" + field(TOUCH_UP, 0) + field(TOUCH_UP, 19) + "\r"));
    for (const auto &state : eventsToAppend) assert(state[EVENT_VALID_INDEX] == NOT_VALID);
    reset();
    std::string nine = "9";
    for (int i = 0; i < 9; i++) nine += field(TOUCH_DOWN, i);
    assert(inject(nine));
    assert(lastFrame.size() == 9);
}

static void testMalformed() {
    reset();
    assert(inject("1" + field(TOUCH_DOWN, 0)));
    rejected("");
    rejected("0");
    rejected("a" + field(TOUCH_DOWN, 0));
    rejected("2" + field(TOUCH_DOWN, 0));
    rejected("1" + field(3, 0));
    rejected("1" + field(1, 20));
    rejected("1" + field(1, 99));
    const std::string valid = "2" + field(1, 1) + field(2, 19);
    for (size_t i = 0; i < valid.size(); i++) {
        std::string bad = valid;
        bad[i] = 'x';
        rejected(bad);
        bad[i] = '\0';
        rejected(bad);
    }
    rejected(valid + "x");
    rejected(valid + std::string(1, '\0'));
    rejected(valid + "\n\n");
    rejected(valid + "\n\r");
    rejected(valid + "\r\n\n");
    rejected("1" + field(1, 0) + field(1, 1)); // Undeclared extra touch data.
    assert(!performTouchFromRawData(nullptr, 0));
    assert(!performTouchFromRawData(nullptr, 100));
    assert(!performTouchFromRawData(reinterpret_cast<const UInt8 *>(valid.data()), SIZE_MAX));
}

static void testGuardedTruncation() {
#ifdef _WIN32
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    const size_t page = info.dwPageSize;
    auto *memory = static_cast<UInt8 *>(VirtualAlloc(nullptr, page * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    assert(memory);
    DWORD previous;
    assert(VirtualProtect(memory + page, page, PAGE_NOACCESS, &previous));
#else
    const size_t page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
    auto *memory = static_cast<UInt8 *>(mmap(nullptr, page * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    assert(memory != MAP_FAILED);
    assert(mprotect(memory + page, page, PROT_NONE) == 0);
#endif
    reset();
    for (int count = 1; count <= 9; count++) {
        std::string payload(1, static_cast<char>('0' + count));
        for (int i = 0; i < count; i++) payload += field(TOUCH_DOWN, i);
        for (size_t length = 0; length < payload.size(); length++) {
            UInt8 *bytes = memory + page - length; // First byte after input is unreadable, even for length=0.
            std::memcpy(bytes, payload.data(), length);
            assert(!performTouchFromRawData(bytes, length));
            assert(liveEvents == 0 && createAttempts == 0 && dispatchCount == 0);
        }
        UInt8 *bytes = memory + page - payload.size();
        std::memcpy(bytes, payload.data(), payload.size());
        assert(performTouchFromRawData(bytes, payload.size())); // No NUL terminator needed.
        assert(liveEvents == 0);
        reset();
    }
#ifdef _WIN32
    assert(VirtualFree(memory, 0, MEM_RELEASE));
#else
    assert(munmap(memory, page * 2) == 0);
#endif
}

static void testAllocationFailures() {
    // Fail parent, first child, or later child. No partial finger-state commit or leaked ownership.
    for (int failure = 1; failure <= 3; failure++) {
        reset();
        failAt = failure;
        assert(!inject("2" + field(TOUCH_DOWN, 0) + field(TOUCH_DOWN, 19)));
        assert(dispatchCount == 0);
        for (const auto &state : eventsToAppend) assert(state[EVENT_VALID_INDEX] == NOT_VALID);
    }
    reset();
    assert(inject("1" + field(TOUCH_DOWN, 0)));
    int before[MAX_FINGER_INDEX][4];
    std::memcpy(before, eventsToAppend, sizeof(before));
    failAt = createAttempts + 3; // Parent, new finger 19, then unchanged active finger 0.
    assert(!inject("1" + field(TOUCH_DOWN, 19)));
    assert(dispatchCount == 1 && std::memcmp(before, eventsToAppend, sizeof(before)) == 0);
}

static void testLongRun() {
    reset();
    assert(inject("1" + field(TOUCH_DOWN, 0)));
    const std::string move = "1" + field(TOUCH_MOVE, 0);
    for (int i = 0; i < 100000; i++) assert(inject(move));
    assert(inject("1" + field(TOUCH_UP, 0)));
    assert(dispatchCount == 100002 && liveEvents == 0);
}

// Independent preceding producer formula plus the real RAW parser/injector is
// the oracle, including fixed-point rounding BEFORE integer-pixel truncation.
static int precedingFixedCoordinate(double value) {
    if(value<0)value=0;
    const int fixed=int(value*10.0f+0.5f);
    return fixed>99999?99999:fixed;
}
struct FrameObservation {
    std::vector<Sample> frame=lastFrame;
    int state[MAX_FINGER_INDEX][4];
    int dispatched=dispatchCount;
    FrameObservation(){std::memcpy(state,eventsToAppend,sizeof(state));}
    void check()const{
        assert(dispatched==dispatchCount&&frame.size()==lastFrame.size()&&liveEvents==0);
        assert(std::memcmp(state,eventsToAppend,sizeof(state))==0);
        for(size_t n=0;n<frame.size();++n)
            assert(frame[n].type==lastFrame[n].type&&frame[n].index==lastFrame[n].index&&
                frame[n].x==lastFrame[n].x&&frame[n].y==lastFrame[n].y);
    }
};
static void seedHeldFinger(){assert(inject("1"+field(TOUCH_DOWN,19)));}
static void testNativeHelperParity(){
    const double edges[]={-1e6,-0.0,0.0,0.049,0.05,0.949999,0.95,0.999999,
        1.049,1234.89,5678.91,9999.89,9999.9,10000,1e6};
    const int fingers[]={INT32_MIN,-100,-3,-1,0,1,18,19,20,21,22,98,99,100,INT32_MAX};
    uint32_t random=9821;
    const auto next=[&random]()->uint32_t{random=random*1664525U+1013904223U;return random;};
    for(unsigned trial=0;trial<5000;++trial){
        const int type=int(next()%5)-1,finger=fingers[next()%15];
        const double x=edges[next()%15],y=edges[next()%15];
        int oldFinger=finger;
#ifdef TLINK_TEST_TROLLSTORE
        if(oldFinger<0)oldFinger=0;
        if(oldFinger>99)oldFinger=99;
#endif
        reset();seedHeldFinger();
        inject("1"+field(type,oldFinger,precedingFixedCoordinate(x),precedingFixedCoordinate(y)));
        const FrameObservation expected;
        reset();seedHeldFinger();zx_performSingleTouch(type,finger,x,y);expected.check();
#ifdef TLINK_TEST_TROLLSTORE
        assert(indicatorCalls==1&&indicators[0].x==x&&indicators[0].y==y&&indicators[0].type==type);
        assert(std::strcmp(indicators[0].source,"native-touch")==0);
#endif
    }
    for(unsigned trial=0;trial<2000;++trial){
        const int count=1+int(next()%9),type=int(next()%5)-1,base=int(next()%24)-2;
        CGPoint points[9];std::string wire(1,char('0'+count));
        for(int n=0;n<count;++n){
            points[n]={edges[next()%15],edges[next()%15]};
            wire+=field(type,base+n,precedingFixedCoordinate(points[n].x),precedingFixedCoordinate(points[n].y));
        }
        reset();seedHeldFinger();inject(wire);const FrameObservation expected;
        reset();seedHeldFinger();zx_performTouchFrame(type,base,points,count);expected.check();
        assert(sTLinkZoomFrameCount.load()==1);
#ifdef TLINK_TEST_TROLLSTORE
        assert(indicatorCalls==unsigned(count));
        for(int n=0;n<count;++n)assert(indicators[n].x==points[n].x&&indicators[n].y==points[n].y&&
            indicators[n].type==type&&std::strcmp(indicators[n].source,"native-zoom")==0);
#endif
    }
    // Invalid floating input is refused without an undefined float-to-int cast.
    for(double invalid:{std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity(),
                        std::numeric_limits<double>::quiet_NaN()}){
        reset();seedHeldFinger();const FrameObservation expected;
        zx_performSingleTouch(TOUCH_UP,19,invalid,0);expected.check();
        const CGPoint points[]={{1,2},{3,invalid}};
        zx_performTouchFrame(TOUCH_UP,18,points,2);expected.check();
    }
    for(int base:{INT32_MIN,INT32_MAX}){
        reset();seedHeldFinger();const FrameObservation expected;
        const CGPoint points[]={{1,2},{3,4}};
        zx_performTouchFrame(TOUCH_UP,base,points,2);expected.check();
        assert(sTLinkZoomFrameCount.load()==1);
    }
    // Each failed allocation must preserve an already-held finger and original
    // indicator ordering, including failures while appending unchanged fingers.
    for(int failure=1;failure<=4;++failure){
        reset();seedHeldFinger();const FrameObservation expected;failAt=createAttempts+failure;
        const CGPoint points[]={{0.95,12.3},{45.6,78.9}};
        zx_performTouchFrame(TOUCH_DOWN,0,points,2);expected.check();
        assert(sTLinkZoomFrameCount.load()==1);
#ifdef TLINK_TEST_TROLLSTORE
        assert(indicatorCalls==2&&indicators[0].x==0.95&&indicators[1].x==45.6);
#endif
    }
    puts("Native touch helpers passed: 7000 preceding-wire/HID/state cases, fixed-point edges, retained fingers, indicators, nonfinite refusal and allocation rollback.");
}

static void testSharedZoom(){
    using TLinkNativeZoom::Plan;
    uint32_t random=8871;
    const auto next=[&random]()->uint32_t{random=random*1664525U+1013904223U;return random;};
    for(unsigned trial=0;trial<100000;++trial){
        const Plan plan={500,1000,double(int(next()%100)-2),double(next()%100),double(int(next()%800)-400),
            int(next()%5100),int(next()%6),int(next()%130),int(next()%25)-2};
        const char *expected=precedingZoomError(plan),*actual=TLinkNativeZoom::parametersError(plan);
        assert((!expected&&!actual)||(expected&&actual&&std::strcmp(expected,actual)==0));
    }
    for(unsigned trial=0;trial<10000;++trial){
        const Plan plan={double(int(next()%1300)-100),double(int(next()%2300)-100),
            double(1+next()%200),double(201+next()%300),double(int(next()%721)-360),
            50+int(next()%4951),2+int(next()%2),2+int(next()%119),int(next()%18)};
        assert(!TLinkNativeZoom::parametersError(plan));
        const int step=int(next()%unsigned(plan.steps));
        const double t=(double)step/(double)(plan.steps-1);
        const double oldRadius=plan.startRadius+(plan.endRadius-plan.startRadius)*t;
        const double radius=TLinkNativeZoom::radiusAt(plan,step);
        assert(std::memcmp(&oldRadius,&radius,sizeof(radius))==0);
        CGPoint expected[3]={},actual[3]={};
        preceding_zoomPoints(expected,plan.fingerCount,plan.centerX,plan.centerY,oldRadius,plan.angleDegrees);
        zx_zoomPoints(actual,plan.fingerCount,plan.centerX,plan.centerY,radius,plan.angleDegrees);
        for(int n=0;n<plan.fingerCount;++n){
            assert(std::memcmp(&expected[n].x,&actual[n].x,sizeof(CGFloat))==0);
            assert(std::memcmp(&expected[n].y,&actual[n].y,sizeof(CGFloat))==0);
        }
        TLinkNativeZoom::InvalidPoint oldBad,newBad;
        const bool oldOK=precedingZoomPreflight(plan,1000,2000,oldBad);
        const bool newOK=TLinkNativeZoom::preflight(plan,1000,2000,actual,newBad);
        assert(oldOK==newOK&&oldBad.step==newBad.step&&oldBad.finger==newBad.finger);
        if(newOK){
            preceding_zoomPoints(expected,plan.fingerCount,plan.centerX,plan.centerY,
                plan.startRadius+(plan.endRadius-plan.startRadius),plan.angleDegrees);
            for(int n=0;n<plan.fingerCount;++n)assert(expected[n].x==actual[n].x&&expected[n].y==actual[n].y);
        }
    }
    for(int base:{INT32_MIN,INT32_MAX}){
        Plan plan={500,1000,10,20,0,500,3,120,base};
        assert(std::strcmp(TLinkNativeZoom::parametersError(plan),"zoom_finger_range_invalid allowed=0..19")==0);
    }
    const Plan valid={500,1000,10,20,0,500,3,120,17};
    CGPoint tiny[2]={{11,22},{33,44}};TLinkNativeZoom::InvalidPoint bad;
    assert(!TLinkNativeZoom::preflight(valid,1000,2000,tiny,bad));
    assert(bad.step==-1&&bad.finger==-1&&tiny[0].x==11&&tiny[1].y==44);
    for(int value:{INT32_MIN,-1,0,1,121,INT32_MAX}){
        Plan plan=valid;plan.steps=value;CGPoint output[3]={{11,22},{33,44},{55,66}};
        assert(!TLinkNativeZoom::preflight(plan,1000,2000,output,bad));
        assert(bad.step==-1&&bad.finger==-1&&output[0].x==11&&output[2].y==66);
    }
    puts("Shared zoom passed: 100k frozen validation/error-order cases, 10k actual geometry/interpolation/preflight comparisons, exact points and safe extreme IDs/capacity.");
}

static void testTypedFrames() {
    reset();
    const TLinkTouchPoint valid[] = {{TOUCH_DOWN, 0, 0, 9999}, {TOUCH_MOVE, 19, 1234, 6789}};
    assert(performTouchFrame(valid, 2) && liveEvents == 0);
    int before[MAX_FINGER_INDEX][4];std::memcpy(before, eventsToAppend, sizeof(before));
    const int attempts = createAttempts, dispatched = dispatchCount;
    assert(!performTouchFrame(nullptr, 1) && !performTouchFrame(valid, 0) && !performTouchFrame(valid, -1));
    assert(!performTouchFrame(valid, 10) && !performTouchFrame(valid, INT32_MAX));
    for (const auto &bad : std::vector<TLinkTouchPoint>{{-1,0,0,0},{3,0,0,0},{1,-1,0,0},{1,20,0,0},
        {1,0,-1,0},{1,0,0,-1},{1,0,10000,0},{1,0,0,10000}}) {
        TLinkTouchPoint frame[] = {valid[0], bad};assert(!performTouchFrame(frame, 2));
    }
    assert(attempts == createAttempts && dispatched == dispatchCount && std::memcmp(before, eventsToAppend, sizeof(before)) == 0);
    // The wire injector is a thin adapter: preserve order, duplicate fingers,
    // integer-pixel quantization, active-state commit and normalized HID values.
    uint32_t random = 1979;
    const auto next = [&random]() -> uint32_t {random = random * 1664525U + 1013904223U;return random;};
    for (int trial = 0; trial < 3000; ++trial) {
        const int count = 1 + int(next() % 9);TLinkTouchPoint frame[kTLinkTouchMaxCount];std::string wire(1, char('0' + count));
        for (int i = 0; i < count; ++i) {
            int type = int(next() % 3), index = int(next() % 20), x = int(next() % 100000), y = int(next() % 100000);
            frame[i] = {type, index, x / 10, y / 10};wire += field(type, index, x, y);
        }
        reset();assert(inject(wire));const auto expected = lastFrame;
        int expectedState[MAX_FINGER_INDEX][4];std::memcpy(expectedState, eventsToAppend, sizeof(expectedState));
        reset();assert(performTouchFrame(frame, count) && liveEvents == 0 && lastFrame.size() == expected.size());
        for (size_t i = 0; i < expected.size(); ++i) {
            assert(lastFrame[i].type == expected[i].type && lastFrame[i].index == expected[i].index &&
                lastFrame[i].x == expected[i].x && lastFrame[i].y == expected[i].y);
        }
        assert(std::memcmp(expectedState, eventsToAppend, sizeof(expectedState)) == 0);
    }
    for (int failure = 1; failure <= 3; ++failure) {
        reset();failAt = failure;assert(!performTouchFrame(valid, 2) && liveEvents == 0 && dispatchCount == 0);
        for (const auto &state : eventsToAppend) assert(state[EVENT_VALID_INDEX] == NOT_VALID);
    }
    // Compile each backend's actual numeric helpers on every host, including
    // fixed-point boundaries and all fingers in each synchronized zoom frame.
    reset();
    zx_performSingleTouch(TOUCH_DOWN, 19, -1, 0.95);
    assert(lastFrame.size() == 1 && lastFrame[0].index == 19 && lastFrame[0].x == 0 && lastFrame[0].y == 1.0f / device_screen_height);
    zx_performSingleTouch(TOUCH_UP, 19, 1e30, 9999.89);
    assert(lastFrame[0].x == 9999.0f / device_screen_width && lastFrame[0].y == 9999.0f / device_screen_height);
    const CGPoint points[] = {{0.049, 0.95}, {1234.89, 5678.91}, {9999.9, -100}};
    zx_performTouchFrame(TOUCH_DOWN, 17, points, 3);
    assert(lastFrame.size() == 3 && sTLinkZoomFrameCount.load() == 1);
    assert(lastFrame[0].index == 17 && lastFrame[0].x == 0 && lastFrame[0].y == 1.0f / device_screen_height);
    assert(lastFrame[1].index == 18 && lastFrame[1].x == 1234.0f / device_screen_width && lastFrame[1].y == 5678.0f / device_screen_height);
    assert(lastFrame[2].index == 19 && lastFrame[2].x == 9999.0f / device_screen_width && lastFrame[2].y == 0);
    zx_performTouchFrame(TOUCH_UP, 17, points, 3);
    const int heldCount = dispatchCount;zx_performTouchFrame(TOUCH_DOWN, 0, nullptr, 2);zx_performTouchFrame(TOUCH_DOWN, 0, points, 10);
    assert(dispatchCount == heldCount && liveEvents == 0);
    reset();TLinkTouchPoint point = {TOUCH_DOWN, 19, 9999, 0};assert(performTouchFrame(&point, 1));
    point.type = TOUCH_MOVE;for (int i = 0; i < 100000; ++i) assert(performTouchFrame(&point, 1) && liveEvents == 0);
    point.type = TOUCH_UP;assert(performTouchFrame(&point, 1) && liveEvents == 0);
    puts("Typed touch passed: all-or-nothing validation, 3000 wire/HID parity frames, allocation rollback and 100k numeric frames.");
}

int main() {
    testValidAndState();
    testMalformed();
    testGuardedTruncation();
    testAllocationFailures();
    testLongRun();
    testNativeHelperParity();
    testSharedZoom();
    testTypedFrames();
    std::puts("Touch safety OK: guarded truncation, invalid frames, 0/19 fingers, allocation rollback, 100k-frame ownership");
    return 0;
}
