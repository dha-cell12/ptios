#include "../shared/jsruntime/TLinkJSTouchCore.h"
#include <cassert>
#include <stdexcept>
#include <cstdio>
#include <limits>
#include "js-sdk-v2-touch-driver.h"
using TLinkJSTouchTest::FakeDriver;
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Touch;

static Command tap(uint32_t ms=50){Command c;c.durationMs=ms;c.points={{10,20}};return c;}
static Command swipe(uint32_t ms=20){Command c;c.operation=Operation::TouchSwipe;c.durationMs=ms;c.points={{10,20},{80,120}};return c;}
static Command gesture(uint32_t ms=21){Command c;c.operation=Operation::TouchGesture;c.durationMs=ms;c.finger=3;c.points={{1,2},{10,20},{100,200}};return c;}
static Plan plan(std::vector<Command> commands){Plan p;assert(prepare(commands,200,300,p)==Code::OK);return p;}
static void coordinateCases(){
    using Coordinate::Space;
    FakeDriver d;Plan p;auto a=tap();auto b=swipe();auto c=gesture();
    a.points={{1079,1919,Space::TouchPixels}};
    b.points={{0.0,0.0,Space::Normalized},{0.5,0.5,Space::Normalized}};
    c.points={{0,0,Space::TouchPixels},{0.25,0.75,Space::Normalized},{1241,2207,Space::TouchPixels}};
    assert(prepareCoordinates({a,b,c},1242,2208,p)==Code::OK);
    assert(p.commands[0].points[0].x==1079&&p.commands[0].points[0].y==1919);
    assert(p.commands[1].points[1].x==621&&p.commands[1].points[1].y==1104);
    assert(p.commands[2].points[1].x==310&&p.commands[2].points[1].y==1656);
    for(const auto &command:p.commands){
        for(const auto &point:command.points)assert(point.space==Space::TouchPixels);
    }
    assert(b.points[1].x==0.5&&b.points[1].space==Space::Normalized); // caller unchanged
    d.width=1242;d.height=2208;
    const auto result=execute(p,d.owner(),d);
    assert(result.code==Code::OK&&d.downs==3&&d.ups==3&&d.acquireCalls==1);
    for(Space space:{Space::NativePixels,Space::RenderPixels,Space::FramePixels,Space::UIPoints}){
        auto forbidden=tap();forbidden.points={{1,1,space}};
        Plan unchanged=p;
        assert(prepareCoordinates({a,forbidden},1242,2208,unchanged)==Code::GeometryTransformUnsupported);
        assert(unchanged.commands.size()==3&&unchanged.commands[0].points[0].x==1079);
        assert(prepare({forbidden},1242,2208,unchanged)==Code::InvalidArgument);
    }
    for(Point bad:std::vector<Point>{{1242,2,Space::TouchPixels},{1,2208,Space::TouchPixels},
        {0.5,0,Space::TouchPixels},{1,0,Space::Normalized},{0,1,Space::Normalized},
        {-0.01,0.5,Space::Normalized},{std::numeric_limits<double>::infinity(),0,Space::Normalized}}){
        auto forbidden=tap();forbidden.points={bad};
        assert(prepareCoordinates({a,forbidden},1242,2208,p)==Code::InvalidArgument);
    }
    assert(prepare({b},1242,2208,p)==Code::InvalidArgument);
    auto edge=tap();edge.points={{std::nextafter(1.0,0.0),std::nextafter(1.0,0.0),Space::Normalized}};
    assert(prepareCoordinates({edge},1242,2208,p)==Code::OK);
    assert(p.commands[0].points[0].x==1241&&p.commands[0].points[0].y==2207);
}
int main(){
    coordinateCases();
    for(uint32_t ms:{1u,10u,20u,21u,100u,300u,1000u,60000u}){
        FakeDriver driver;auto result=execute(plan({tap(ms)}),driver.owner(),driver);
        assert(result.code==Code::OK&&result.completed==1&&result.frames==2&&result.cleanupComplete);
        assert(driver.deadlines.size()==1&&driver.deadlines[0]==100000+uint64_t(ms)*1000000);
        assert(driver.downs==1&&driver.ups==1&&driver.releases==1&&!driver.held&&!driver.down);
        FakeDriver drag;auto r=execute(plan({swipe(ms)}),drag.owner(),drag);
        assert(r.code==Code::OK&&drag.deadlines.back()==100000+uint64_t(ms)*1000000);
        assert(drag.points.front().x==10&&drag.points.back().x==80&&drag.points.back().y==120);
    }
    {FakeDriver d;auto r=execute(plan({tap(10),swipe(20),gesture(21)}),d.owner(),d);
        assert(r.code==Code::OK&&r.completed==3&&d.acquireCalls==1&&d.releases==1);
        assert(d.clock==100000+51000000&&d.reserved==9&&!d.down&&!d.held);}
    for(double coordinate:{-1.0,0.5,200.0,1e300,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){
        FakeDriver d;Plan input;input.width=200;input.height=300;auto c=tap();c.points[0].x=coordinate;input.commands={tap(),c};
        auto r=execute(input,d.owner(),d);assert(r.code==Code::InvalidArgument&&d.acquireCalls==0&&d.downs==0);}
    {Plan p;auto c=tap(0);assert(prepare({c},200,300,p)==Code::InvalidArgument);
        c=tap(60001);assert(prepare({c},200,300,p)==Code::InvalidArgument);
        c=tap();c.finger=1;assert(prepare({c},200,300,p)==Code::InvalidArgument);
        c=gesture();c.points.resize(513);assert(prepare({c},200,300,p)==Code::InvalidArgument);
        c=gesture();c.points.assign(512,{1,2});assert(prepare(std::vector<Command>(17,c),200,300,p)==Code::OutputLimit);
        assert(prepare(std::vector<Command>(6,tap(60000)),200,300,p)==Code::InvalidArgument);
        assert(prepare(std::vector<Command>(257,tap()),200,300,p)==Code::InvalidArgument);}
    for(Code code:{Code::Cancelled,Code::Timeout,Code::LicenseRequired,Code::PermissionDenied}){
        FakeDriver d;d.admission=code;auto r=execute(plan({tap()}),d.owner(),d);
        assert(r.code==code&&!r.started&&d.acquireCalls==0&&d.ups==0);
        FakeDriver mid;mid.waitCode=code;r=execute(plan({gesture()}),mid.owner(),mid);
        assert(r.code==code&&r.started&&r.completed==0&&r.cleanupComplete&&mid.ups==1&&mid.downs==1&&!mid.down);}
    {FakeDriver d;d.busy=true;auto r=execute(plan({tap()}),d.owner(),d);assert(r.code==Code::Busy&&d.downs==0&&d.releases==0);}
    {FakeDriver d;auto r=execute(plan({tap()}),Owner{},d);assert(r.code==Code::OwnerMismatch&&d.acquireCalls==0);}
    {FakeDriver d;d.throwDown=true;auto r=execute(plan({tap()}),d.owner(),d);
        assert(r.code==Code::OutcomeUncertain&&d.downs==1&&d.ups==1&&r.cleanupComplete&&!d.down);}
    {FakeDriver d;d.rejectDown=true;auto r=execute(plan({tap()}),d.owner(),d);
        assert(r.code==Code::OutcomeUncertain&&d.downs==1&&d.ups==1&&r.frames==1&&!d.down);}
    {FakeDriver d;d.throwMove=true;auto r=execute(plan({swipe()}),d.owner(),d);
        assert(r.code==Code::OutcomeUncertain&&d.downs==1&&d.moves==1&&d.ups==1&&!d.down);}
    {FakeDriver d;d.rejectMove=true;auto r=execute(plan({swipe()}),d.owner(),d);
        assert(r.code==Code::BackendUnavailable&&d.moves==1&&d.ups==1&&r.frames==2&&!d.down);}
    for(bool shouldThrow:{false,true}){FakeDriver d;d.throwUp=shouldThrow;d.denyUp=!shouldThrow;
        auto r=execute(plan({tap()}),d.owner(),d);
        assert(r.code==Code::OutcomeUncertain&&!r.cleanupComplete&&d.ups==1&&d.releases==1&&d.down);}
    {FakeDriver d;d.denyRelease=true;auto r=execute(plan({tap()}),d.owner(),d);
        assert(r.code==Code::OutcomeUncertain&&!r.cleanupComplete&&d.ups==1);}
    {FakeDriver d;d.throwRelease=true;auto r=execute(plan({tap()}),d.owner(),d);
        assert(r.code==Code::OutcomeUncertain&&!r.cleanupComplete&&d.ups==1&&d.releases==1);}
    {FakeDriver d;d.throwAcquire=true;auto r=execute(plan({tap()}),d.owner(),d);
        assert(r.code==Code::OutcomeUncertain&&!r.started&&r.cleanupComplete&&d.releases==1&&!d.held);}
    {FakeDriver d;d.replaceOwner=true;Owner original=d.owner();auto r=execute(plan({gesture()}),original,d);
        assert(r.code==Code::OutcomeUncertain&&!r.cleanupComplete&&d.foreignRejected==1&&d.ups==0&&d.down);}
    {FakeDriver d;d.revokeCheck=3;auto r=execute(plan({tap(),tap()}),d.owner(),d);
        assert(r.code==Code::LicenseRequired&&r.completed==0&&d.downs==1&&d.ups==1&&!d.down);}
    {FakeDriver d;d.geometryChange=true;auto r=execute(plan({tap()}),d.owner(),d);assert(r.code==Code::ContextChanged&&d.acquireCalls==0);}
    {FakeDriver d;d.changeGeometryOnWait=true;auto r=execute(plan({gesture()}),d.owner(),d);
        assert(r.code==Code::ContextChanged&&r.cleanupComplete&&d.ups==1&&d.moves==0&&!d.down);}
    {FakeDriver d;d.clock=UINT64_MAX;auto r=execute(plan({tap()}),d.owner(),d);assert(r.code==Code::InvalidArgument&&d.downs==0&&d.releases==1);}
    puts("SDK v2 native touch core fault/units/ownership tests PASS; physical backend not qualified.");
}
