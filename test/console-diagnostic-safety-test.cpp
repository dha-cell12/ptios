#include <algorithm>
#include <cassert>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <utility>
#include <vector>

struct Configuration {
    int first=3,second=4,writeResult=0,messageResult=0,lineResult=0;
    bool main=true,closeFails=false;
};
struct Trace {
    std::vector<std::string> paths,bytes;
    std::vector<int> flags,modes,written,closed;
    std::string calls;
    unsigned messages=0,lines=0;
    std::string orderedCalls()const{
        std::string result;
        // C/C++ do not specify argument evaluation order for the PID and
        // main-thread providers within the same snprintf call.
        for(const char call:calls){if(call!='P'&&call!='M')result+=call;}
        return result;
    }
    bool operator==(const Trace &other)const{
        return paths==other.paths&&bytes==other.bytes&&flags==other.flags&&modes==other.modes&&
            written==other.written&&closed==other.closed&&orderedCalls()==other.orderedCalls()&&
            std::count(calls.begin(),calls.end(),'P')==std::count(other.calls.begin(),other.calls.end(),'P')&&
            std::count(calls.begin(),calls.end(),'M')==std::count(other.calls.begin(),other.calls.end(),'M')&&
            messages==other.messages&&lines==other.lines;
    }
};
static Configuration configuration;
static Trace trace;
static int fixtureOpen(const char *path,int flags,int mode){
    trace.calls+='O';trace.paths.emplace_back(path);trace.flags.push_back(flags);trace.modes.push_back(mode);
    assert(trace.paths.size()<=2);
    return trace.paths.size()==1?configuration.first:configuration.second;
}
static std::ptrdiff_t fixtureWrite(int fd,const void *data,size_t count){
    assert(fd>=0&&count<=2559);
    trace.calls+='W';trace.written.push_back(fd);trace.bytes.emplace_back(static_cast<const char *>(data),count);
    return configuration.writeResult==1?-1:configuration.writeResult==2?0:configuration.writeResult==3?1:std::ptrdiff_t(count);
}
static int fixtureClose(int fd){trace.calls+='C';trace.closed.push_back(fd);return configuration.closeFails?-1:0;}
static uint64_t fixtureClock(){trace.calls+='T';return UINT64_MAX;}
static int fixtureThreadId(void *,uint64_t *out){trace.calls+='I';*out=UINT64_MAX-1;return 0;}
static int fixturePID(){trace.calls+='P';return 12345;}
static bool fixtureIsMainThread(){trace.calls+='M';return configuration.main;}
static int fixtureVsnprintf(char *out,size_t length,const char *format,va_list arguments){
    trace.calls+='V';++trace.messages;
    if(configuration.messageResult)return -1;
    return std::vsnprintf(out,length,format,arguments);
}
static int fixtureSnprintf(char *out,size_t length,const char *format,...){
    trace.calls+='S';++trace.lines;va_list arguments;va_start(arguments,format);
    const int result=std::vsnprintf(out,length,format,arguments);va_end(arguments);
    return configuration.lineResult?configuration.lineResult:result;
}
#define open fixtureOpen
#define write fixtureWrite
#define close fixtureClose
#define mach_absolute_time fixtureClock
#define pthread_threadid_np fixtureThreadId
#define getpid fixturePID
#define vsnprintf fixtureVsnprintf
#define snprintf fixtureSnprintf
#ifndef MIN
#define MIN(a,b) ((a)<(b)?(a):(b))
#endif
#include "CurrentTweakDiagnostic.inc"
#include "PriorTweakDiagnostic.inc"
#include "CurrentAppDiagnostic.inc"
#include "PriorAppDiagnostic.inc"
#undef open
#undef write
#undef close
#undef mach_absolute_time
#undef pthread_threadid_np
#undef getpid
#undef vsnprintf
#undef snprintf
#undef MIN

using Diagnostic=void (*)(const char *,const char *,...);
static Trace invoke(Diagnostic function,const Configuration &config,unsigned kind,const std::string &payload){
    configuration=config;trace=Trace{};
    const char *checkpoint=kind%4==0?nullptr:kind%4==1?"":"Z";
    switch(kind%5){
        case 0:function(checkpoint,"plain");break;
        case 1:function(checkpoint,"value=%d text=%s %%",-123,payload.c_str());break;
        case 2:function(checkpoint,"%s",payload.c_str());break;
        case 3:function(checkpoint,"%llu %lld %.3f %08x",static_cast<unsigned long long>(UINT64_MAX),-987654321LL,1.23456,0xabcdefU);break;
        default:function(checkpoint,"a%cb%s",0,payload.c_str());break;
    }
    return trace;
}
static void pairCase(const Configuration &config,unsigned kind,const std::string &payload){
    for(const auto &pair:{std::pair<Diagnostic,Diagnostic>{CurrentTweakDiagnostic,PriorTweakDiagnostic},
                         std::pair<Diagnostic,Diagnostic>{CurrentAppDiagnostic,PriorAppDiagnostic}}){
        const Trace actual=invoke(pair.first,config,kind,payload),before=invoke(pair.second,config,kind,payload);
        assert(actual==before);
        for(size_t n=0;n<actual.paths.size();++n){
            assert(actual.flags[n]==(O_WRONLY|O_CREAT|O_APPEND)&&actual.modes[n]==0644);
            assert(actual.paths[n]==(n?"/tmp/tlinkauto-js-diagnostic.log":"/var/mobile/Library/Logs/tlinkauto-js-diagnostic.log"));
        }
        if(config.first<0&&config.second<0){
            assert(actual.calls=="OO"&&actual.messages==0&&actual.lines==0&&actual.closed.empty());
        }else{
            const int fd=config.first<0?config.second:config.first;
            assert(actual.closed==std::vector<int>{fd});
            assert(actual.messages==1&&actual.lines==1&&actual.written.size()<=1);
            assert(std::count(actual.calls.begin(),actual.calls.end(),'P')==1&&std::count(actual.calls.begin(),actual.calls.end(),'M')==1);
            if(config.lineResult<0){assert(actual.bytes.empty());}
        }
    }
}
int main(){
    const size_t lengths[]={0,1,2046,2047,2048,2559,2560,16384};
    for(unsigned n=0;n<1000;++n){
        Configuration config;
        config.first=n%4==0?-1:n%4==1?0:37;
        config.second=n%7==0?-1:41;
        config.writeResult=int(n%4);config.messageResult=n%11==0?1:0;
        config.lineResult=n%13==0?-1:n%13==1?5000:0;
        config.main=n%2==0;config.closeFails=n%3==0;
        std::string payload(lengths[n%8],char('a'+n%26));
        if(n%9==0)payload="Unicode: \xe1\xba\xa3nh;\xe6\xb5\x8b\xe8\xaf\x95";
        pairCase(config,n,payload);
    }
    Configuration config;
    const Trace tweak=invoke(CurrentTweakDiagnostic,config,2,"hello"),app=invoke(CurrentAppDiagnostic,config,2,"hello");
    assert(tweak.bytes.size()==1&&tweak.bytes[0].find("[Z] pid=12345")!=std::string::npos);
    assert(app.bytes.size()==1&&app.bytes[0].find("[APP][Z] pid=12345")!=std::string::npos);
    config.lineResult=5000;
    const Trace capped=invoke(CurrentTweakDiagnostic,config,2,std::string(16384,'x'));
    assert(capped.bytes.size()==1&&capped.bytes[0].size()==2559);
    // A missing destination must return before touching the format/arguments.
    configuration.first=configuration.second=-1;trace=Trace{};
    CurrentTweakDiagnostic(nullptr,nullptr);assert(trace.calls=="OO");
    trace=Trace{};CurrentAppDiagnostic(nullptr,nullptr);assert(trace.calls=="OO");
    std::puts("Diagnostic common body passed: 2000 frozen full-byte/IO traces, app/tweak prefixes, fallback/fd-zero, varargs/Unicode/NUL/truncation, formatter/short-write/close faults and refusal before formatting.");
}
