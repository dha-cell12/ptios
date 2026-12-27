#pragma once
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CommonCrypto/CommonDigest.h>
#include "../../shared/TLinkRecordedReplay.h"
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace TLinkRecordedArtifact {
constexpr size_t MaxRawBytes=TLinkRecordedReplay::MaxRawBytes,MaxMetadataBytes=4096;
constexpr const char *ManagedScripts="/private/var/mobile/Library/TLinkauto/scripts";
constexpr const char *ManagedRecording="/private/var/mobile/Library/TLinkauto/scripts/recording";
constexpr const char *PublicRecording="/var/mobile/Library/TLinkauto/scripts/recording";
inline bool validStem(const std::string &s){
    if(s.size()!=49||s[12]!='-')return false;
    for(size_t i=0;i<12;++i)if(s[i]<'0'||s[i]>'9')return false;
    for(size_t i=0;i<36;++i){
        const char c=s[i+13];
        if(i==8||i==13||i==18||i==23){if(c!='-')return false;}
        else if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    }
    return true;
}
inline bool ascii(NSString *value,std::string &out){
    if(![value isKindOfClass:NSString.class]||![value length]||[value length]>4096)return false;
    NSData *bytes=[value dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:NO];
    if(!bytes||bytes.length!=value.length||memchr(bytes.bytes,0,bytes.length))return false;
    out.assign(static_cast<const char *>(bytes.bytes),bytes.length);return true;
}
inline NSString *string(const std::string &value){return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding];}
inline bool validDimensions(int w,int h,size_t events){
    return TLinkRecordedReplay::dimensions(w,h)&&events>0&&events<=TLinkRecordedReplay::MaxEvents;
}
inline bool validDigest(const std::string &digest){
    if(digest.size()!=64)return false;
    for(char c:digest)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    return true;
}
inline bool rawDigest(NSData *raw,std::string &out){
    if(!raw||!raw.length||raw.length>MaxRawBytes)return false;
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    if(!CC_SHA256(raw.bytes,static_cast<CC_LONG>(raw.length),digest))return false;
    const char hex[]="0123456789abcdef";std::string encoded;encoded.reserve(64);
    for(unsigned char value:digest){encoded+=hex[value>>4];encoded+=hex[value&15];}
    out=std::move(encoded);return true;
}
inline NSData *manifestData(const std::string &stem,int w,int h,size_t events,const std::string &digest){
    if(!validStem(stem)||!validDimensions(w,h,events)||!validDigest(digest))return nil;
    NSString *name=string(stem);
    NSString *json=[NSString stringWithFormat:
        @"{\"kind\":\"recording\",\"recordingFormat\":\"ptios_recorded_raw_v1\",\"name\":\"%@\",\"entry\":\"%@.raw\",\"raw\":\"%@.raw\",\"state\":\"complete\",\"screenWidth\":%d,\"screenHeight\":%d,\"eventCount\":%llu,\"rawSHA256\":\"%@\"}\n",
        name,name,name,w,h,(unsigned long long)events,string(digest)];
    return [json dataUsingEncoding:NSUTF8StringEncoding];
}
inline NSData *infoData(const std::string &stem){
    if(!validStem(stem))return nil;
    NSString *xml=[NSString stringWithFormat:
        @"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\"><dict><key>Entry</key><string>%@.raw</string><key>FrontApp</key><string></string><key>Orientation</key><string>1</string><key>RecordingStatus</key><string>complete</string></dict></plist>\n",string(stem)];
    return [xml dataUsingEncoding:NSUTF8StringEncoding];
}
namespace Private {
inline bool same(const struct stat&a,const struct stat&b){return a.st_dev==b.st_dev&&a.st_ino==b.st_ino;}
inline bool metadata(const struct stat&a,const struct stat&b){
    return same(a,b)&&a.st_uid==b.st_uid&&a.st_gid==b.st_gid&&a.st_mode==b.st_mode&&a.st_nlink==b.st_nlink;
}
inline bool stamp(const struct stat&a,const struct stat&b){
    return metadata(a,b)&&a.st_size==b.st_size&&a.st_mtimespec.tv_sec==b.st_mtimespec.tv_sec&&a.st_mtimespec.tv_nsec==b.st_mtimespec.tv_nsec&&
        a.st_ctimespec.tv_sec==b.st_ctimespec.tv_sec&&a.st_ctimespec.tv_nsec==b.st_ctimespec.tv_nsec;
}
class FD {
    int fd_=-1;
public:
    FD()=default;explicit FD(int fd):fd_(fd){}~FD(){if(fd_>=0)::close(fd_);}
    FD(const FD&)=delete;FD&operator=(const FD&)=delete;
    FD(FD&&o)noexcept:fd_(o.fd_){o.fd_=-1;}
    FD&operator=(FD&&o)noexcept{if(this!=&o){if(fd_>=0)::close(fd_);fd_=o.fd_;o.fd_=-1;}return *this;}
    int get()const{return fd_;}explicit operator bool()const{return fd_>=0;}
    bool close(){if(fd_<0)return false;const int fd=fd_;fd_=-1;return ::close(fd)==0;}
};
inline bool named(int parent,const std::string &name,struct stat &s){return fstatat(parent,name.c_str(),&s,AT_SYMLINK_NOFOLLOW)==0;}
inline bool clean(const std::string &name){return !name.empty()&&name!="."&&name!=".."&&name.size()<=255&&name.find('/')==std::string::npos;}
inline bool dir(const struct stat&s,dev_t dev,uid_t owner,gid_t group){
    return S_ISDIR(s.st_mode)&&s.st_dev==dev&&s.st_uid==owner&&!(s.st_mode&S_IWOTH)&&(!(s.st_mode&S_IWGRP)||s.st_gid==group);
}
inline bool file(const struct stat&s,dev_t dev,uid_t owner,gid_t group){
    const mode_t mode=s.st_mode&07777;
    // Existing local task44 permission repair uses mobile:mobile / 0664.
    return S_ISREG(s.st_mode)&&s.st_dev==dev&&s.st_uid==owner&&s.st_gid==group&&s.st_nlink==1&&
        (mode==0600||mode==0644||mode==0664);
}
inline bool own(int fd,uid_t owner,gid_t group,mode_t mode){
    struct stat st{};return !fstat(fd,&st)&&((st.st_uid==owner&&st.st_gid==group)||!fchown(fd,owner,group))&&!fchmod(fd,mode);
}
struct Node {std::string name;FD fd;struct stat state{};};
class Chain {
    std::vector<Node> nodes_;
public:
    int fd()const{return nodes_.back().fd.get();}
    const struct stat& leaf()const{return nodes_.back().state;}
    bool join()const{
        if(nodes_.empty())return false;
        for(size_t i=0;i<nodes_.size();++i){
            const auto &n=nodes_[i];struct stat held{},entry{};
            if(fstat(n.fd.get(),&held)||!S_ISDIR(held.st_mode)||!same(held,n.state)||held.st_uid!=n.state.st_uid||held.st_gid!=n.state.st_gid||held.st_mode!=n.state.st_mode)return false;
            if(i==0){if(lstat("/",&entry))return false;}
            else if(!named(nodes_[i-1].fd.get(),n.name,entry))return false;
            if(!S_ISDIR(entry.st_mode)||!same(entry,held)||entry.st_uid!=held.st_uid||entry.st_gid!=held.st_gid||entry.st_mode!=held.st_mode)return false;
        }
        return true;
    }
    bool add(const std::string &name){
        if(nodes_.empty()||!clean(name)||nodes_.size()>=64)return false;
        Node node;node.name=name;struct stat first{},last{};
        if(!named(fd(),name,first)||!S_ISDIR(first.st_mode))return false;
        node.fd=FD(openat(fd(),name.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW));
        if(!node.fd||fstat(node.fd.get(),&node.state)||!S_ISDIR(node.state.st_mode)||!same(first,node.state)||
            !named(fd(),name,last)||!same(last,node.state))return false;
        nodes_.push_back(std::move(node));return join();
    }
    bool open(const std::string &path){
        if(path.size()<2||path.size()>4096||path.front()!='/'||path.back()=='/'||path.find('\0')!=std::string::npos)return false;
        Node root;root.fd=FD(::open("/",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW));
        if(!root.fd||fstat(root.fd.get(),&root.state)||!S_ISDIR(root.state.st_mode))return false;
        nodes_.push_back(std::move(root));
        for(size_t at=1;at<path.size();){
            const size_t end=path.find('/',at);if(!add(path.substr(at,end==std::string::npos?end:end-at)))return false;
            if(end==std::string::npos)break;
            at=end+1;
        }
        return join();
    }
    bool managedScripts(uid_t owner,gid_t group)const{
        if(nodes_.size()<3||nodes_.back().name!="scripts"||nodes_[nodes_.size()-2].name!="TLinkauto")return false;
        return dir(leaf(),leaf().st_dev,owner,group)&&dir(nodes_[nodes_.size()-2].state,leaf().st_dev,owner,group);
    }
};
inline bool emptyDirectory(int fd){
    const int copy=dup(fd);if(copy<0)return false;
    DIR *directory=fdopendir(copy);if(!directory){::close(copy);return false;}
    bool empty=true;
    for(;;){
        errno=0;dirent *entry=readdir(directory);
        if(!entry){if(errno)empty=false;break;}
        if(strcmp(entry->d_name,".")&&strcmp(entry->d_name,"..")){empty=false;break;}
    }
    if(closedir(directory))empty=false;
    return empty;
}
inline bool makeDir(int parent,const std::string &name,uid_t owner,gid_t group){
    if(mkdirat(parent,name.c_str(),0700))return false;
    struct stat first{},held{},last{};
    if(!named(parent,name,first)||!S_ISDIR(first.st_mode)||first.st_uid!=geteuid())return false;
    FD fd(openat(parent,name.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
    return fd&&fstat(fd.get(),&held)==0&&same(held,first)&&emptyDirectory(fd.get())&&
        named(parent,name,last)&&metadata(held,last)&&own(fd.get(),owner,group,0700)&&
        !fstat(fd.get(),&held)&&named(parent,name,last)&&metadata(held,last);
}
inline bool openRecording(Chain &chain,const std::string &scripts,uid_t owner,gid_t group,bool create){
    if(!chain.open(scripts)||!chain.managedScripts(owner,group))return false;
    const dev_t dev=chain.leaf().st_dev;
    struct stat existing{};
    if(!named(chain.fd(),"recording",existing)){
        if(errno!=ENOENT||!create||!chain.join()||!makeDir(chain.fd(),"recording",owner,group))return false;
    }
    return chain.add("recording")&&dir(chain.leaf(),dev,owner,group)&&chain.join();
}
inline bool openBundle(Chain &chain,const std::string &scripts,const std::string &stem,uid_t owner,gid_t group,bool create){
    if(!validStem(stem)||!openRecording(chain,scripts,owner,group,create))return false;
    const dev_t dev=chain.leaf().st_dev;const std::string name=stem+".tl";
    if(create&&(!chain.join()||!makeDir(chain.fd(),name,owner,group)))return false;
    return chain.add(name)&&dir(chain.leaf(),dev,owner,group)&&chain.join();
}
inline bool writeAll(int fd,const unsigned char *bytes,size_t n){
    size_t at=0;while(at<n){
        const ssize_t amount=::write(fd,bytes+at,std::min(size_t(4096),n-at));
        if(amount<0&&errno==EINTR)continue;
        if(amount<=0)return false;
        at+=size_t(amount);
    }return true;
}
inline bool openNew(const Chain &chain,const std::string &name,uid_t owner,gid_t group,FD &fd,struct stat &state){
    if(!chain.join()||!clean(name))return false;
    fd=FD(openat(chain.fd(),name.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC,0600));
    struct stat first{},last{};
    return fd&&fstat(fd.get(),&first)==0&&S_ISREG(first.st_mode)&&first.st_uid==geteuid()&&first.st_nlink==1&&
        own(fd.get(),owner,group,0600)&&fstat(fd.get(),&state)==0&&
        same(first,state)&&file(state,chain.leaf().st_dev,owner,group)&&named(chain.fd(),name,last)&&stamp(state,last)&&chain.join();
}
inline bool metadataPublish(const Chain &chain,const std::string &stage,const std::string &name,uid_t owner,gid_t group,NSData *bytes){
    if(!bytes||!bytes.length||bytes.length>MaxMetadataBytes)return false;
    FD fd;struct stat state{},written{},entry{};
    if(!openNew(chain,stage,owner,group,fd,state)||!writeAll(fd.get(),static_cast<const unsigned char *>(bytes.bytes),bytes.length)||
        fstat(fd.get(),&written)||!same(state,written)||!file(written,chain.leaf().st_dev,owner,group)||written.st_size!=static_cast<off_t>(bytes.length)||
        !fd.close()||!chain.join()||!named(chain.fd(),stage,entry)||!stamp(entry,written))return false;
#if defined(RENAME_EXCL)
    if(renameatx_np(chain.fd(),stage.c_str(),chain.fd(),name.c_str(),RENAME_EXCL))return false;
    return chain.join()&&named(chain.fd(),name,entry)&&same(entry,written)&&file(entry,chain.leaf().st_dev,owner,group)&&entry.st_size==written.st_size;
#else
    (void)name;return false;
#endif
}
struct Snapshot {struct stat state{};NSData *__strong data=nil;};
inline bool readFile(const Chain &chain,const std::string &name,size_t limit,uid_t owner,gid_t group,Snapshot &out){
    struct stat first{},held{},after{},entry{};
    if(!chain.join()||!named(chain.fd(),name,first)||!file(first,chain.leaf().st_dev,owner,group)||first.st_size<=0||
        uint64_t(first.st_size)>limit)return false;
    FD fd(openat(chain.fd(),name.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));
    if(!fd||fstat(fd.get(),&held)||!stamp(first,held))return false;
    std::vector<unsigned char> bytes(size_t(held.st_size));size_t at=0;
    while(at<bytes.size()){
        const ssize_t n=::read(fd.get(),bytes.data()+at,std::min(size_t(4096),bytes.size()-at));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return false;
        at+=size_t(n);
    }
    if(fstat(fd.get(),&after)||!stamp(held,after)||!named(chain.fd(),name,entry)||!stamp(entry,after)||!chain.join())return false;
    NSData *data=[NSData dataWithBytes:bytes.data() length:bytes.size()];if(!data)return false;
    out.state=after;out.data=data;return true;
}
inline bool rejoin(const Chain &chain,const std::string &name,const Snapshot &snapshot){
    struct stat current{};return named(chain.fd(),name,current)&&stamp(current,snapshot.state);
}
inline bool metadataNumber(id value,uint64_t &out){
    if(![value isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID())return false;
    const double d=[value doubleValue];
    if(!(d>=1&&d<=double(MaxRawBytes))||d!=double(uint64_t(d)))return false;out=uint64_t(d);return true;
}
inline bool metadataMatches(const std::string &stem,NSData *manifest,NSData *info,NSData *raw,int &w,int &h,size_t &events){
    if(!manifest||!info)return false;
    id decoded=[NSJSONSerialization JSONObjectWithData:manifest options:0 error:nil];
    if(![decoded isKindOfClass:NSDictionary.class]||[decoded count]!=10)return false;
    uint64_t width=0,height=0,count=0;
    if(!metadataNumber(decoded[@"screenWidth"],width)||!metadataNumber(decoded[@"screenHeight"],height)||!metadataNumber(decoded[@"eventCount"],count)||
        !validDimensions(int(width),int(height),size_t(count)))return false;
    // Byte-identical canonical native metadata rejects duplicate keys, alternate
    // encodings, hidden paths, extra fields and any noncanonical integer.
    std::string digest;if(!rawDigest(raw,digest))return false;
    if(![manifest isEqual:manifestData(stem,int(width),int(height),size_t(count),digest)]||![info isEqual:infoData(stem)])return false;
    w=int(width);h=int(height);events=size_t(count);return true;
}
inline bool readStem(const std::string &scripts,const std::string &stem,uid_t owner,gid_t group,NSData *__strong &raw,int &width,int &height,size_t &eventCount){
    Chain chain;if(!openBundle(chain,scripts,stem,owner,group,false))return false;
    Snapshot manifest,info,data;const std::string rawName=stem+".raw";
    if(!readFile(chain,"manifest.json",MaxMetadataBytes,owner,group,manifest)||
        !readFile(chain,"info.plist",MaxMetadataBytes,owner,group,info)||
        !readFile(chain,rawName,MaxRawBytes,owner,group,data))return false;
    int w=0,h=0;size_t count=0;TLinkRecordedReplay::Plan plan;
    if(!metadataMatches(stem,manifest.data,info.data,data.data,w,h,count)||
        TLinkRecordedReplay::parse(static_cast<const uint8_t *>(data.data.bytes),data.data.length,w,h,count,plan)!=TLinkRecordedReplay::Code::OK||
        !chain.join()||!rejoin(chain,"manifest.json",manifest)||!rejoin(chain,"info.plist",info)||!rejoin(chain,rawName,data)||!chain.join())return false;
    raw=data.data;width=w;height=h;eventCount=count;return true;
}
inline bool selection(NSString *bundlePath,NSString *entryPath,std::string &stem){
    std::string bundle,entry;if(!ascii(bundlePath,bundle)||!ascii(entryPath,entry))return false;
    const auto normalize=[](std::string &path){
        if(path.compare(0,strlen(PublicRecording),PublicRecording)==0)path="/private"+path;
    };
    normalize(bundle);normalize(entry);
    const std::string prefix=std::string(ManagedRecording)+"/";
    if(bundle.compare(0,prefix.size(),prefix)!=0||bundle.size()!=prefix.size()+52||bundle.compare(bundle.size()-3,3,".tl")!=0)return false;
    const std::string name=bundle.substr(prefix.size(),49);
    if(!validStem(name)||entry!=bundle+"/"+name+".raw")return false;
    stem=name;return true;
}
}
class Writer {
    Private::Chain chain_;
    Private::FD raw_;
    struct stat rawState_{};
    std::string stem_;
    uid_t owner_;gid_t group_;
    size_t bytes_=0;
    bool failed_=false,finished_=false;
    Writer(std::string stem,uid_t owner,gid_t group):stem_(std::move(stem)),owner_(owner),group_(group){}
    bool fail(){failed_=true;if(raw_)raw_.close();return false;}
    std::string name()const{return stem_+".raw";}
    bool currentRaw(){
        struct stat held{},entry{};
        return chain_.join()&&raw_&&fstat(raw_.get(),&held)==0&&Private::stamp(held,rawState_)&&
            Private::file(held,chain_.leaf().st_dev,owner_,group_)&&Private::named(chain_.fd(),name(),entry)&&Private::stamp(entry,held);
    }
    static std::unique_ptr<Writer> createAt(const std::string &scripts,const std::string &stem,uid_t owner,gid_t group){
        if(!validStem(stem)||(geteuid()!=0&&geteuid()!=owner))return {};
        std::unique_ptr<Writer> writer(new Writer(stem,owner,group));
        if(!Private::openBundle(writer->chain_,scripts,stem,owner,group,true)||
            !Private::openNew(writer->chain_,writer->name(),owner,group,writer->raw_,writer->rawState_))return {};
        return writer;
    }
public:
    ~Writer()=default;
    Writer(const Writer&)=delete;Writer&operator=(const Writer&)=delete;
#if defined(TLINK_RECORDED_ARTIFACT_TEST)
    static std::unique_ptr<Writer> createForTest(const std::string &scripts,const std::string &stem,uid_t owner,gid_t group){return createAt(scripts,stem,owner,group);}
#endif
    static std::unique_ptr<Writer> create(NSString *stem){
        @try{try{std::string name;if(!ascii(stem,name))return {};return createAt(ManagedScripts,name,501,501);}
        catch(...){return {};}}@catch(NSException *exception){(void)exception;return {};}
    }
    NSString *bundlePath()const{return string(std::string(PublicRecording)+"/"+stem_+".tl");}
    NSString *rawPath()const{return string(std::string(PublicRecording)+"/"+stem_+".tl/"+name());}
    bool append(NSData *chunk){
        @try{try{
            if(failed_||finished_||!chunk||!chunk.length||chunk.length>MaxRawBytes-bytes_||!currentRaw()){
                return fail();
            }
            const size_t count=chunk.length;struct stat updated{},entry{};
            if(!Private::writeAll(raw_.get(),static_cast<const unsigned char *>(chunk.bytes),count)||
                fstat(raw_.get(),&updated)||!Private::same(rawState_,updated)||!Private::file(updated,chain_.leaf().st_dev,owner_,group_)||
                updated.st_size!=static_cast<off_t>(bytes_+count)||!Private::named(chain_.fd(),name(),entry)||!Private::stamp(updated,entry)||!chain_.join()){
                return fail();
            }
            bytes_+=count;rawState_=updated;return true;
        }catch(...){return fail();}}
        @catch(NSException *exception){(void)exception;return fail();}
    }
    bool finish(int width,int height,size_t events){
        @try{try{
            if(failed_||finished_||!bytes_||!validDimensions(width,height,events)||!currentRaw())return fail();
            struct stat entry{};
            if(fsync(raw_.get())||!currentRaw()||!raw_.close()||!chain_.join()||!Private::named(chain_.fd(),name(),entry)||!Private::stamp(entry,rawState_))return fail();
            Private::Snapshot rawSnapshot;TLinkRecordedReplay::Plan plan;
            if(!Private::readFile(chain_,name(),MaxRawBytes,owner_,group_,rawSnapshot)||!Private::stamp(rawSnapshot.state,rawState_)||
                rawSnapshot.data.length!=bytes_||
                TLinkRecordedReplay::parse(static_cast<const uint8_t *>(rawSnapshot.data.bytes),rawSnapshot.data.length,width,height,events,plan)!=TLinkRecordedReplay::Code::OK)
                return fail();
            std::string digest;if(!rawDigest(rawSnapshot.data,digest))return fail();
            NSData *info=infoData(stem_),*manifest=manifestData(stem_,width,height,events,digest);
            if(!Private::metadataPublish(chain_,".recording-info.tmp","info.plist",owner_,group_,info)||
                !chain_.join()||!Private::named(chain_.fd(),name(),entry)||!Private::stamp(entry,rawState_)||
                !Private::metadataPublish(chain_,".recording-manifest.tmp","manifest.json",owner_,group_,manifest)){
                return fail();
            }
            finished_=true;return true;
        }catch(...){return fail();}}
        @catch(NSException *exception){(void)exception;return fail();}
    }
};
inline bool read(NSString *bundlePath,NSString *entryPath,NSData *__strong &raw,int &width,int &height,size_t &eventCount){
    @try{try{
        std::string stem;if(!Private::selection(bundlePath,entryPath,stem))return false;
        return Private::readStem(ManagedScripts,stem,501,501,raw,width,height,eventCount);
    }catch(...){return false;}}
    @catch(NSException *exception){(void)exception;return false;}
}
}
