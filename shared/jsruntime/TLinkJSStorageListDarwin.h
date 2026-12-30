#pragma once
#import <Foundation/Foundation.h>
#include "TLinkJSStorageListCore.h"
#include "../TLinkNativeBudget.h"
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <functional>
#include <sys/stat.h>
#include <unistd.h>

namespace TLinkJSSDK { namespace Storage { namespace Listing {
using Guard=std::function<NSString *()>;
using NameCheck=std::function<bool(NSString *)>;
inline NSDictionary *failure(NSString *code){
    if(![code isKindOfClass:NSString.class]||![@[@"invalid_argument",@"permission_denied",@"context_changed",
        @"backend_unavailable",@"output_limit",@"timeout",@"cancelled",@"not_found",@"busy",@"owner_mismatch",
        @"license_required",@"unsupported",@"expired"] containsObject:code])code=@"backend_unavailable";
    return @{@"ok":@NO,@"code":code,@"error":@"Storage observation unavailable",@"retryable":@NO};
}
inline Stamp stamp(const struct stat &value){
    Stamp out;
    out.device=uint64_t(value.st_dev);out.inode=uint64_t(value.st_ino);out.mode=uint64_t(value.st_mode);
    out.links=uint64_t(value.st_nlink);out.nonnegativeSize=value.st_size>=0;
    out.size=out.nonnegativeSize?uint64_t(value.st_size):0;
    out.mtimeSec=int64_t(value.st_mtimespec.tv_sec);out.mtimeNs=int64_t(value.st_mtimespec.tv_nsec);
    out.ctimeSec=int64_t(value.st_ctimespec.tv_sec);out.ctimeNs=int64_t(value.st_ctimespec.tv_nsec);
    out.kind=S_ISREG(value.st_mode)?Kind::File:S_ISDIR(value.st_mode)?Kind::Directory:Kind::Invalid;
    return out;
}
inline NSString *openCode(int error){
    return error==ENOENT?@"not_found":error==EACCES||error==EPERM?@"permission_denied":
        error==ELOOP||error==ENOTDIR?@"invalid_argument":@"backend_unavailable";
}
class FD {
    int fd_;
public:
    explicit FD(int fd):fd_(fd){}
    ~FD(){if(fd_>=0)::close(fd_);}
    int get()const{return fd_;}
    int release(){const int fd=fd_;fd_=-1;return fd;}
    FD(const FD &)=delete;FD &operator=(const FD &)=delete;
};
class DirectoryWalk {
    struct Node {int fd=-1;Stamp initial;std::string name;};
    std::vector<Node> nodes_;
public:
    ~DirectoryWalk(){for(const auto &node:nodes_)if(node.fd>=0)::close(node.fd);}
    DirectoryWalk()=default;
    DirectoryWalk(const DirectoryWalk &)=delete;DirectoryWalk &operator=(const DirectoryWalk &)=delete;
    int leaf()const{return nodes_.empty()?-1:nodes_.back().fd;}
    uint64_t device()const{return nodes_.empty()?0:nodes_[0].initial.device;}
    NSString *rejoin(const Guard &stop)const{
        if(!stop||nodes_.size()<2)return @"context_changed";
        for(size_t i=0;i<nodes_.size();++i){
            if(NSString *code=stop())return code;
            const auto &node=nodes_[i];struct stat opened{},named{};
            if(fstat(node.fd,&opened)!=0||!same(node.initial,stamp(opened)))return @"context_changed";
            if(i&&(fstatat(nodes_[i-1].fd,node.name.c_str(),&named,AT_SYMLINK_NOFOLLOW)!=0||
                !same(node.initial,stamp(named))))return @"context_changed";
        }
        return nil;
    }
    NSString *open(int trustedRoot,NSArray<NSString *> *parts,const Guard &stop){
        if(!stop)return @"cancelled";
        if(!parts.count||parts.count>65||![parts.firstObject isEqual:@"storage"])return @"invalid_argument";
        nodes_.reserve(parts.count+1);
        if(NSString *code=stop())return code;
        FD root(fcntl(trustedRoot,F_DUPFD_CLOEXEC,0));
        struct stat initial{};
        if(root.get()<0||fstat(root.get(),&initial)!=0)return @"backend_unavailable";
        const auto anchor=stamp(initial);
        if(!anchor.valid()||anchor.kind!=Kind::Directory)return @"context_changed";
        nodes_.push_back({root.get(),anchor,{}});(void)root.release();
        for(NSString *part in parts){
            if(NSString *code=stop())return code;
            if(![part isKindOfClass:NSString.class]||[part rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location!=NSNotFound)return @"invalid_argument";
            const char *name=part.fileSystemRepresentation;if(!name)return @"invalid_argument";
            std::string component(name);
            if(!validName(component))return @"invalid_argument";
            struct stat named{},opened{};
            if(fstatat(leaf(),component.c_str(),&named,AT_SYMLINK_NOFOLLOW)!=0)return openCode(errno);
            const auto first=stamp(named);
            if(first.kind!=Kind::Directory||!first.valid())return @"invalid_argument";
            if(first.device!=device())return @"permission_denied";
            FD child(openat(leaf(),component.c_str(),O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW));
            if(child.get()<0)return openCode(errno);
            if(fstat(child.get(),&opened)!=0||!same(first,stamp(opened)))return @"context_changed";
            nodes_.push_back({child.get(),first,std::move(component)});(void)child.release();
        }
        return rejoin(stop);
    }
};
class DirectoryReader {
    DIR *stream_=nullptr;
public:
    explicit DirectoryReader(int fd){
        FD copy(fcntl(fd,F_DUPFD_CLOEXEC,0));
        if(copy.get()>=0){stream_=fdopendir(copy.get());if(stream_)(void)copy.release();}
    }
    ~DirectoryReader(){if(stream_)closedir(stream_);}
    DIR *get()const{return stream_;}
    DirectoryReader(const DirectoryReader &)=delete;DirectoryReader &operator=(const DirectoryReader &)=delete;
};
inline NSString *stringName(const std::string &name){
    if(!validName(name))return nil;
    NSString *value=[[NSString alloc] initWithBytes:name.data() length:name.size() encoding:NSUTF8StringEncoding];
    NSData *reencoded=[value dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    return value&&reencoded.length==name.size()&&std::memcmp(reencoded.bytes,name.data(),name.size())==0?value:nil;
}
inline NSString *entriesRejoin(const DirectoryWalk &walk,const Entries &entries,const Guard &stop){
    if(NSString *code=walk.rejoin(stop))return code;
    for(const auto &entry:entries.rows()){
        if(NSString *code=stop())return code;
        struct stat current{};
        if(fstatat(walk.leaf(),entry.name.c_str(),&current,AT_SYMLINK_NOFOLLOW)!=0||!same(entry.stamp,stamp(current)))return @"context_changed";
    }
    return walk.rejoin(stop);
}
// Trusted caller validates each component and every full child path using the
// existing storage policy. Only the managed storage directory is admitted.
// No file is opened/read, no recursive descent; only fstatat metadata for names.
inline NSDictionary *listDirectory(int root,NSArray<NSString *> *parts,size_t limit,
    const Guard &stop,const NameCheck &eligible){
    @autoreleasepool{@try{try{
        if(limit<1||limit>MaxLimit||!eligible)return failure(@"invalid_argument");
        if(!stop)return failure(@"cancelled");
        DirectoryWalk walk;
        if(NSString *code=walk.open(root,parts,stop))return failure(code);
        DirectoryReader reader(walk.leaf());
        if(!reader.get())return failure(@"backend_unavailable");
        Entries entries;unsigned dots=0;
        for(;;){
            if(NSString *code=stop())return failure(code);
            errno=0;const struct dirent *item=readdir(reader.get());
            if(!item){if(errno!=0)return failure(@"backend_unavailable");break;}
            const size_t length=strnlen(item->d_name,sizeof(item->d_name));
            if(!length||length>=sizeof(item->d_name)||length!=item->d_namlen)return failure(@"context_changed");
            std::string name(item->d_name,length);
            if(name=="."||name==".."){const unsigned bit=name=="."?1u:2u;if(dots&bit)return failure(@"context_changed");dots|=bit;continue;}
            if(entries.total()>=MaxEntries)return failure(@"output_limit");
            if(reserved(name))return failure(@"context_changed");
            NSString *value=stringName(name);
            if(!value||!eligible(value))return failure(@"invalid_argument");
            struct stat named{};
            if(fstatat(walk.leaf(),name.c_str(),&named,AT_SYMLINK_NOFOLLOW)!=0)return failure(@"context_changed");
            const auto initial=stamp(named);
            if(initial.kind==Kind::Invalid)return failure(@"invalid_argument");
            if(!initial.valid()||initial.device!=walk.device())return failure(@"permission_denied");
            if(!item->d_ino||uint64_t(item->d_ino)!=initial.inode)return failure(@"context_changed");
            const auto result=entries.add({std::move(name),initial});
            if(result!=Add::Accepted)return failure(result==Add::Limit?@"output_limit":@"context_changed");
        }
        if(entries.sort()!=Add::Accepted)return failure(@"context_changed");
        if(NSString *code=entriesRejoin(walk,entries,stop))return failure(code);
        NSMutableArray *result=[NSMutableArray arrayWithCapacity:entries.returned(limit)];
        for(size_t i=0;i<entries.returned(limit);++i){
            if(NSString *code=stop())return failure(code);
            const auto &entry=entries.rows()[i];NSString *name=stringName(entry.name);
            if(!name||!eligible(name))return failure(@"context_changed");
            id size=NSNull.null;
            if(entry.stamp.kind==Kind::File){
                const auto bytes=std::to_string(entry.stamp.size);
                size=[NSString stringWithUTF8String:bytes.c_str()];if(!size)return failure(@"backend_unavailable");
            }
            [result addObject:@{@"name":name,@"kind":entry.stamp.kind==Kind::File?@"file":@"directory",@"sizeBytes":size}];
        }
        NSDictionary *value=@{@"schema":@"storage_list_v2",@"entries":[result copy],@"totalCount":@(entries.total()),
            @"truncated":@(entries.truncated(limit)),@"atomic":@NO,@"deviceQualified":@NO};
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":value};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        const auto budget=TLinkCurrentNativeBudget();
        if(!encoded||encoded.length>MaxReplyBytes||(budget&&!budget->outputAllowed(encoded.length)))return failure(@"output_limit");
        // All named observations (including omitted rows) still match after
        // boxing and encoding, while the exact directory chain stays held.
        // No caller callback after the last full rejoin: it could mutate
        // the very storage we just checked. Check caller once before it;
        // only the native cancellation/deadline/output budget is polled
        // during the final exact metadata pass.
        if(NSString *code=stop())return failure(code);
        const Guard budgetOnly=[budget]()->NSString *{
            switch(budget?budget->reason():TLinkNativeStop::None){
                case TLinkNativeStop::Cancelled:return @"cancelled";case TLinkNativeStop::Deadline:return @"timeout";
                case TLinkNativeStop::OutputLimit:return @"output_limit";case TLinkNativeStop::None:return nil;
            }return @"cancelled";
        };
        if(NSString *code=entriesRejoin(walk,entries,budgetOnly))return failure(code);
        if(NSString *code=budgetOnly())return failure(code);
        return reply;
    }catch(...){return failure(@"backend_unavailable");}}
    @catch(__unused NSException *exception){return failure(@"backend_unavailable");}}
}
}}}
