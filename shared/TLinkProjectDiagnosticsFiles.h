#ifndef TLINK_PROJECT_DIAGNOSTICS_FILES_H
#define TLINK_PROJECT_DIAGNOSTICS_FILES_H
#include "TLinkProjectDiagnostics.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace TLinkProjectDiagnostics {
class FD {
    int value_=-1;
public:
    explicit FD(int v=-1):value_(v){}
    ~FD(){if(value_>=0)::close(value_);}
    int get()const{return value_;}
    void set(int v){if(value_>=0)::close(value_);value_=v;}
    FD(const FD &)=delete;FD &operator=(const FD &)=delete;
};
class DirectoryStream {
    DIR *value_=nullptr;
public:
    explicit DirectoryStream(int fd){
        const int duplicate=::fcntl(fd,F_DUPFD_CLOEXEC,0);
        if(duplicate>=0){value_=::fdopendir(duplicate);if(!value_)::close(duplicate);}
    }
    ~DirectoryStream(){if(value_)::closedir(value_);}
    DIR *get()const{return value_;}
    DirectoryStream(const DirectoryStream &)=delete;DirectoryStream &operator=(const DirectoryStream &)=delete;
};
inline bool sameTimes(const struct stat &a,const struct stat &b){
#ifdef __APPLE__
    return a.st_mtimespec.tv_sec==b.st_mtimespec.tv_sec&&a.st_mtimespec.tv_nsec==b.st_mtimespec.tv_nsec&&
        a.st_ctimespec.tv_sec==b.st_ctimespec.tv_sec&&a.st_ctimespec.tv_nsec==b.st_ctimespec.tv_nsec;
#else
    return a.st_mtim.tv_sec==b.st_mtim.tv_sec&&a.st_mtim.tv_nsec==b.st_mtim.tv_nsec&&
        a.st_ctim.tv_sec==b.st_ctim.tv_sec&&a.st_ctim.tv_nsec==b.st_ctim.tv_nsec;
#endif
}
inline bool sameDirectory(const struct stat &a,const struct stat &b,bool times){
    return S_ISDIR(a.st_mode)&&S_ISDIR(b.st_mode)&&a.st_dev==b.st_dev&&a.st_ino==b.st_ino&&
        a.st_mode==b.st_mode&&a.st_uid==b.st_uid&&a.st_gid==b.st_gid&&(!times||sameTimes(a,b));
}
inline bool sameEntry(const struct stat &a,const struct stat &b){
    return a.st_dev==b.st_dev&&a.st_ino==b.st_ino&&a.st_mode==b.st_mode&&a.st_uid==b.st_uid&&a.st_gid==b.st_gid&&
        a.st_nlink==b.st_nlink&&a.st_size==b.st_size&&sameTimes(a,b);
}
struct Owner {uid_t uid;gid_t gid;};
inline bool owned(const struct stat &s,Owner owner){
    return s.st_uid==owner.uid&&!(s.st_mode&S_IWOTH)&&(!(s.st_mode&S_IWGRP)||s.st_gid==owner.gid);
}
inline bool safeFile(const struct stat &s,Owner owner,dev_t device){
    return S_ISREG(s.st_mode)&&s.st_nlink==1&&s.st_dev==device&&s.st_size>=0&&owned(s,owner);
}
inline bool safeDirectory(const struct stat &s,Owner owner,dev_t device){
    return S_ISDIR(s.st_mode)&&s.st_dev==device&&owned(s,owner);
}
constexpr int DirectoryFlags=O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC;
enum class HookPoint {BeforeChildOpen,BeforePlistOpen,AfterPlistRead,BeforeFinalRecheck};
struct NoHook {void operator()(HookPoint,int,const char *)const{}};
// Retain the anchor and every selected path component. Never follow a link;
// verify each component against its named parent before and after observation.
class Chain {
    static constexpr size_t MaxChain=1+6+MaxComponents;
    std::array<FD,MaxChain> fds_;
    std::array<struct stat,MaxChain> stamps_{};
    std::array<std::string,MaxChain> names_;
    std::array<bool,MaxChain> managed_{};
    size_t used_=0;
public:
    int current()const{return used_?fds_[used_-1].get():-1;}
    dev_t device()const{return used_?stamps_[used_-1].st_dev:0;}
    bool begin(int fd,bool managed,Owner owner){
        if(used_){if(fd>=0)::close(fd);return false;}
        fds_[0].set(fd);if(fd<0||::fstat(fd,&stamps_[0])!=0||!S_ISDIR(stamps_[0].st_mode)||(managed&&!owned(stamps_[0],owner)))return false;
        managed_[0]=managed;used_=1;return true;
    }
    template<class Stop,class Hook>Error append(const std::string &name,bool managed,bool sameVolume,Owner owner,Stop stop,Hook hook){
        if(stop())return Error::Cancelled;
        if(!used_||used_>=MaxChain||!component(name))return Error::InvalidSelection;
        const size_t i=used_;struct stat before{},after{};
        if(::fstatat(current(),name.c_str(),&before,AT_SYMLINK_NOFOLLOW)!=0)return Error::RootUnavailable;
        if(!S_ISDIR(before.st_mode)||(managed&&!owned(before,owner))||(sameVolume&&before.st_dev!=device()))return Error::UnsafeRoot;
        hook(HookPoint::BeforeChildOpen,current(),name.c_str());
        if(stop())return Error::Cancelled;
        fds_[i].set(::openat(current(),name.c_str(),DirectoryFlags));
        if(fds_[i].get()<0||::fstat(fds_[i].get(),&after)!=0||!sameDirectory(before,after,true))return Error::Changed;
        names_[i]=name;stamps_[i]=after;managed_[i]=managed;++used_;return Error::None;
    }
    template<class Stop>bool recheck(Stop stop)const{
        if(!used_)return false;
        for(size_t i=0;i<used_;++i){
            if(stop())return false;
            struct stat opened{},named{};
            if(::fstat(fds_[i].get(),&opened)!=0||!sameDirectory(stamps_[i],opened,managed_[i]))return false;
            if(i&&(::fstatat(fds_[i-1].get(),names_[i].c_str(),&named,AT_SYMLINK_NOFOLLOW)!=0||
                !sameDirectory(stamps_[i],named,managed_[i])))return false;
        }
        return true;
    }
};
template<class Stop,class Hook>Error list(int dir,Owner owner,dev_t device,size_t depth,Counts &counts,Stop stop,Hook hook){
    if(stop())return Error::Cancelled;
    struct stat begin{},end{};
    if(::fstat(dir,&begin)!=0||!safeDirectory(begin,owner,device))return Error::Changed;
    DirectoryStream stream(dir);if(!stream.get())return Error::Unreadable;
    while(!counts.entryLimit){
        if(stop())return Error::Cancelled;
        errno=0;dirent *entry=::readdir(stream.get());
        if(!entry){if(errno)return Error::Unreadable;break;}
        const size_t length=::strnlen(entry->d_name,MaxNameBytes+1);
        if(length==1&&entry->d_name[0]=='.')continue;
        if(length==2&&entry->d_name[0]=='.'&&entry->d_name[1]=='.')continue;
        if(!counts.admit())break;
        counts.maxDepth=std::max(counts.maxDepth,depth);
        if(!length||length>MaxNameBytes){++counts.unsafe;continue;}
        const std::string name(entry->d_name,length);
        if(name.front()=='.'){++counts.hidden;continue;}
        if(!component(name)){++counts.unsafe;continue;}
        struct stat before{},after{};
        if(::fstatat(dir,name.c_str(),&before,AT_SYMLINK_NOFOLLOW)!=0)return Error::Changed;
        if(safeFile(before,owner,device)){
            if(::fstatat(dir,name.c_str(),&after,AT_SYMLINK_NOFOLLOW)!=0||!sameEntry(before,after))return Error::Changed;
            counts.file(uint64_t(before.st_size));
        }else if(safeDirectory(before,owner,device)){
            ++counts.directories;
            if(suffix(name,".tl")||depth>=MaxDepth){
                if(suffix(name,".tl"))++counts.nested;else ++counts.depthSkipped;
                if(::fstatat(dir,name.c_str(),&after,AT_SYMLINK_NOFOLLOW)!=0||!sameDirectory(before,after,true))return Error::Changed;
                continue;
            }
            hook(HookPoint::BeforeChildOpen,dir,name.c_str());if(stop())return Error::Cancelled;
            FD child(::openat(dir,name.c_str(),DirectoryFlags));struct stat opened{};
            if(child.get()<0||::fstat(child.get(),&opened)!=0||!sameDirectory(before,opened,true))return Error::Changed;
            const Error nested=list(child.get(),owner,device,depth+1,counts,stop,hook);
            if(nested!=Error::None)return nested;
            if(::fstat(child.get(),&opened)!=0||::fstatat(dir,name.c_str(),&after,AT_SYMLINK_NOFOLLOW)!=0||
                !sameDirectory(before,opened,true)||!sameDirectory(before,after,true))return Error::Changed;
        }else{
            // Symlinks, hardlinks, devices, FIFOs, sockets and foreign owners
            // are never opened, followed or counted as regular files.
            ++counts.unsafe;
            if(::fstatat(dir,name.c_str(),&after,AT_SYMLINK_NOFOLLOW)!=0||!sameEntry(before,after))return Error::Changed;
        }
    }
    if(stop())return Error::Cancelled;
    if(::fstat(dir,&end)!=0||!sameDirectory(begin,end,true))return Error::Changed;
    return Error::None;
}
struct PlistStamp {bool named=false;struct stat stamp{};};
inline bool verifyPlist(int dir,const PlistStamp &record){
    struct stat current{};const int status=::fstatat(dir,"info.plist",&current,AT_SYMLINK_NOFOLLOW);
    return record.named?status==0&&sameEntry(record.stamp,current):status!=0&&errno==ENOENT;
}
template<class Stop,class Hook,class Check>Error plist(int dir,Owner owner,dev_t device,Plist &out,PlistStamp &record,Stop stop,Hook hook,Check check){
    if(stop())return Error::Cancelled;
    static const char *const name="info.plist";
    struct stat before{},opened{},after{},named{};
    if(::fstatat(dir,name,&before,AT_SYMLINK_NOFOLLOW)!=0){
        if(errno!=ENOENT)return Error::Unreadable;
        out=state(PlistState::Missing);return Error::None;
    }
    record.named=true;record.stamp=before;
    if(!safeFile(before,owner,device)){out=state(PlistState::Unsafe);return Error::None;}
    if(before.st_size<=0){out=state(PlistState::Invalid);return Error::None;}
    if(uint64_t(before.st_size)>MaxPlistBytes){out=state(PlistState::TooLarge);return Error::None;}
    hook(HookPoint::BeforePlistOpen,dir,name);
    if(stop())return Error::Cancelled;
    if(!check())return stop()?Error::Cancelled:Error::Changed;
    FD fd(::openat(dir,name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));
    if(fd.get()<0)return Error::Changed;
    if(::fstat(fd.get(),&opened)!=0||!safeFile(opened,owner,device)||!sameEntry(before,opened))return Error::Changed;
    std::string bytes(size_t(opened.st_size),'\0');size_t offset=0;
    for(unsigned calls=0;offset<bytes.size()&&calls<64;++calls){
        if(stop())return Error::Cancelled;
        const size_t remaining=std::min<size_t>(4096,bytes.size()-offset);
        const ssize_t n=::read(fd.get(),&bytes[offset],remaining);
        if(n<0&&errno==EINTR)continue;
        if(n<=0||size_t(n)>remaining)return Error::Changed;
        offset+=size_t(n);
    }
    if(stop())return Error::Cancelled;
    hook(HookPoint::AfterPlistRead,dir,name);
    if(offset!=bytes.size()||::fstat(fd.get(),&after)!=0||::fstatat(dir,name,&named,AT_SYMLINK_NOFOLLOW)!=0||
        !sameEntry(opened,after)||!sameEntry(opened,named))return Error::Changed;
    if(!check())return stop()?Error::Cancelled:Error::Changed;
    out=parsePlist(bytes);
    if(stop())return Error::Cancelled;
    // Do not publish parsed fields if the named file changes while parsing.
    if(::fstat(fd.get(),&after)!=0||::fstatat(dir,name,&named,AT_SYMLINK_NOFOLLOW)!=0||
        !sameEntry(opened,after)||!sameEntry(opened,named))return Error::Changed;
    return Error::None;
}
inline Result failure(Error error){Result r;r.error=error;return r;}
template<class Stop,class Hook>Result inspectSelected(Chain &chain,const Selection &selection,Owner owner,Stop stop,Hook hook){
    if(!validSelection(selection))return failure(Error::InvalidSelection);
    for(const auto &part:selection.parts){
        const Error e=chain.append(part,true,true,owner,stop,hook);if(e!=Error::None)return failure(e);
    }
    if(!chain.recheck(stop))return failure(stop()?Error::Cancelled:Error::Changed);
    Result result;const auto device=chain.device();
    Error e=list(chain.current(),owner,device,1,result.counts,stop,hook);
    if(e!=Error::None)return failure(e);
    if(!chain.recheck(stop))return failure(stop()?Error::Cancelled:Error::Changed);
    PlistStamp record;
    e=plist(chain.current(),owner,device,result.plist,record,stop,hook,[&]{return chain.recheck(stop);});
    if(e!=Error::None)return failure(e);
    hook(HookPoint::BeforeFinalRecheck,chain.current(),"");
    if(!chain.recheck(stop)||!verifyPlist(chain.current(),record)||!chain.recheck(stop))return failure(stop()?Error::Cancelled:Error::Changed);
    return result;
}
// Production anchor is compiled-in. Only the known /var alias is accepted
// by selected(); it is never opened as a symlink. No privileged fallback.
template<class Stop>Result inspectManaged(const Selection &selection,Stop stop){
    if(!validSelection(selection))return failure(Error::InvalidSelection);
    if(stop())return failure(Error::Cancelled);
    constexpr Owner mobile{501,501};
    if(::geteuid()!=mobile.uid)return failure(Error::UnsafeRoot);
    Chain chain;if(!chain.begin(::open("/",DirectoryFlags),false,mobile))return failure(Error::RootUnavailable);
    const char *const parts[]={"private","var","mobile","Library","TLinkauto","scripts"};
    for(size_t i=0;i<sizeof(parts)/sizeof(parts[0]);++i){
        const Error e=chain.append(parts[i],i>=4,i>=5,mobile,stop,NoHook{});
        if(e!=Error::None)return failure(e);
    }
    return inspectSelected(chain,selection,mobile,stop,NoHook{});
}
}
#endif
