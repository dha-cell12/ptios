#include "../shared/TLinkDiagnosticCrashPolicy.h"
#include <cassert>
#include <cstdio>
#include <new>
#include <string>
#include <stdexcept>
#include <thread>
#include <vector>
#ifndef _WIN32
#include "../shared/TLinkDiagnosticCrashFiles.h"
#include <cstdlib>
#endif
using namespace TLinkDiagnosticCrash;
static bool json(const std::string &text){return boundedJSON(reinterpret_cast<const uint8_t *>(text.data()),text.size());}
static void policies(){
    Options defaults;assert(defaults.valid());
    for(size_t bad:{size_t(0),size_t(33),SIZE_MAX}){Options value;value.reports=bad;assert(!value.valid());}
    for(unsigned n=0;n<100000;++n){
        const std::string tail=std::to_string(n)+".ips";
        for(const char *p:{"StreamControl","streamd","TLinkTestHost"})assert(std::string(process((std::string(p)+"-"+tail).c_str()))==p);
        assert(!process(("OtherApp-"+tail).c_str()));assert(!process(("../streamd-"+tail).c_str()));
        assert(!process(("streamdOther-"+tail).c_str()));
        Work work;const size_t limit=n%1024;assert(work.admit(limit,limit));assert(!work.admit(1,limit)&&work.bytes==limit);
    }
    for(const char *name:{"streamd.ips","streamd-.ips","streamd-1.crash","streamd-1.ips/../x","/streamd-1.ips","streamd-1.ips.synced","streamd-1%2f.ips","streamd-ế.ips"})assert(!process(name));
    const char *id="01234567-89ab-cdef-0123-456789ABCDEF";assert(identifier(id));
    for(const char *bad:{"","../x","0123456789ab-cdef-0123-456789abcdef","01234567-89ab-cdef-0123-456789abcdeg"})assert(!identifier(bad));
    assert(fresh(100,100)&&fresh(100,60099)&&!fresh(100,60100)&&!fresh(100,99));
    assert(fresh(UINT64_MAX-1,UINT64_MAX)&&!fresh(UINT64_MAX,0));
    Work saturated;saturated.bytes=SIZE_MAX-2;assert(saturated.admit(2,SIZE_MAX)&&saturated.bytes==SIZE_MAX);assert(!saturated.admit(1,SIZE_MAX));
    assert(json("{}")&&json("{\"secret\":\"x\\\"{[]}\"}\n{\"procName\":\"streamd\"}"));
    assert(!json("{")&&!json("{}{}{}")&&!json("{\"x\":\"unterminated"));
    assert(json(std::string(32,'[')+"0"+std::string(32,']')));
    assert(!json(std::string(33,'[')+"0"+std::string(33,']')));
    assert(!json(std::string(MaxInput+1,' ')+"{}"));
    std::string many="[";for(unsigned n=0;n<17000;++n)many+="0,";many+="0]";assert(!json(many));
}
static void concurrency(){
    {Admission a,b,c;assert(a&&b&&!c&&pending()==2);}assert(!pending());
    try{Admission a;throw std::runtime_error("allocation unwind");}catch(...){}assert(!pending());
    std::vector<std::thread> workers;
    for(unsigned n=0;n<8;++n)workers.emplace_back([]{for(unsigned i=0;i<10000;++i){Admission a;assert(pending()<=2);}});
    for(auto &worker:workers)worker.join();assert(!pending());
}
#ifndef _WIN32
static void files(){
#ifdef __APPLE__
    char path[]="/private/tmp/ptios-crash-files-XXXXXX";
#else
    char path[]="/tmp/ptios-crash-files-XXXXXX";
#endif
    assert(::mkdtemp(path));File root(directory(path));assert(root.get()>=0);
    const char *name="streamd-1.ips",*link="streamd-2.ips";const std::string text="{\"procName\":\"streamd\"}";
    const auto create=[&]{File file(::openat(root.get(),name,O_CREAT|O_TRUNC|O_WRONLY,0600));assert(file.get()>=0);
        assert(::write(file.get(),text.data(),text.size())==ssize_t(text.size()));};create();
    Work work;std::vector<uint8_t> bytes;struct stat identityInfo{};
    const auto readOne=[&](const char *leaf,const struct stat *expected=nullptr){work={};bytes.clear();
        return read(root.get(),leaf,4096,work,4096,[]{return false;},bytes,identityInfo,expected);};
    assert(!readOne(name)&&std::string(bytes.begin(),bytes.end())==text);const auto held=identityInfo;
    assert(readOne("../outside"));
    assert(::symlinkat(name,root.get(),link)==0&&readOne(link));assert(::unlinkat(root.get(),link,0)==0);
    assert(::linkat(root.get(),name,root.get(),link,0)==0&&readOne(name));assert(::unlinkat(root.get(),link,0)==0);
    assert(::mkfifoat(root.get(),link,0600)==0&&readOne(link));assert(::unlinkat(root.get(),link,0)==0);
    assert(::mkdirat(root.get(),link,0700)==0&&readOne(link));assert(::unlinkat(root.get(),link,AT_REMOVEDIR)==0);
    assert(::renameat(root.get(),name,root.get(),"saved")==0);create();assert(readOne(name,&held));
    assert(::unlinkat(root.get(),"saved",0)==0);
    unsigned calls=0;work={};
    const char *changed=read(root.get(),name,4096,work,4096,[&]{if(++calls==2){assert(::unlinkat(root.get(),name,0)==0);create();}return false;},bytes,identityInfo);
    assert(changed&&std::string(changed)=="crash_report_changed");
    calls=0;work={};
    changed=read(root.get(),name,4096,work,4096,[&]{if(++calls==2){File file(::openat(root.get(),name,O_WRONLY|O_TRUNC));assert(file.get()>=0);}return false;},bytes,identityInfo);
    assert(changed&&std::string(changed)=="crash_report_changed");
    create();work={};assert(read(root.get(),name,4096,work,4096,[]{return true;},bytes,identityInfo));
    const auto descriptors=[](){unsigned count=0;for(int fd=0;fd<256;++fd)if(::fcntl(fd,F_GETFD)>=0)++count;return count;};
    const unsigned before=descriptors();
    for(unsigned attempt=0;attempt<64;++attempt){calls=0;work={};try{
        (void)read(root.get(),name,4096,work,4096,[&]{if(++calls==2)throw std::bad_alloc();return false;},bytes,identityInfo);
        assert(false);
    }catch(const std::bad_alloc &){}assert(descriptors()==before);}
    assert(::symlinkat(path,root.get(),"redirect")==0);
    assert(directory((std::string(path)+"/redirect").c_str())<0);assert(::unlinkat(root.get(),"redirect",0)==0);
    assert(::unlinkat(root.get(),name,0)==0);assert(::rmdir(path)==0);
    puts("L2c POSIX passed: real no-follow directory/file descriptors, hardlink/FIFO/directory refusal, selection replacement, read-time replacement/truncation and cancellation.");
}
#endif
int main(){policies();concurrency();
#ifndef _WIN32
    files();
#endif
    puts("L2c portable passed: strict owned basename/opaque ID/TTL, 100k scope and byte bounds, JSON structural caps, throw unwind and 80k concurrent admissions; zero final admissions.");
}
