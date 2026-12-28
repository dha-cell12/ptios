#pragma once
#import <Foundation/Foundation.h>
#import <CommonCrypto/CommonDigest.h>
#include "TLinkManagedTessdataInventory.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

namespace TLinkManagedTessdata {
using Stop=std::function<bool()>;
class FD {
    int value_=-1;
public:
    explicit FD(int value):value_(value){}
    ~FD(){if(value_>=0)::close(value_);}
    FD(const FD &)=delete;FD &operator=(const FD &)=delete;
    int get()const{return value_;}
};
inline Status openStatus(int error){
    if(error==ENOENT)return Status::Missing;
    if(error==ELOOP||error==ENOTDIR)return Status::Corrupt;
    return Status::Unavailable;
}
inline bool unchanged(const struct stat &a,const struct stat &b){
    return a.st_dev==b.st_dev&&a.st_ino==b.st_ino&&a.st_mode==b.st_mode&&a.st_uid==b.st_uid&&a.st_gid==b.st_gid&&
        a.st_nlink==b.st_nlink&&a.st_size==b.st_size&&a.st_mtimespec.tv_sec==b.st_mtimespec.tv_sec&&
        a.st_mtimespec.tv_nsec==b.st_mtimespec.tv_nsec&&a.st_ctimespec.tv_sec==b.st_ctimespec.tv_sec&&
        a.st_ctimespec.tv_nsec==b.st_ctimespec.tv_nsec;
}
inline bool safeDirectory(const struct stat &s){
    return S_ISDIR(s.st_mode)&&!(s.st_mode&(S_IWGRP|S_IWOTH));
}
inline bool safeModel(const struct stat &s,const Model &model){
    return S_ISREG(s.st_mode)&&s.st_nlink==1&&s.st_size>=0&&uint64_t(s.st_size)==model.bytes&&
        !(s.st_mode&(S_IWGRP|S_IWOTH));
}
inline bool sameNamed(int parent,const char *name,const struct stat &snapshot){
    struct stat current={};
    return fstatat(parent,name,&current,AT_SYMLINK_NOFOLLOW)==0&&unchanged(snapshot,current);
}
inline Status verifyFile(int directory,const Model &model,const Stop &stop,struct stat &snapshot){
    if(stop())return Status::Stopped;
    struct stat named={};
    if(fstatat(directory,model.filename,&named,AT_SYMLINK_NOFOLLOW)!=0)return openStatus(errno);
    if(!safeModel(named,model))return Status::Corrupt;
    FD file(openat(directory,model.filename,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));
    if(file.get()<0)return openStatus(errno);
    if(fstat(file.get(),&snapshot)!=0||!safeModel(snapshot,model)||!unchanged(named,snapshot))return Status::Corrupt;
    CC_SHA256_CTX digest;CC_SHA256_Init(&digest);
    std::array<unsigned char,32768> buffer{};
    size_t total=0;unsigned interrupted=0;
    while(total<model.bytes){
        if(stop())return Status::Stopped;
        const size_t want=std::min(buffer.size(),model.bytes-total);
        const ssize_t count=read(file.get(),buffer.data(),want);
        if(count<0&&errno==EINTR&&++interrupted<=16)continue;
        if(count<=0||size_t(count)>want)return Status::Corrupt;
        CC_SHA256_Update(&digest,buffer.data(),CC_LONG(count));total+=size_t(count);
    }
    if(stop())return Status::Stopped;
    unsigned char result[CC_SHA256_DIGEST_LENGTH];CC_SHA256_Final(result,&digest);
    constexpr char hex[]="0123456789abcdef";
    for(size_t i=0;i<sizeof(result);++i){
        if(model.sha256[2*i]!=hex[result[i]>>4]||model.sha256[2*i+1]!=hex[result[i]&15])return Status::Corrupt;
    }
    struct stat after={};
    if(fstat(file.get(),&after)!=0||!unchanged(snapshot,after)||!sameNamed(directory,model.filename,snapshot))return Status::Corrupt;
    return stop()?Status::Stopped:Status::Ready;
}
// The package anchor is host-selected (bootstrap /usr/share/tlinkauto or
// StreamControl.app), never a script-provided path. Realpath is used only on
// this trusted bootstrap anchor (RootHide can legitimately alias it).
// Every child is opened nofollow, bounded and rejoined before returning.
inline Status verify(NSString *packageAnchor,NSString *language,NSString **directory,const Stop &stop){
    if(directory)*directory=nil;
    if(!stop||stop())return Status::Stopped;
    if(![language isKindOfClass:NSString.class])return Status::UnsupportedLanguage;
    NSArray<NSString *> *parts=[language componentsSeparatedByString:@"+"];
    if(!parts.count||parts.count>ModelCount)return Status::UnsupportedLanguage;
    bool selected[ModelCount]={};
    for(NSString *part in parts){
        bool known=false;
        for(size_t i=0;i<ModelCount;++i){
            if([part isEqualToString:[NSString stringWithUTF8String:Models[i].language]]){
                if(selected[i])return Status::UnsupportedLanguage;
                selected[i]=true;known=true;break;
            }
        }
        if(!known)return Status::UnsupportedLanguage;
    }
    if(![packageAnchor isKindOfClass:NSString.class]||![packageAnchor hasPrefix:@"/"])return Status::Unavailable;
    char resolved[PATH_MAX]={};const char *anchorPath=packageAnchor.fileSystemRepresentation;
    if(!anchorPath)return Status::Unavailable;
    if(!realpath(anchorPath,resolved))return openStatus(errno);
    const int flags=O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC;
    FD anchor(open(resolved,flags));if(anchor.get()<0)return openStatus(errno);
    struct stat anchorStamp={},parentStamp={},dataStamp={};
    if(fstat(anchor.get(),&anchorStamp)!=0||!safeDirectory(anchorStamp))return Status::Corrupt;
    FD parent(openat(anchor.get(),"tesseract",flags));if(parent.get()<0)return openStatus(errno);
    if(fstat(parent.get(),&parentStamp)!=0||!safeDirectory(parentStamp)||parentStamp.st_dev!=anchorStamp.st_dev)return Status::Corrupt;
    FD data(openat(parent.get(),"tessdata",flags));if(data.get()<0)return openStatus(errno);
    if(fstat(data.get(),&dataStamp)!=0||!safeDirectory(dataStamp)||dataStamp.st_dev!=parentStamp.st_dev)return Status::Corrupt;
    struct stat files[ModelCount]={};
    for(size_t i=0;i<ModelCount;++i){
        if(!selected[i])continue;
        const Status status=verifyFile(data.get(),Models[i],stop,files[i]);if(status!=Status::Ready)return status;
        if(files[i].st_dev!=dataStamp.st_dev)return Status::Corrupt;
    }
    if(stop())return Status::Stopped;
    struct stat namedAnchor={};
    char joined[PATH_MAX]={};
    if(!realpath(anchorPath,joined)||std::strcmp(resolved,joined)!=0||lstat(resolved,&namedAnchor)!=0||!unchanged(anchorStamp,namedAnchor)||
        !sameNamed(anchor.get(),"tesseract",parentStamp)||!sameNamed(parent.get(),"tessdata",dataStamp))return Status::Corrupt;
    for(size_t i=0;i<ModelCount;++i){
        if(selected[i]&&!sameNamed(data.get(),Models[i].filename,files[i]))return Status::Corrupt;
    }
    if(stop())return Status::Stopped;
    NSString *path=[[NSString alloc] initWithBytes:resolved length:std::strlen(resolved) encoding:NSUTF8StringEncoding];
    if(!path.length)return Status::Unavailable;
    if(directory)*directory=[path stringByAppendingPathComponent:@"tesseract/tessdata"];
    return Status::Ready;
}
}
