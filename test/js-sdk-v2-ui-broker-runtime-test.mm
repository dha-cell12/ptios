#import <Foundation/Foundation.h>
#include "js-sdk-v2-own-app-read-fixture.h"
#define TLINK_UI_BROKER_ENDPOINT_TEST 1
#include "../shared/jsruntime/TLinkJSUIBrokerDarwin.h"
#include "../shared/jsruntime/TLinkJSUIBrokerIO.h"
#include "../shared/jsruntime/TLinkJSUIBrokerApp.h"
#include "../shared/jsruntime/TLinkJSUISelectorCompatBindings.h"
#include <cassert>
#include <cstdio>
#include <spawn.h>
#include <sys/wait.h>
#include <signal.h>
#include <cstdlib>
#include <type_traits>
extern char **environ;
namespace B=TLinkJSSDK::UIBroker;
namespace U=TLinkJSSDK::UIReady;
namespace R=TLinkJSSDK::OwnAppRead;
namespace S=TLinkJSSDK::UISelectorCompat;
namespace IO=TLinkHelperIO;
static_assert(!std::is_constructible<B::GroupListener,int>::value,"raw descriptor cannot forge a listener");
// The peer approval arrives via a private inherited pipe from a known child
// executable (not the socket being authorized). This fixture proves distinct
// kernel process identities; it is not a code-signing or iOS App Group grant.
static B::Peer selfPeer(){
    int fd[2]={-1,-1};assert(::socketpair(AF_UNIX,SOCK_STREAM,0,fd)==0);
    IO::Socket a(fd[0]),b(fd[1]);B::Peer peer;
    assert(B::peerFromSocket(a.fd(),peer)==U::Code::OK&&peer.pid==::getpid());
    return peer;
}
static bool pipePeer(int fd,B::Peer &p,bool writing,uint64_t deadline){
    uint8_t *bytes=reinterpret_cast<uint8_t *>(&p);size_t n=sizeof(p);
    while(n&&IO::nowMs()<deadline){
        pollfd item{fd,static_cast<short>(writing?POLLOUT:POLLIN),0};
        const int ready=::poll(&item,1,20);
        if(ready<0&&errno!=EINTR)return false;
        if(ready<=0)continue;
        const ssize_t count=writing?::write(fd,bytes,n) : ::read(fd,bytes,n);
        if(count<0&&errno==EINTR)continue;
        if(count<=0||size_t(count)>n)return false;
        bytes+=size_t(count);n-=size_t(count);
    }
    return n==0;
}
static U::Stop alwaysLive(){return []{return U::Code::OK;};}
static int child(const std::string &directory,const std::string &leaf,bool denied){
    const uint64_t deadline=IO::nowMs()+4000;
    B::Peer parent{},self=selfPeer();
    assert(pipePeer(STDIN_FILENO,parent,false,deadline)&&parent.pid==::getppid());
    assert(pipePeer(STDOUT_FILENO,self,true,deadline));
    auto address=B::GroupAddress::fixture(directory,leaf);assert(address);
    FixtureOwnApp::Fixture fixture(false,true,parent.pid);
    assert(U::readiness(fixture.context)==U::Code::ContextChanged); // native input has not acquired a provider identity
    const auto context=fixture.registry->context();assert(U::readiness(context)==U::Code::OK);
    B::Request request;request.nonce=997;request.op=B::Op::Find;request.selector.role=U::Role::Button;
    const auto result=B::queryGroup(*address,{context,parent,deadline},
        [&](U::Context &c){return fixture.endpoint->current(c);},alwaysLive(),request);
    std::fprintf(stderr,"broker child denied=%d code=%d state=%d rows=%zu complete=%d\n",int(denied),int(result.code),int(result.state),result.rows.size(),int(result.complete));
    if(denied)assert(result.code!=U::Code::OK&&result.rows.empty());
    else assert(result.code==U::Code::OK&&result.state==B::State::Present&&result.rows.size()==1&&result.complete);
    return 0;
}
static void waitChild(pid_t pid){
    int status=0;const auto deadline=IO::nowMs()+5000;
    while(IO::nowMs()<deadline){
        const auto n=::waitpid(pid,&status,WNOHANG);
        if(n==pid){assert(WIFEXITED(status)&&WEXITSTATUS(status)==0);return;}
        if(n<0&&errno!=EINTR)break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    (void)::kill(pid,SIGKILL);(void)::waitpid(pid,&status,0);assert(false&&"cross-process child timed out");
}
static void crossProcess(const char *selfExecutable,const std::string &directory,const std::string &leaf,bool denied){
    auto address=B::GroupAddress::fixture(directory,leaf);assert(address);
    auto listener=B::bindGroupListener(*address);assert(listener);
    assert(!B::bindGroupListener(*address)); // occupied address is not replaced
    int inbound[2]={-1,-1},outbound[2]={-1,-1};assert(::pipe(inbound)==0&&::pipe(outbound)==0);
    IO::Socket parentRead(inbound[0]),childWrite(inbound[1]),childRead(outbound[0]),parentWrite(outbound[1]);
    assert(parentRead.fd()>STDERR_FILENO&&childWrite.fd()>STDERR_FILENO&&childRead.fd()>STDERR_FILENO&&parentWrite.fd()>STDERR_FILENO);
    posix_spawn_file_actions_t actions;assert(::posix_spawn_file_actions_init(&actions)==0);
    assert(::posix_spawn_file_actions_adddup2(&actions,childRead.fd(),STDIN_FILENO)==0);
    assert(::posix_spawn_file_actions_adddup2(&actions,childWrite.fd(),STDOUT_FILENO)==0);
    for(int fd:{parentRead.fd(),childWrite.fd(),childRead.fd(),parentWrite.fd()})assert(::posix_spawn_file_actions_addclose(&actions,fd)==0);
    char *args[]={const_cast<char *>(selfExecutable),const_cast<char *>("--peer-child"),const_cast<char *>(directory.c_str()),
        const_cast<char *>(leaf.c_str()),const_cast<char *>(denied?"deny":"allow"),nullptr};
    pid_t pid=0;const int launched=::posix_spawn(&pid,selfExecutable,&actions,nullptr,args,environ);
    assert(::posix_spawn_file_actions_destroy(&actions)==0&&launched==0&&pid>0&&pid!=::getpid());
    childRead.close();childWrite.close();const auto deadline=IO::nowMs()+4000;
    auto parent=selfPeer();B::Peer remote{};
    assert(pipePeer(parentWrite.fd(),parent,true,deadline)&&pipePeer(parentRead.fd(),remote,false,deadline));
    parentWrite.close();parentRead.close();assert(remote.pid==pid&&!B::samePeer(remote,parent));
    auto expected=remote;if(denied)expected.audit[0]^=1;
    FixtureOwnApp::Fixture host(denied,true,parent.pid);const auto context=host.registry->context();
    assert(U::readiness(context)==U::Code::OK);
    auto session=host.open();assert(session);
    const auto served=B::serveGroup(std::move(listener),{context,expected,deadline},
        [&](U::Context &c){return host.endpoint->current(c);},alwaysLive(),[&](const B::Request &request){
            R::DeclaredFields publicField;publicField.token=host.buttonToken;publicField.visible=U::Proof::Verified;
            return B::respond(*session,request,context,{publicField},S::nativeMatcher(request.selector));
        });
    std::fprintf(stderr,"broker server denied=%d code=%d publicReads=%d privateReads=%d\n",int(denied),int(served),host.publicReads,host.privateReads);
    if(denied)assert(served==U::Code::OwnerMismatch&&host.publicReads==0&&host.privateReads==0);
    else assert(served==U::Code::OK&&host.publicReads==1&&host.privateReads==0);
    waitChild(pid);assert(::unlink(address->path().c_str())==0);
}
static void twoProcesses(const char *selfExecutable){
    char pattern[]="/tmp/tlink-uib-XXXXXX";const char *directory=::mkdtemp(pattern);assert(directory);
    assert(!B::GroupAddress::fixture(directory,"../bad")&&!B::GroupAddress::fixture(directory,"u-00112233445566GG"));
    assert(!B::GroupAddress::fixture(std::string(directory)+"/..","u-0011223344556677"));
    assert(!B::GroupAddress::forAppGroup(@"invalid", "u-0011223344556677"));
    crossProcess(selfExecutable,directory,"u-0011223344556677",false);
    for(unsigned i=0;i<8;++i){char leaf[19]{};assert(std::snprintf(leaf,sizeof(leaf),"u-00112233445566%02x",0x80U+i)==18);
        crossProcess(selfExecutable,directory,leaf,false);
    }
    crossProcess(selfExecutable,directory,"u-0011223344556678",true);
    auto address=B::GroupAddress::fixture(directory,"u-0011223344556679");assert(address);
    auto listener=B::bindGroupListener(*address);assert(listener);const auto peer=selfPeer();
    const U::Stop cancel=[]{return U::Code::Cancelled;};const auto deadline=IO::nowMs()+4000;
    assert(B::connectApproved(*address,peer,deadline,cancel).code==U::Code::Cancelled);
    assert(B::acceptApproved(std::move(listener),peer,deadline,cancel).code==U::Code::Cancelled);
    assert(::unlink(address->path().c_str())==0);
    auto expired=B::GroupAddress::fixture(directory,"u-001122334455667a");assert(expired);
    auto expiredListener=B::bindGroupListener(*expired);assert(expiredListener);
    assert(B::connectApproved(*expired,peer,IO::nowMs(),alwaysLive()).code==U::Code::Timeout);
    assert(B::acceptApproved(std::move(expiredListener),peer,IO::nowMs(),alwaysLive()).code==U::Code::Timeout);
    assert(::unlink(expired->path().c_str())==0);
    auto revoked=B::GroupAddress::fixture(directory,"u-001122334455667b");assert(revoked);
    auto revokedListener=B::bindGroupListener(*revoked);assert(revokedListener);
    FixtureOwnApp::Fixture app(false,true,peer.pid);
    const auto context=app.registry->context();assert(U::readiness(context)==U::Code::OK);
    const B::EndpointApproval approval{context,peer,IO::nowMs()+4000};
    const B::CurrentContext changed=[&](U::Context &out){const auto code=app.endpoint->current(out);if(code==U::Code::OK)++out.sceneGeneration;return code;};
    assert(B::checkEndpointApproval(approval,B::Side::Client,[&](U::Context &out){return app.endpoint->current(out);},alwaysLive())==U::Code::OK);
    B::Request query;query.nonce=123;query.op=B::Op::Snapshot;
    assert(B::queryGroup(*revoked,approval,changed,alwaysLive(),query).code==U::Code::ContextChanged);
    unsigned unexpectedReads=0;
    assert(B::serveGroup(std::move(revokedListener),approval,changed,alwaysLive(),[&](const B::Request &r){
        ++unexpectedReads;return B::error(r,U::Code::Unverified);
    })==U::Code::ContextChanged);
    assert(unexpectedReads==0&&::unlink(revoked->path().c_str())==0&&::rmdir(directory)==0);
    std::puts("UI broker separate launched process + independent peer approval + one-shot Unix route PASS (macOS fixture; no iOS App Group/production authorization).");
}
int main(int argc,char **argv){@autoreleasepool{
    if(argc==5&&std::string(argv[1])=="--peer-child")return child(argv[2],argv[3],std::string(argv[4])=="deny");
    assert(argc==1);
    B::Peer invalid;assert(B::peerFromSocket(-1,invalid)!=U::Code::OK&&!B::validPeer(invalid));
    const auto local=B::probeLocalPeerToken();
    int sockets[2]={-1,-1};assert(::socketpair(AF_UNIX,SOCK_STREAM,0,sockets)==0);
    IO::Socket left(sockets[0]),right(sockets[1]);assert(left.prepare().ok()&&right.prepare().ok());
    B::Peer lp,rp;const auto lc=B::peerFromSocket(left.fd(),lp),rc=B::peerFromSocket(right.fd(),rp);
    if(lc!=U::Code::OK||rc!=U::Code::OK){
        // SDK/kernel may not expose peer audit tokens for these descriptors.
        // Never substitute UID or a payload assertion to obtain a pass.
        assert((lc==U::Code::Unsupported||lc==U::Code::Unverified||lc==U::Code::OK)&&
            (rc==U::Code::Unsupported||rc==U::Code::Unverified||rc==U::Code::OK));
        std::puts("UI broker actual Unix peer exchange NOT RUN: kernel peer-token observation unavailable; fixture-only portable evidence.");
        return 0;
    }
    assert(local==B::LocalPeerProbe::Verified&&lp.pid==getpid()&&rp.pid==getpid()&&B::samePeer(lp,rp));
    auto leftChannel=B::OwnedChannel::adopt(left.release()),rightChannel=B::OwnedChannel::adopt(right.release());
    assert(leftChannel&&rightChannel&&leftChannel->identity()!=rightChannel->identity());
    const uint64_t deadline=IO::nowMs()+4000;
    FixtureOwnApp::Fixture consumer;auto consumerContext=consumer.registry->context();
    consumerContext.pid=lp.pid; // synthetic owner with real socket identity; not app permission
    const U::Stop stop=[]{return U::Code::OK;};const U::Clock clock=IO::nowMs;
    const B::Approval approval{consumerContext,leftChannel->peer(),leftChannel->identity(),deadline,B::Side::Client};
    const B::CurrentContext current=[&](U::Context &c){c=consumerContext;return U::Code::OK;};
    auto wrong=approval;++wrong.peer.pid;
    assert(!B::openChannelLease(leftChannel,wrong,current,stop,clock));
    auto clientLease=B::openChannelLease(leftChannel,approval,current,stop,clock);
    assert(clientLease&&!B::openChannelLease(leftChannel,approval,current,stop,clock));
    U::Code served=U::Code::BackendUnavailable;
    std::thread worker([&]{@autoreleasepool{
        FixtureOwnApp::Fixture host;auto context=host.registry->context();
        auto lease=B::openChannelLease(rightChannel,{context,rightChannel->peer(),rightChannel->identity(),deadline,B::Side::Server},
            [&](U::Context &c){c=context;return U::Code::OK;},stop,clock);
        assert(lease);
        auto session=host.open();assert(session);
        R::DeclaredFields field;field.token=host.buttonToken;field.visible=U::Proof::Verified;
        field.label={true,"Tiếng Việt"};field.value={true,""};
        served=B::serveOne(*lease,IO::posixOps(),rightChannel->fd(),[&](const B::Request &request){
            return B::respond(*session,request,context,{field},S::nativeMatcher(request.selector));
        });
        assert(host.publicReads==1&&host.privateReads==0);
    }});
    B::Request request;request.nonce=456;request.op=B::Op::Find;request.selector.text="TIẾNG VIỆT";request.selector.mode=S::Mode::Exact;
    const auto result=B::exchange(*clientLease,IO::posixOps(),leftChannel->fd(),request);
    worker.join();
    assert(served==U::Code::OK&&result.code==U::Code::OK&&result.state==B::State::Present&&result.rows.size()==1);
    assert(result.rows[0].role==U::Role::Button&&result.complete);
    std::puts("UI broker actual Unix socket + kernel peer + scoped fixture Unicode query PASS (same process, simulated app consent; no device authorization).");
    twoProcesses(argv[0]);
}return 0;}
