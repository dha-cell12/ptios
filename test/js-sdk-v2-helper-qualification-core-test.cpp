#include "../shared/jsruntime/TLinkJSHelperV2Qualification.h"
#include <cassert>
#include <iostream>
using namespace TLinkJSSDK::HelperQualification;
int main(){
    const std::string id="01234567-89AB-CDEF-AB12-3456789ABCDE";
    const Identity identity{id,"12345678-89AB-CDEF-AB12-3456789ABCDE", "23456789-89AB-CDEF-AB12-3456789ABCDE"};
    assert(identity.valid()&&uuid(id));assert(!uuid("../helper.log")&&!uuid("G1234567-89AB-CDEF-AB12-3456789ABCDE"));
    assert(CaseCount==5&&knownCase("Runtime")&&knownCase("StorageRead")&&knownCase("StorageHandle")&&knownCase("SystemInfo")&&knownCase("Wait"));
    assert(!knownCase("StorageCreate")&&!knownCase("Touch")&&!knownCase("../Runtime")&&!caseName(CaseCount));
    unsigned n=99;assert(repeatCount("1",n)&&n==1&&repeatCount("20",n)&&n==20);
    for(const char *bad:{"","0","01","21","-1","+2","1.2","2 ","99999999", "1e1"})assert(!repeatCount(bad,n)&&n==20);
    Snapshot s; s.identity=identity;s.parsed=true;s.worker=true;s.state="starting";
    assert(observe(identity,s)==Decision::Pending);
    s.state="running";assert(observe(identity,s)==Decision::Pending);
    s.state="completed";s.exitReason="normal";assert(observe(identity,s)==Decision::Pending);
    s.worker=false;assert(observe(identity,s)==Decision::Completed);
    auto bad=s;bad.identity.run=id;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.identity.session=id;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.identity.helper=identity.run;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.parsed=false;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.pending=true;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.rpc=1;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.rpcFailed=1;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.blocked=1;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.revocations=1;assert(observe(identity,bad)==Decision::Rejected);assert(observe(identity,bad,1)==Decision::Completed);
    bad=s;bad.openHandles=1;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.heartbeat=true;assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.exitReason="timeout";assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.lastError="exception";assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.state="failed";assert(observe(identity,bad)==Decision::Rejected);
    bad=s;bad.state="running";assert(observe(identity,bad)==Decision::Rejected);
    const std::string date="[2026-12-27 10:00:00 +0000]",prefix=date+"["+identity.run+"]";
    const std::string first=date+" helper run "+identity.run+" started\n";
    const std::string info=prefix+"[info] SDK v2 info\n",pass=prefix+"[log] "+marker("Runtime",identity.run)+"\n",
        last=prefix+"[summary] {\"state\":\"completed\"}\n";
    std::string out;assert(logEvidence("Runtime",identity.run,first+info+pass+last,out)&&out=="{\"state\":\"completed\"}");
    auto no=[&](const std::string &log){assert(!logEvidence("Runtime",identity.run,log,out));};
    no(info+pass+last);no(first+pass);no(first+last);no(first+pass+pass+last);
    no(first+pass+info+last);no(first+pass+last+info);no(first+pass+last.substr(0,last.size()-1));
    no(first+prefix+"[log] prefix "+marker("Runtime",identity.run)+"\n"+last);
    no(first+prefix+"[log] "+marker("Wait",identity.run)+"\n"+last);
    no(first+prefix+"[log] "+marker("Runtime",identity.session)+"\n"+last);
    no(first+prefix+"[error] failure\n"+pass+last);
    no(first+prefix+"[log] [SDK_V2_TEST_FAIL] Runtime\n"+pass+last);
    no(first+date+"["+id+"][log] "+marker("Runtime",identity.run)+"\n"+last);
    no(first+std::string(MaxLogBytes,'a')+pass+last);
    no(first+std::string(1,'\0')+pass+last);
    std::cout<<"SDK v2 helper qualification exact case/identity/status/retired worker/run-log policy PASS (portable).\n";
}
