#ifndef TLINK_HISTORY_ELAPSED_POSIX_H
#define TLINK_HISTORY_ELAPSED_POSIX_H
#include "TLinkHistoryElapsedProof.h"
#if defined(__APPLE__)
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/xattr.h>
#include <unistd.h>
namespace TLinkHistoryElapsedPOSIX {
using namespace TLinkHistoryElapsedProof;
inline const char *attribute(){return "com.tlinkauto.history.elapsed.v1";}
struct FD {
    int value;
    explicit FD(int fd):value(fd){}
    ~FD(){if(value>=0){const int fd=value;value=-1;close(fd);}}
    FD(const FD&)=delete;FD &operator=(const FD&)=delete;
};
inline Boot boot(){
    static const Boot value=[] {
        Boot result{};char text[37]{};size_t count=sizeof(text);
        if(sysctlbyname("kern.bootsessionuuid",text,&count,nullptr,0)==0&&count==sizeof(text)&&text[36]==0)
            parseBoot(text,36,result);
        return result;
    }();
    return value;
}
inline bool owner(const struct stat &s){return (s.st_uid==geteuid()||s.st_uid==501)&&(s.st_mode&022)==0;}
inline bool same(const struct stat &a,const struct stat &b){
    return a.st_dev==b.st_dev&&a.st_ino==b.st_ino&&a.st_mode==b.st_mode&&a.st_uid==b.st_uid&&
        a.st_gid==b.st_gid&&a.st_nlink==b.st_nlink&&a.st_size==b.st_size&&
        a.st_mtimespec.tv_sec==b.st_mtimespec.tv_sec&&a.st_mtimespec.tv_nsec==b.st_mtimespec.tv_nsec;
}
inline bool bound(int directory,const char *path,const char *leaf,int fd,const struct stat &opened,const struct stat &root){
    struct stat current{},namedRoot{},named{};
    return fstat(fd,&current)==0&&same(opened,current)&&lstat(path,&namedRoot)==0&&
        namedRoot.st_dev==root.st_dev&&namedRoot.st_ino==root.st_ino&&S_ISDIR(namedRoot.st_mode)&&owner(namedRoot)&&
        fstatat(directory,leaf,&named,AT_SYMLINK_NOFOLLOW)==0&&same(opened,named);
}
// The history transaction holds its existing stable flock. Only the expected direct record is eligible.
inline bool access(const char *path,const char *id,uint64_t wall,uint64_t mono,const Boot &identity,bool store,uint64_t &out){
    const size_t length=idLength(id);
    if(!path||!length||!bootValid(identity)||mono==UINT64_MAX)return false;
    char leaf[IDLimit+6]{};std::memcpy(leaf,id,length);std::memcpy(leaf+length,".json",6);
    FD directory(open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));struct stat root{};
    if(directory.value<0||fstat(directory.value,&root)!=0||!S_ISDIR(root.st_mode)||!owner(root))return false;
    FD record(openat(directory.value,leaf,(store?O_RDWR:O_RDONLY)|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));struct stat opened{};
    if(record.value<0||fstat(record.value,&opened)!=0||!S_ISREG(opened.st_mode)||opened.st_nlink!=1||!owner(opened)||
       opened.st_size<0||(uint64_t)opened.st_size>32U*1024U*1024U||!bound(directory.value,path,leaf,record.value,opened,root))return false;
    if(store){
        Wire wire{};
        if(!encode(wire,identity,id,wall,mono,(uint64_t)opened.st_dev,(uint64_t)opened.st_ino))return false;
        return fsetxattr(record.value,attribute(),wire.data(),wire.size(),0,0)==0&&
            bound(directory.value,path,leaf,record.value,opened,root);
    }
    std::array<uint8_t,Bytes+1> wire{};
    const ssize_t count=fgetxattr(record.value,attribute(),wire.data(),wire.size(),0,0);
    uint64_t result=0;
    if(count!=(ssize_t)Bytes||!duration(wire.data(),(size_t)count,identity,id,wall,mono,
       (uint64_t)opened.st_dev,(uint64_t)opened.st_ino,result)||!bound(directory.value,path,leaf,record.value,opened,root))return false;
    out=result;return true;
}
inline bool store(const char *path,const char *id,uint64_t wall,uint64_t mono,const Boot &identity){
    uint64_t ignored=0;return access(path,id,wall,mono,identity,true,ignored);
}
inline bool load(const char *path,const char *id,uint64_t wall,uint64_t mono,const Boot &identity,uint64_t &out){
    return access(path,id,wall,mono,identity,false,out);
}
}
#endif
#endif
