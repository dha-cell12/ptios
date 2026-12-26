#ifndef TLINK_DIAGNOSTIC_CRASH_FILES_H
#define TLINK_DIAGNOSTIC_CRASH_FILES_H
#include "TLinkDiagnosticCrashPolicy.h"
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string>
#include <vector>
namespace TLinkDiagnosticCrash {
class File {
    int value_;
public:
    explicit File(int value=-1):value_(value){}
    ~File(){reset(-1);}
    int get()const{return value_;}
    int release(){const int v=value_;value_=-1;return v;}
    void reset(int value){const int saved=errno;if(value_>=0)::close(value_);value_=value;errno=saved;}
    File(const File &)=delete;File &operator=(const File &)=delete;
};
inline bool sameDirectory(const struct stat &a,const struct stat &b){return S_ISDIR(a.st_mode)&&S_ISDIR(b.st_mode)&&a.st_dev==b.st_dev&&a.st_ino==b.st_ino;}
inline bool sameFile(const struct stat &a,const struct stat &b){
#ifdef __APPLE__
    const bool times=a.st_mtimespec.tv_sec==b.st_mtimespec.tv_sec&&a.st_mtimespec.tv_nsec==b.st_mtimespec.tv_nsec&&
        a.st_ctimespec.tv_sec==b.st_ctimespec.tv_sec&&a.st_ctimespec.tv_nsec==b.st_ctimespec.tv_nsec;
#else
    const bool times=a.st_mtim.tv_sec==b.st_mtim.tv_sec&&a.st_mtim.tv_nsec==b.st_mtim.tv_nsec&&
        a.st_ctim.tv_sec==b.st_ctim.tv_sec&&a.st_ctim.tv_nsec==b.st_ctim.tv_nsec;
#endif
    return S_ISREG(a.st_mode)&&S_ISREG(b.st_mode)&&a.st_nlink==1&&b.st_nlink==1&&a.st_dev==b.st_dev&&a.st_ino==b.st_ino&&
        a.st_size==b.st_size&&a.st_uid==b.st_uid&&a.st_mode==b.st_mode&&times;
}
// Only a compiled-in trusted path reaches this helper in production. Every
// component is opened relative to the previous descriptor, never via realpath.
inline int directory(const char *path){
    if(!path||path[0]!='/'){errno=EINVAL;return -1;}
    File current(::open("/",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));if(current.get()<0)return -1;
    std::string text(path);size_t start=1;
    while(start<text.size()){
        const size_t end=text.find('/',start);const std::string component=text.substr(start,end==std::string::npos?end:end-start);
        if(component.empty()||component=="."||component==".."){errno=EINVAL;return -1;}
        const int next=::openat(current.get(),component.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(next<0)return -1;
        current.reset(next);if(end==std::string::npos)return current.release();start=end+1;
    }
    return current.release();
}
inline bool identity(int root,const char *name,const struct stat &expected){
    struct stat current{};return process(name)&&::fstatat(root,name,&current,AT_SYMLINK_NOFOLLOW)==0&&sameFile(expected,current);
}
template<class Stop>const char *read(int root,const char *name,size_t limit,Work &work,size_t total,Stop stop,
    std::vector<uint8_t> &bytes,struct stat &observed,const struct stat *expected=nullptr){
    if(!process(name))return "crash_invalid_selection";
    if(stop())return "crash_cancelled";
    struct stat initial{};
    if(::fstatat(root,name,&initial,AT_SYMLINK_NOFOLLOW)!=0)return "crash_report_unavailable";
    if(!S_ISREG(initial.st_mode)||initial.st_nlink!=1)return "crash_unsafe_file";
    if(initial.st_size<=0)return "crash_invalid_report";
    if(uint64_t(initial.st_size)>limit)return "crash_report_too_large";
    if(expected&&!sameFile(initial,*expected))return "crash_report_changed";
    if(!work.admit(size_t(initial.st_size),total))return "crash_read_budget";
    File file(::openat(root,name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));if(file.get()<0)return "crash_report_unavailable";
    if(::fstat(file.get(),&observed)!=0||!sameFile(initial,observed))return "crash_report_changed";
    bytes.resize(size_t(observed.st_size));size_t offset=0;
    while(offset<bytes.size()){
        if(stop())return "crash_cancelled";
        const size_t count=std::min<size_t>(4096,bytes.size()-offset);
        const ssize_t n=::read(file.get(),bytes.data()+offset,count);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return "crash_report_changed";offset+=size_t(n);
    }
    struct stat afterRead{};
    if(stop())return "crash_cancelled";
    if(::fstat(file.get(),&afterRead)!=0||!sameFile(observed,afterRead)||!identity(root,name,afterRead))return "crash_report_changed";
    return nullptr;
}
}
#endif
