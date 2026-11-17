#include "../shared/TLinkHistoryElapsedPOSIX.h"
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <string>
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
using namespace TLinkHistoryElapsedProof;
namespace P=TLinkHistoryElapsedPOSIX;
static Boot identity(){Boot value{};value[0]=1;return value;}
static void create(const std::string &path){int fd=open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);assert(fd>=0);assert(write(fd,"{}",2)==2);assert(close(fd)==0);}
static bool load(const char *path,const Boot &boot=identity()){uint64_t out=999;const bool ok=P::load(path,"run",10000,350,boot,out);assert(ok?out==250:out==999);return ok;}
int main(int argc,char **argv){
    assert(argc==2||argc==3);
    if(argc==3){assert(std::string(argv[2])=="child");assert(load(argv[1]));return 0;}
    const std::string root=std::string(argv[1])+"/elapsed-proof";assert(mkdir(root.c_str(),0700)==0);
    const std::string path=root+"/run.json",alias=root+"/alias.json";
    create(path);assert(!load(root.c_str()));
    assert(P::store(root.c_str(),"run",10000,100,identity()));assert(load(root.c_str()));
    char *args[]={argv[0],const_cast<char *>(root.c_str()),const_cast<char *>("child"),nullptr};
    pid_t child=-1;assert(posix_spawn(&child,argv[0],nullptr,nullptr,args,environ)==0);
    int status=0;pid_t waited;do{waited=waitpid(child,&status,0);}while(waited<0&&errno==EINTR);
    assert(waited==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
    Boot different=identity();different[1]=1;assert(!load(root.c_str(),different));
    uint64_t out=99;assert(!P::load(root.c_str(),"run",9999,350,identity(),out)&&out==99);
    assert(!P::load(root.c_str(),"run",10000,99,identity(),out));
    assert(!P::store(root.c_str(),"../run",10000,100,identity()));
    int fd=open(path.c_str(),O_RDWR);assert(fd>=0);
    std::array<uint8_t,Bytes+1> bytes{};assert(fgetxattr(fd,P::attribute(),bytes.data(),bytes.size(),0,0)==(ssize_t)Bytes);
    assert(fsetxattr(fd,P::attribute(),bytes.data(),Bytes+1,0,0)==0);assert(!load(root.c_str()));
    assert(fsetxattr(fd,P::attribute(),bytes.data(),Bytes-1,0,0)==0);assert(!load(root.c_str()));
    bytes[0]^=1;assert(fsetxattr(fd,P::attribute(),bytes.data(),Bytes,0,0)==0);assert(!load(root.c_str()));bytes[0]^=1;
    assert(close(fd)==0);assert(P::store(root.c_str(),"run",10000,100,identity()));
    assert(link(path.c_str(),alias.c_str())==0);assert(!load(root.c_str()));assert(!P::store(root.c_str(),"run",10000,100,identity()));assert(unlink(alias.c_str())==0);
    assert(chmod(path.c_str(),0666)==0);assert(!load(root.c_str()));assert(chmod(path.c_str(),0600)==0);
    assert(rename(path.c_str(),alias.c_str())==0);assert(symlink(alias.c_str(),path.c_str())==0);assert(!load(root.c_str()));assert(unlink(path.c_str())==0);
    create(path);fd=open(path.c_str(),O_RDWR);assert(fd>=0); // Same bytes copied to a replacement inode are stale.
    assert(fsetxattr(fd,P::attribute(),bytes.data(),Bytes,0,0)==0);assert(close(fd)==0);assert(!load(root.c_str()));
    assert(unlink(path.c_str())==0);assert(mkfifo(path.c_str(),0600)==0);assert(!load(root.c_str()));assert(unlink(path.c_str())==0);
    assert(mkdir(path.c_str(),0700)==0);assert(!load(root.c_str()));assert(rmdir(path.c_str())==0);
    assert(symlink(root.c_str(),(root+"-link").c_str())==0);assert(!load((root+"-link").c_str()));assert(unlink((root+"-link").c_str())==0);
    assert(unlink(alias.c_str())==0);assert(rmdir(root.c_str())==0);
    puts("History elapsed POSIX passed: real xattr and independent exec reader, corrupt/oversize/missing/boot/start/clock/inode refusal, path/symlink/FIFO/directory/hardlink/mode fences and cleanup.");
}
