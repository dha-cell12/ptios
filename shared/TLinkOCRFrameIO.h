#ifndef TLINK_OCR_FRAME_IO_H
#define TLINK_OCR_FRAME_IO_H
#include "TLinkOCRFrameTransport.h"
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

namespace TLinkOCRFrameTransport {
class File {
    int fd_=-1;
public:
    ~File(){if(fd_>=0)::close(fd_);}
    bool create(){
        char path[]="/tmp/tlink-frame-ocr-XXXXXX";
        int raw=::mkstemp(path);if(raw<0)return false;
        const bool removed=::unlink(path)==0;
        if(!removed){::close(raw);::unlink(path);return false;}
        // Keep spawn sources away from the two fixed child descriptors.
        fd_=::fcntl(raw,F_DUPFD_CLOEXEC,200);::close(raw);return fd_>=0;
    }
    int get()const{return fd_;}
    File()=default;File(const File &)=delete;File &operator=(const File &)=delete;
};
template<class Stop>bool writeAll(int fd,const void *bytes,size_t length,Stop stop){
    const auto p=static_cast<const uint8_t *>(bytes);size_t done=0;
    while(done<length){
        if(stop())return false;
        const size_t request=std::min<size_t>(65536,length-done);
        const ssize_t n=::write(fd,p+done,request);
        if(n<0&&errno==EINTR)continue;
        if(n<=0||size_t(n)>request)return false;
        done+=size_t(n);
    }
    return !stop();
}
template<class Stop>bool readAll(int fd,void *bytes,size_t length,uint64_t offset,Stop stop){
    auto p=static_cast<uint8_t *>(bytes);size_t done=0;
    while(done<length){
        if(stop())return false;
        const size_t request=std::min<size_t>(65536,length-done);
        const ssize_t n=::pread(fd,p+done,request,off_t(offset+done));
        if(n<0&&errno==EINTR)continue;
        if(n<=0||size_t(n)>request)return false;
        done+=size_t(n);
    }
    return !stop();
}
inline bool size(int fd,uint64_t maximum,uint64_t &bytes){
    struct stat info={};
    if(::fstat(fd,&info)!=0||!S_ISREG(info.st_mode)||info.st_nlink!=0||info.st_size<0||uint64_t(info.st_size)>maximum)return false;
    bytes=uint64_t(info.st_size);return true;
}
}
#endif
