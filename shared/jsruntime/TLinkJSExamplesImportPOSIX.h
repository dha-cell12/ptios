#pragma once
#include "TLinkJSExamplesInventory.h"
#include "TLinkJSExamplesImportPolicy.h"
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace TLinkJSSDK { namespace ExamplesImport {
namespace POSIX {
using Stop=std::function<bool()>;
using Hash=std::function<bool(const unsigned char*,size_t,const char*)>;
inline bool stopped(const Stop &stop){return stop&&stop();}
inline bool same(const struct stat&a,const struct stat&b){return a.st_dev==b.st_dev&&a.st_ino==b.st_ino;}
inline bool stamp(const struct stat&a,const struct stat&b){
#if defined(__APPLE__)
    const bool times=a.st_mtimespec.tv_sec==b.st_mtimespec.tv_sec&&a.st_mtimespec.tv_nsec==b.st_mtimespec.tv_nsec&&
        a.st_ctimespec.tv_sec==b.st_ctimespec.tv_sec&&a.st_ctimespec.tv_nsec==b.st_ctimespec.tv_nsec;
#else
    const bool times=a.st_mtim.tv_sec==b.st_mtim.tv_sec&&a.st_mtim.tv_nsec==b.st_mtim.tv_nsec&&
        a.st_ctim.tv_sec==b.st_ctim.tv_sec&&a.st_ctim.tv_nsec==b.st_ctim.tv_nsec;
#endif
    return same(a,b)&&a.st_size==b.st_size&&a.st_nlink==b.st_nlink&&a.st_uid==b.st_uid&&a.st_gid==b.st_gid&&
        a.st_mode==b.st_mode&&times;
}
class FD {
    int fd_=-1;
public:
    FD()=default;explicit FD(int fd):fd_(fd){}~FD(){if(fd_>=0)::close(fd_);}
    FD(const FD&)=delete;FD& operator=(const FD&)=delete;
    FD(FD&&other)noexcept:fd_(other.fd_){other.fd_=-1;}
    FD& operator=(FD&&other)noexcept{if(this!=&other){if(fd_>=0)::close(fd_);fd_=other.fd_;other.fd_=-1;}return *this;}
    int get()const{return fd_;}explicit operator bool()const{return fd_>=0;}
};
inline FD openDir(int parent,const char *name){return FD(openat(parent,name,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW));}
inline bool named(int parent,const std::string &name,struct stat &out){return fstatat(parent,name.c_str(),&out,AT_SYMLINK_NOFOLLOW)==0;}
inline bool directory(const struct stat&s){return S_ISDIR(s.st_mode);}
inline bool regular(const struct stat&s){return S_ISREG(s.st_mode)&&s.st_nlink==1;}
inline bool cleanName(const std::string&s){return !s.empty()&&s!="."&&s!=".."&&s.size()<=255&&s.find('/')==std::string::npos&&s.find('\0')==std::string::npos;}
struct Node {std::string name; FD fd; struct stat state{};};
class Chain {
    std::vector<Node> nodes_;
public:
    int fd()const{return nodes_.back().fd.get();}
    size_t size()const{return nodes_.size();}
    const struct stat& leaf()const{return nodes_.back().state;}
    bool open(const std::string&path,const Stop&stop){
        if(path.size()<2||path.size()>4096||path.front()!='/'||path.back()=='/'||path.find('\0')!=std::string::npos)return false;
        Node root;root.fd=FD(::open("/",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW));
        if(!root.fd||fstat(root.fd.get(),&root.state)||!directory(root.state))return false;
        nodes_.push_back(std::move(root));
        for(size_t at=1;at<path.size();){
            const size_t end=path.find('/',at);Node n;n.name=path.substr(at,end==std::string::npos?end:end-at);
            if(stopped(stop)||!cleanName(n.name)||nodes_.size()>=64)return false;
            struct stat before{};if(!named(fd(),n.name,before)||!directory(before))return false;
            n.fd=openDir(fd(),n.name.c_str());
            if(!n.fd||fstat(n.fd.get(),&n.state)||!directory(n.state)||!same(before,n.state))return false;
            nodes_.push_back(std::move(n));
            if(end==std::string::npos)break;
            at=end+1;
        }
        return verify(stop);
    }
    bool verify(const Stop&stop)const{
        for(size_t i=0;i<nodes_.size();++i){
            if(stopped(stop))return false;
            const auto&n=nodes_[i];struct stat live{},entry{};
            if(fstat(n.fd.get(),&live)||!directory(live)||!same(live,n.state)||
               live.st_uid!=n.state.st_uid||live.st_gid!=n.state.st_gid||live.st_mode!=n.state.st_mode)return false;
            if(i==0){if(lstat("/",&entry))return false;}
            else if(!named(nodes_[i-1].fd.get(),n.name,entry))return false;
            if(!directory(entry)||!same(live,entry)||live.st_mode!=entry.st_mode||
               live.st_uid!=entry.st_uid||live.st_gid!=entry.st_gid)return false;
        }
        return true;
    }
    bool managed(uid_t owner,gid_t group)const{
        if(size()<3||nodes_.back().name!="scripts"||nodes_[size()-2].name!="TLinkauto")return false;
        for(size_t i=size()-2;i<size();++i){
            const auto&s=nodes_[i].state;
            if(s.st_uid!=owner||s.st_dev!=leaf().st_dev||(s.st_mode&S_IWOTH)||
               ((s.st_mode&S_IWGRP)&&s.st_gid!=group))return false;
        }
        return true;
    }
};
inline bool list(int fd,std::set<std::string>&out){
    FD fresh=openDir(fd,".");if(!fresh)return false;
    const int copy=dup(fresh.get());if(copy<0)return false;
    DIR *d=fdopendir(copy);if(!d){::close(copy);return false;}
    bool ok=true;
    for(;;){errno=0;dirent*entry=readdir(d);if(!entry){ok=errno==0;break;}
        std::string name=entry->d_name;if(name=="."||name=="..")continue;
        // Exact small inventory; do not walk unknown contents.
        if(!cleanName(name)||out.size()>=FileCount+BundleCount||!out.insert(name).second){ok=false;break;}
    }
    if(closedir(d)!=0)ok=false;
    return ok;
}
inline std::pair<std::string,std::string> split(const std::string&p){
    const size_t slash=p.rfind('/');return slash==std::string::npos?std::make_pair(std::string(),p):std::make_pair(p.substr(0,slash),p.substr(slash+1));
}
struct Entry {const Row *row=nullptr;std::vector<unsigned char> data;};
struct Inventory {
    std::map<std::string,std::set<std::string>> dirs;
    std::map<std::string,Entry> files;
    bool load(){
        size_t count=0;const auto*table=rows(count);if(!validInventory()||!table||count!=FileCount)return false;
        size_t total=0;dirs.emplace("",std::set<std::string>());
        for(size_t i=0;i<count;++i){
            const Row&r=table[i];
            if(!r.path||!r.sha256||r.bytes==0||r.bytes>MaxFileBytes||r.bytes>MaxSuiteBytes-total)return false;
            const std::string path=r.path;auto pair=split(path);
            if(!cleanName(pair.second)||!files.emplace(path,Entry{&r,{}}).second)return false;
            total+=r.bytes;dirs[pair.first].insert(pair.second);
            while(!pair.first.empty()){
                pair=split(pair.first);if(!cleanName(pair.second))return false;
                dirs[pair.first].insert(pair.second);
            }
        }
        for(const auto&d:dirs)if(files.count(d.first))return false;
        return !files.empty()&&total<=MaxSuiteBytes;
    }
};
struct Dir {FD fd;struct stat state{};};
struct Tree {
    std::map<std::string,Dir> dirs;
    std::map<std::string,struct stat> files;
};
inline bool safeSource(const struct stat&s,const struct stat&root){
    return s.st_dev==root.st_dev&&s.st_uid==root.st_uid&&!(s.st_mode&(S_IWGRP|S_IWOTH));
}
inline bool exactNamedDir(int parent,const std::string&name,Dir&out){
    struct stat before{},after{};
    if(!named(parent,name,before)||!directory(before))return false;
    out.fd=openDir(parent,name.c_str());
    return out.fd&&fstat(out.fd.get(),&out.state)==0&&directory(out.state)&&stamp(before,out.state)&&
        named(parent,name,after)&&stamp(after,out.state);
}
inline bool readExact(int parent,const std::string&name,struct stat &state,
    const struct stat&root,Entry&entry,const Stop&stop,const Hash&hash,bool source){
    struct stat before{},opened{},after{},live{};
    if(stopped(stop)||!named(parent,name,before)||!regular(before)||before.st_size<0||
       static_cast<uint64_t>(before.st_size)!=entry.row->bytes||before.st_dev!=root.st_dev||
       (source&&!safeSource(before,root)))return false;
    FD file(openat(parent,name.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));
    if(!file||fstat(file.get(),&opened)||!regular(opened)||!stamp(before,opened))return false;
    std::vector<unsigned char> data(entry.row->bytes);size_t n=0;
    while(n<data.size()){
        if(stopped(stop))return false;
        const size_t want=std::min<size_t>(65536,data.size()-n);ssize_t got=read(file.get(),data.data()+n,want);
        if(got<0&&errno==EINTR)continue;
        if(got<=0)return false;
        n+=static_cast<size_t>(got);
    }
    if(!hash(data.data(),data.size(),entry.row->sha256)||stopped(stop))return false;
    if(fstat(file.get(),&after)||!named(parent,name,live)||!stamp(opened,after)||!stamp(after,live))return false;
    if(source)entry.data=std::move(data);else if(data!=entry.data)return false;
    state=after;return true;
}
inline bool sourceTree(Chain&chain,Inventory&inventory,Tree&tree,const Stop&stop,const Hash&hash){
    Dir root;root.fd=openDir(chain.fd(),".");
    if(!root.fd||fstat(root.fd.get(),&root.state)||!directory(root.state)||!same(root.state,chain.leaf())||
       !safeSource(root.state,root.state))return false;
    tree.dirs.emplace("",std::move(root));const auto&rootState=tree.dirs.at("").state;
    for(const auto&d:inventory.dirs){
        if(stopped(stop))return false;
        if(!d.first.empty()){
            const auto p=split(d.first);Dir folder;
            if(!exactNamedDir(tree.dirs.at(p.first).fd.get(),p.second,folder)||!safeSource(folder.state,rootState))return false;
            tree.dirs.emplace(d.first,std::move(folder));
        }
        std::set<std::string> entries;if(!list(tree.dirs.at(d.first).fd.get(),entries)||entries!=d.second)return false;
    }
    for(auto&f:inventory.files){
        const auto p=split(f.first);struct stat state{};
        if(!readExact(tree.dirs.at(p.first).fd.get(),p.second,state,rootState,f.second,stop,hash,true))return false;
        tree.files.emplace(f.first,state);
    }
    return true;
}
// Recheck all named and held descriptors and file stamps, not just leaf names.
inline bool verifyTree(const Inventory&inventory,const Tree&tree,int parent,const std::string&name,const Stop&stop){
    for(const auto&d:inventory.dirs){
        if(stopped(stop))return false;
        const auto&held=tree.dirs.at(d.first);struct stat current{},entry{};
        if(fstat(held.fd.get(),&current)||!directory(current)||!stamp(current,held.state))return false;
        if(d.first.empty()){if(!named(parent,name,entry))return false;}
        else {const auto p=split(d.first);if(!named(tree.dirs.at(p.first).fd.get(),p.second,entry))return false;}
        if(!stamp(entry,current))return false;
        std::set<std::string> actual;if(!list(held.fd.get(),actual)||actual!=d.second)return false;
    }
    for(const auto&f:inventory.files){
        if(stopped(stop))return false;
        const auto p=split(f.first);struct stat actual{};
        if(!named(tree.dirs.at(p.first).fd.get(),p.second,actual)||!regular(actual)||!stamp(tree.files.at(f.first),actual))return false;
    }
    return true;
}
inline bool verifySource(const Chain&chain,const Inventory&inventory,const Tree&tree,const Stop&stop){
    if(!chain.verify(stop))return false;
    // "." is relative to the pinned real source directory, and chain rejoin
    // proves the entire nominated absolute path still leads to that inode.
    return verifyTree(inventory,tree,chain.fd(),".",stop)&&chain.verify(stop);
}
inline bool writeAll(int fd,const std::vector<unsigned char>&data,const Stop&stop){
    size_t count=0;while(count<data.size()){
        if(stopped(stop))return false;
        const ssize_t n=write(fd,data.data()+count,std::min<size_t>(65536,data.size()-count));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return false;
        count+=static_cast<size_t>(n);
    }
    return true;
}
inline bool setOwner(int fd,uid_t owner,gid_t group,mode_t mode){
    struct stat st{};return fstat(fd,&st)==0&&
        ((st.st_uid==owner&&st.st_gid==group)||fchown(fd,owner,group)==0)&&fchmod(fd,mode)==0;
}
inline bool ownerMode(const struct stat&s,uid_t owner,gid_t group,mode_t mode){
    return s.st_uid==owner&&s.st_gid==group&&(s.st_mode&07777)==mode;
}
inline std::string stageName(){
#if defined(__APPLE__)
    unsigned char bytes[16];arc4random_buf(bytes,sizeof(bytes));
    const char hex[]="0123456789abcdef";std::string out=".ptios-sdk-examples-";
    for(unsigned char b:bytes){out+=hex[b>>4];out+=hex[b&15];}return out;
#else
    return {};
#endif
}
class Stage {
    const Chain&destination_;int parent_;std::string name_;bool created_=false,pinned_=false,committed_=false,drifted_=false;
public:
    Tree tree;
    explicit Stage(const Chain&destination):destination_(destination),parent_(destination.fd()){}
    Stage(const Stage&)=delete;Stage&operator=(const Stage&)=delete;
    const std::string& name()const{return name_;}
    bool drifted()const{return drifted_;}
    bool joined(const std::string&path){
        if(!destination_.verify({})){drifted_=true;return false;}
        std::string current=path;
        for(;;){
            const auto&held=tree.dirs.at(current);struct stat live{},entry{};
            const auto p=split(current);const int parent=current.empty()?parent_:tree.dirs.at(p.first).fd.get();
            const std::string&leaf=current.empty()?name_:p.second;
            if(fstat(held.fd.get(),&live)||!directory(live)||!same(live,held.state)||
               live.st_dev!=destination_.leaf().st_dev||!named(parent,leaf,entry)||!same(entry,live)||
               live.st_uid!=held.state.st_uid||live.st_gid!=held.state.st_gid||live.st_mode!=held.state.st_mode||
               entry.st_uid!=live.st_uid||entry.st_gid!=live.st_gid||entry.st_mode!=live.st_mode){drifted_=true;return false;}
            if(current.empty())return true;
            current=p.first;
        }
    }
    bool create(const Stop&stop){
        for(unsigned attempt=0;attempt<8;++attempt){
            if(stopped(stop))return false;
            if(!destination_.verify({})){drifted_=true;return false;}
            name_=stageName();if(name_.empty()||stopped(stop))return false;
            if(mkdirat(parent_,name_.c_str(),0700)==0){created_=true;break;}
            if(errno!=EEXIST)return false;
        }
        if(!created_)return false;
        Dir root;
        if(!exactNamedDir(parent_,name_,root)||root.state.st_dev!=destination_.leaf().st_dev||
           root.state.st_uid!=geteuid()||(root.state.st_mode&07777)!=0700)return false;
        std::set<std::string> entries;if(!list(root.fd.get(),entries)||!entries.empty())return false;
        tree.dirs.emplace("",std::move(root));pinned_=true;return joined("");
    }
    bool populate(Inventory&inventory,uid_t owner,gid_t group,dev_t dev,const Stop&stop,const Hash&hash){
        for(const auto&d:inventory.dirs){
            if(d.first.empty())continue;
            if(stopped(stop))return false;
            const auto p=split(d.first);const int parent=tree.dirs.at(p.first).fd.get();
            if(!joined(p.first)||mkdirat(parent,p.second.c_str(),0700)!=0)return false;
            Dir child;if(!exactNamedDir(parent,p.second,child)||child.state.st_dev!=dev||
               child.state.st_uid!=geteuid()||(child.state.st_mode&07777)!=0700)return false;
            std::set<std::string> entries;if(!list(child.fd.get(),entries)||!entries.empty())return false;
            tree.dirs.emplace(d.first,std::move(child));
        }
        for(auto&f:inventory.files){
            if(stopped(stop))return false;
            const auto p=split(f.first);const int parent=tree.dirs.at(p.first).fd.get();
            if(!joined(p.first))return false;
            FD file(openat(parent,p.second.c_str(),O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC,0600));
            struct stat opened{};
            if(!file||fstat(file.get(),&opened)||!regular(opened)||opened.st_dev!=dev||opened.st_uid!=geteuid())return false;
            tree.files.emplace(f.first,opened);
            const Stop guarded=[&]{return stopped(stop)||!joined(p.first);};
            if(guarded()||!writeAll(file.get(),f.second.data,guarded)||guarded()||!setOwner(file.get(),owner,group,0644))return false;
            struct stat actual{};
            if(!readExact(parent,p.second,actual,tree.dirs.at("").state,f.second,guarded,hash,false)||
               !same(opened,actual)||!ownerMode(actual,owner,group,0644))return false;
            tree.files.at(f.first)=actual;
        }
        // Finalize descendants first. The stage root remains private until
        // all bytes/identities are complete and remains private after publication.
        for(auto it=tree.dirs.rbegin();it!=tree.dirs.rend();++it){
            const mode_t mode=it->first.empty()?0700:0755;
            if(stopped(stop)||!joined(it->first)||!setOwner(it->second.fd.get(),owner,group,mode))return false;
            struct stat current{};
            if(fstat(it->second.fd.get(),&current)||!same(it->second.state,current)||current.st_dev!=dev||
               !directory(current)||!ownerMode(current,owner,group,mode))return false;
            it->second.state=current;
        }
        return verifyTree(inventory,tree,parent_,name_,stop);
    }
    void committed(){committed_=true;}
    bool wasCommitted()const{return committed_;}
    bool cleanup(){
        if(committed_||!created_)return true;
        if(!pinned_||!destination_.verify({}))return false;
        struct stat entry{};const auto&root=tree.dirs.at("");
        if(!named(parent_,name_,entry)||!directory(entry)||!same(entry,root.state))return false;
        // Never traverse or unlink unknown paths. Verify every recorded
        // directory chain before deleting owned leaves; changed subtree stays.
        for(const auto&d:tree.dirs){
            if(d.first.empty())continue;
            const auto p=split(d.first);const auto&held=d.second;
            if(!named(tree.dirs.at(p.first).fd.get(),p.second,entry)||!directory(entry)||!same(entry,held.state))return false;
        }
        bool ok=true;
        for(const auto&f:tree.files){
            const auto p=split(f.first);int parent=tree.dirs.at(p.first).fd.get();
            if(!joined(p.first)||!named(parent,p.second,entry)||!regular(entry)||!same(entry,f.second)){ok=false;continue;}
            if(unlinkat(parent,p.second.c_str(),0))ok=false;
        }
        for(auto it=tree.dirs.rbegin();it!=tree.dirs.rend();++it){
            if(it->first.empty())continue;
            const auto p=split(it->first);int parent=tree.dirs.at(p.first).fd.get();
            if(!joined(p.first)||!named(parent,p.second,entry)||!directory(entry)||!same(entry,it->second.state)||
               unlinkat(parent,p.second.c_str(),AT_REMOVEDIR))ok=false;
        }
        if(!joined("")||!named(parent_,name_,entry)||!directory(entry)||!same(entry,root.state)||
           unlinkat(parent_,name_.c_str(),AT_REMOVEDIR))ok=false;
        return ok;
    }
};
inline bool absent(int fd,const std::string&name,int&error){
    struct stat entry{};if(named(fd,name,entry)){error=EEXIST;return false;}error=errno;return error==ENOENT;
}
}
inline Result importSuite(const std::string&source,const std::string&destination,uid_t owner,gid_t group,
    const POSIX::Stop&stop,const POSIX::Hash&hash){
    using namespace POSIX;
#if !defined(__APPLE__) || !defined(RENAME_EXCL)
    (void)source;(void)destination;(void)owner;(void)group;(void)stop;(void)hash;
    return {Code::Unsupported,false};
#else
    if(!hash||source.empty()||destination.empty()||source==destination)return {Code::InvalidArgument,false};
    if(geteuid()!=0&&geteuid()!=owner)return {Code::PermissionDenied,false};
    if(stopped(stop))return {Code::Timeout,false};
    Chain src,dst;
    if(!src.open(source,stop))return {stopped(stop)?Code::Timeout:Code::SourceUnavailable,false};
    if(src.leaf().st_uid!=0&&src.leaf().st_uid!=owner)return {Code::SourceInvalid,false};
    if(!dst.open(destination,stop))return {stopped(stop)?Code::Timeout:Code::DestinationUnavailable,false};
    if(!dst.managed(owner,group))return {Code::PermissionDenied,false};
    const std::string finalName=DestinationName;int error=0;
    if(!absent(dst.fd(),finalName,error))return {error==EEXIST?Code::DestinationExists:Code::DestinationUnavailable,false};
    Inventory inventory;Tree sourceSnapshot;
    if(!inventory.load()||!sourceTree(src,inventory,sourceSnapshot,stop,hash))
        return {stopped(stop)?Code::Timeout:Code::SourceInvalid,false};
    if(!verifySource(src,inventory,sourceSnapshot,stop)||!dst.verify(stop))
        return {stopped(stop)?Code::Timeout:Code::ContextChanged,false};
    if(!absent(dst.fd(),finalName,error))return {error==EEXIST?Code::DestinationExists:Code::DestinationUnavailable,false};
    Stage stage(dst);
    const auto fail=[&](Code code){try{return Result{code,!stage.cleanup()};}catch(...){return Result{code,true};}};
    try {
    if(!stage.create(stop))return fail(stage.drifted()?Code::ContextChanged:stopped(stop)?Code::Timeout:Code::IOError);
    if(!stage.populate(inventory,owner,group,dst.leaf().st_dev,stop,hash))
        return fail(stage.drifted()?Code::ContextChanged:stopped(stop)?Code::Timeout:Code::IOError);
    if(!verifySource(src,inventory,sourceSnapshot,stop)||!dst.verify(stop)||
       !verifyTree(inventory,stage.tree,dst.fd(),stage.name(),stop))
        return fail(stopped(stop)?Code::Timeout:Code::ContextChanged);
    if(!absent(dst.fd(),finalName,error))return fail(error==EEXIST?Code::DestinationExists:Code::DestinationUnavailable);
    if(stopped(stop))return fail(Code::Timeout);
    struct stat publicationName{};
    if(!src.verify({})||!dst.verify({})||!named(dst.fd(),stage.name(),publicationName)||
       !stamp(publicationName,stage.tree.dirs.at("").state))return fail(Code::ContextChanged);
    if(stopped(stop))return fail(Code::Timeout);
    if(renameatx_np(dst.fd(),stage.name().c_str(),dst.fd(),finalName.c_str(),RENAME_EXCL)!=0){
        error=errno;
        // A reported failure must not cause deletion of any destination.
        // If the stage identity is not still named, outcome is uncertain.
        struct stat entry{};
        if(!named(dst.fd(),stage.name(),entry)||!same(entry,stage.tree.dirs.at("").state))
            return {Code::OutcomeUncertain,true};
        if(error==EEXIST)return fail(Code::DestinationExists);
        if(error==ENOTSUP||error==EOPNOTSUPP||error==EINVAL||error==ENOSYS)return fail(Code::Unsupported);
        return fail(Code::IOError);
    }
    stage.committed();
    // Directory ctime can legitimately change on rename, identity cannot.
    auto &root=stage.tree.dirs.at("");struct stat renamed{};
    if(fstat(root.fd.get(),&renamed)||!same(renamed,root.state)||
       !ownerMode(renamed,owner,group,0700))return {Code::OutcomeUncertain,false};
    root.state=renamed;
    if(stopped(stop)||!dst.verify(stop)||!verifyTree(inventory,stage.tree,dst.fd(),finalName,stop)||
       !verifySource(src,inventory,sourceSnapshot,stop)||!dst.verify(stop)||stopped(stop))
        return {Code::OutcomeUncertain,false};
    return {Code::OK,false};
    } catch(...) { if(stage.wasCommitted())return {Code::OutcomeUncertain,false};return fail(Code::IOError); }
#endif
}
}}
