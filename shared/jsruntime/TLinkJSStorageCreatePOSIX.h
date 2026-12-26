#pragma once
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#include <cerrno>
#include <cstdint>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace TLinkJSStorageCreatePOSIX {
inline bool identity(const struct stat &a,const struct stat &b){return a.st_dev==b.st_dev&&a.st_ino==b.st_ino;}
inline bool contentStamp(const struct stat &a,const struct stat &b){
#if defined(__APPLE__)
    return a.st_size==b.st_size&&a.st_mtimespec.tv_sec==b.st_mtimespec.tv_sec&&a.st_mtimespec.tv_nsec==b.st_mtimespec.tv_nsec&&
        a.st_ctimespec.tv_sec==b.st_ctimespec.tv_sec&&a.st_ctimespec.tv_nsec==b.st_ctimespec.tv_nsec;
#else
    return a.st_size==b.st_size&&a.st_mtime==b.st_mtime&&a.st_ctime==b.st_ctime;
#endif
}
inline bool eligibleOwner(uid_t &owner){
#if defined(__APPLE__) && TARGET_OS_IPHONE
    owner=501;const uid_t effective=geteuid();return effective==0||effective==owner;
#elif defined(__APPLE__) && TARGET_OS_OSX
    owner=geteuid();return true;
#else
    owner=0;return false;
#endif
}
inline bool directory(const struct stat &s,dev_t device,uid_t owner){
    if(!S_ISDIR(s.st_mode)||s.st_dev!=device||s.st_uid!=owner||(s.st_mode&S_IWOTH))return false;
#if defined(__APPLE__) && TARGET_OS_IPHONE
    // Existing TS setup intentionally uses mobile:mobile (501:501), 0775.
    return !(s.st_mode&S_IWGRP)||s.st_gid==501;
#else
    return !(s.st_mode&S_IWGRP);
#endif
}
inline bool stage(const struct stat &s,dev_t device,uid_t owner){
    return S_ISREG(s.st_mode)&&s.st_dev==device&&s.st_uid==owner&&s.st_nlink==1&&
        (s.st_mode&0777)==0600;
}
inline int publish(int directoryFD,const char *source,const char *destination){
#if defined(__APPLE__) && defined(RENAME_EXCL)
    return renameatx_np(directoryFD,source,directoryFD,destination,RENAME_EXCL);
#else
    (void)directoryFD;(void)source;(void)destination;errno=ENOTSUP;return -1;
#endif
}
inline bool supported(){
#if defined(__APPLE__) && defined(RENAME_EXCL)
    return true;
#else
    return false;
#endif
}
inline bool unsupported(int error){return error==ENOTSUP||error==EOPNOTSUPP||error==ENOSYS||error==EINVAL;}

// Stage identity is established from its newly opened FD, not just its name.
// No operation ever removes the destination. A substituted stage is left alone.
class Stage {
    const int directory_;
    const char *name_;
    int fd_=-1;
    bool owned_=false;
    bool committed_=false;
    struct stat identity_{};
public:
    Stage(int directoryFD,const char *name):directory_(directoryFD),name_(name){}
    ~Stage(){cleanup();if(fd_>=0)close(fd_);}
    Stage(const Stage &)=delete;Stage &operator=(const Stage &)=delete;
    int fd()const{return fd_;}
    bool open(){
        fd_=openat(directory_,name_,O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC,0600);
        if(fd_<0)return false;
        if(fstat(fd_,&identity_)!=0||!S_ISREG(identity_.st_mode)||identity_.st_nlink!=1)return false;
        owned_=true;return true;
    }
    bool verified(const char *name,dev_t device,uid_t owner,size_t bytes,struct stat *stamp=nullptr) const{
        struct stat opened{},named{};
        const bool valid=(owned_||committed_)&&fstat(fd_,&opened)==0&&fstatat(directory_,name,&named,AT_SYMLINK_NOFOLLOW)==0&&
            stage(opened,device,owner)&&stage(named,device,owner)&&identity(opened,identity_)&&identity(opened,named)&&contentStamp(opened,named)&&
            opened.st_size>=0&&static_cast<uint64_t>(opened.st_size)==bytes;
        if(valid&&stamp)*stamp=opened;
        return valid;
    }
    void committed(){committed_=true;owned_=false;}
    bool cleanup(){
        if(committed_)return true;
        if(!owned_)return fd_<0;
        struct stat named{};
        if(fstatat(directory_,name_,&named,AT_SYMLINK_NOFOLLOW)!=0){
            if(errno==ENOENT){owned_=false;return true;}return false;
        }
        if(!S_ISREG(named.st_mode)||!identity(named,identity_)||named.st_nlink!=1)return false;
        if(unlinkat(directory_,name_,0)!=0)return false;
        owned_=false;return true;
    }
};
}
