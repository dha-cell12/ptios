#include "../shared/TLinkProjectDiagnosticsFiles.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
using namespace TLinkProjectDiagnostics;
static const Owner owner{::geteuid(),::getegid()};
static const std::string info="<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict><key>Entry</key><string>main.js</string><key>FrontApp</key><string>private.marker</string><key>Orientation</key><string>1</string></dict></plist>";
static void makeDir(int parent,const char *name){assert(::mkdirat(parent,name,0700)==0);}
static void makeFile(int parent,const char *name,const std::string &text){
    FD f(::openat(parent,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600));assert(f.get()>=0);
    size_t written=0;while(written<text.size()){const ssize_t n=::write(f.get(),text.data()+written,text.size()-written);assert(n>0);written+=size_t(n);}
}
static void clean(int parent){
    DirectoryStream stream(parent);assert(stream.get());for(;;){
        errno=0;dirent *entry=::readdir(stream.get());if(!entry){assert(!errno);break;}
        const char *name=entry->d_name;if(!std::strcmp(name,".")||!std::strcmp(name,".."))continue;
        struct stat st{};assert(::fstatat(parent,name,&st,AT_SYMLINK_NOFOLLOW)==0);
        if(S_ISDIR(st.st_mode)){FD child(::openat(parent,name,DirectoryFlags));assert(child.get()>=0);clean(child.get());assert(::unlinkat(parent,name,AT_REMOVEDIR)==0);}
        else assert(::unlinkat(parent,name,0)==0);
    }
}
struct Fixture {
    std::string path;FD root,group,project;
    Fixture(){
        char pattern[]="/tmp/tlink-project-fixture-XXXXXX";char *p=::mkdtemp(pattern);assert(p);path=p;
        root.set(::open(path.c_str(),DirectoryFlags));assert(root.get()>=0);makeDir(root.get(),"Group");
        group.set(::openat(root.get(),"Group",DirectoryFlags));assert(group.get()>=0);makeDir(group.get(),"Project.tl");
        project.set(::openat(group.get(),"Project.tl",DirectoryFlags));assert(project.get()>=0);
    }
    ~Fixture(){project.set(-1);group.set(-1);clean(root.get());root.set(-1);assert(::rmdir(path.c_str())==0);}
    void addInfo(){makeFile(project.get(),"info.plist",info);}
    template<class Stop,class Hook>Result run(Stop stop,Hook hook,Selection selection=Selection{{"Group","Project.tl"}}){
        Chain chain;assert(chain.begin(::open(path.c_str(),DirectoryFlags),true,owner));
        return inspectSelected(chain,selection,owner,stop,hook);
    }
    Result run(){return run([]{return false;},NoHook{});}
    void sibling(){
        makeDir(group.get(),"Sibling");FD outside(::openat(group.get(),"Sibling",DirectoryFlags));assert(outside.get()>=0);
        makeFile(outside.get(),"private.txt","private.marker");makeFile(outside.get(),"info.plist",info);
    }
};
static void assertFailed(const Result &result,Error error){
    assert(result.error==error&&result.counts.visited==0&&result.counts.files==0&&result.plist.state==PlistState::Missing);
}
static void normal(){
    Fixture f;f.addInfo();makeFile(f.project.get(),"main.js","abc");makeDir(f.project.get(),"data");
    FD data(::openat(f.project.get(),"data",DirectoryFlags));assert(data.get()>=0);makeFile(data.get(),"asset","defg");
    makeFile(f.project.get(),".hidden","secret");f.sibling();
    assert(::symlinkat("../Sibling",f.project.get(),"link")==0);
    FD sibling(::openat(f.group.get(),"Sibling",DirectoryFlags));assert(sibling.get()>=0);
    assert(::linkat(sibling.get(),"private.txt",f.project.get(),"hard",0)==0);
    assert(::mkfifoat(f.project.get(),"pipe",0600)==0);
    makeFile(f.project.get(),"world","private.marker");FD world(::openat(f.project.get(),"world",O_RDONLY|O_NOFOLLOW|O_CLOEXEC));assert(world.get()>=0&&::fchmod(world.get(),0666)==0);
    makeDir(f.project.get(),"Other.tl");FD nested(::openat(f.project.get(),"Other.tl",DirectoryFlags));assert(nested.get()>=0);makeFile(nested.get(),"nested","private.marker");
    const auto r=f.run();assert(r.error==Error::None&&r.counts.visited==10&&r.counts.files==3&&r.counts.directories==2&&r.counts.unsafe==4&&r.counts.hidden==1&&r.counts.nested==1);
    assert(r.counts.logicalBytes==info.size()+7&&r.counts.partial()&&r.plist.state==PlistState::Parsed&&r.plist.entryKind==EntryKind::MainJS&&r.plist.orientationCode==1);
    assert(::symlinkat("Group",f.root.get(),"Alias")==0);
    assertFailed(f.run([]{return false;},NoHook{},Selection{{"Alias","Project.tl"}}),Error::UnsafeRoot);
    assert(::symlinkat("Project.tl",f.group.get(),"Alias.tl")==0);
    assertFailed(f.run([]{return false;},NoHook{},Selection{{"Group","Alias.tl"}}),Error::UnsafeRoot);
    Chain unauthorized;assert(!unauthorized.begin(::open(f.path.c_str(),DirectoryFlags),true,Owner{uid_t(owner.uid+1),owner.gid}));
}
static void plistStates(){
    {Fixture f;assert(f.run().plist.state==PlistState::Missing);}
    {Fixture f;f.sibling();assert(::symlinkat("../Sibling/info.plist",f.project.get(),"info.plist")==0);const auto r=f.run();assert(r.error==Error::None&&r.plist.state==PlistState::Unsafe);}
    {Fixture f;f.sibling();FD sibling(::openat(f.group.get(),"Sibling",DirectoryFlags));assert(::linkat(sibling.get(),"info.plist",f.project.get(),"info.plist",0)==0);assert(f.run().plist.state==PlistState::Unsafe);}
    {Fixture f;assert(::mkfifoat(f.project.get(),"info.plist",0600)==0);assert(f.run().plist.state==PlistState::Unsafe);}
    {Fixture f;f.addInfo();FD file(::openat(f.project.get(),"info.plist",O_RDONLY|O_NOFOLLOW|O_CLOEXEC));assert(::fchmod(file.get(),0666)==0);assert(f.run().plist.state==PlistState::Unsafe);}
    {Fixture f;makeFile(f.project.get(),"info.plist",std::string(MaxPlistBytes+1,'x'));assert(f.run().plist.state==PlistState::TooLarge);}
    {Fixture f;makeFile(f.project.get(),"info.plist","bplist00opaque");assert(f.run().plist.state==PlistState::Unsupported);}
    {Fixture f;makeFile(f.project.get(),"info.plist","<plist version=\"1.0\"><dict><key>Entry</key>");assert(f.run().plist.state==PlistState::Invalid);}
}
static void mutateInfo(int dir){
    FD f(::openat(dir,"info.plist",O_WRONLY|O_NOFOLLOW|O_CLOEXEC));assert(f.get()>=0);
    assert(::pwrite(f.get(),"X",1,0)==1);
    const struct timespec times[2]={{1234567890,0},{1234567890,0}};
    assert(::futimens(f.get(),times)==0);
}
static void raceCases(){
    {Fixture f;f.addInfo();makeDir(f.project.get(),"data");f.sibling();bool fired=false;
        auto hook=[&](HookPoint p,int dir,const char *name){if(!fired&&p==HookPoint::BeforeChildOpen&&!std::strcmp(name,"data")){
            fired=true;assert(::renameat(dir,"data",dir,"old-data")==0);assert(::symlinkat("../Sibling",dir,"data")==0);
        }};
        assertFailed(f.run([]{return false;},hook),Error::Changed);assert(fired);
    }
    {Fixture f;f.addInfo();f.sibling();bool fired=false;
        auto hook=[&](HookPoint p,int dir,const char *){if(p==HookPoint::BeforePlistOpen){fired=true;assert(::renameat(dir,"info.plist",dir,"old.plist")==0);assert(::symlinkat("../Sibling/info.plist",dir,"info.plist")==0);}};
        assertFailed(f.run([]{return false;},hook),Error::Changed);assert(fired);
    }
    for(HookPoint target:{HookPoint::AfterPlistRead,HookPoint::BeforeFinalRecheck}){
        Fixture f;f.addInfo();bool fired=false;
        auto hook=[&](HookPoint p,int dir,const char *){if(p==target){fired=true;mutateInfo(dir);}};
        assertFailed(f.run([]{return false;},hook),Error::Changed);assert(fired);
    }
    {Fixture f;f.addInfo();bool fired=false;
        auto hook=[&](HookPoint p,int,const char *){if(p==HookPoint::BeforeFinalRecheck){fired=true;assert(::renameat(f.group.get(),"Project.tl",f.root.get(),"Moved.tl")==0);}};
        assertFailed(f.run([]{return false;},hook),Error::Changed);assert(fired);
    }
    {Fixture f;bool fired=false;auto hook=[&](HookPoint p,int dir,const char *){if(p==HookPoint::BeforeFinalRecheck){fired=true;makeFile(dir,"info.plist",info);}};
        assertFailed(f.run([]{return false;},hook),Error::Changed);assert(fired);
    }
}
static void bounds(){
    {Fixture f;for(unsigned i=0;i<MaxEntries+10;++i)makeFile(f.project.get(),("f"+std::to_string(i)).c_str(),"x");
        const auto r=f.run();assert(r.error==Error::None&&r.counts.visited==MaxEntries&&r.counts.files==MaxEntries&&r.counts.entryLimit);}
    {Fixture f;int parent=f.project.get();std::array<FD,MaxDepth+1> dirs;
        for(size_t i=0;i<dirs.size();++i){makeDir(parent,"folder");dirs[i].set(::openat(parent,"folder",DirectoryFlags));assert(dirs[i].get()>=0);parent=dirs[i].get();}
        makeFile(parent,"too-deep","private.marker");const auto r=f.run();
        assert(r.error==Error::None&&r.counts.directories==MaxDepth&&r.counts.depthSkipped==1&&r.counts.maxDepth==MaxDepth&&!r.counts.files);}
    {Fixture f;FD large(::openat(f.project.get(),"large",O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600));assert(large.get()>=0);
        assert(::ftruncate(large.get(),off_t(MaxLogicalBytes+1))==0);const auto r=f.run();assert(r.error==Error::None&&r.counts.files==1&&r.counts.logicalBytes==MaxLogicalBytes&&r.counts.byteLimit);}
    {Fixture f;f.addInfo();unsigned calls=0;assertFailed(f.run([&]{return ++calls>=5;},NoHook{}),Error::Cancelled);}
}
static size_t descriptorCount(){
#ifdef __APPLE__
    DIR *dir=::opendir("/dev/fd");
#else
    DIR *dir=::opendir("/proc/self/fd");
#endif
    assert(dir);size_t n=0;while(::readdir(dir))++n;::closedir(dir);return n;
}
int main(){
    const size_t initial=descriptorCount();normal();plistStates();raceCases();bounds();assert(descriptorCount()==initial);
    for(unsigned n=0;n<32;++n){Fixture f;f.addInfo();assert(f.run().error==Error::None);}
    assert(descriptorCount()==initial);
    puts("M1b POSIX passed: real directory descriptors, metadata-only counts, owner/symlink/hardlink/FIFO rejection, fixed plist, deterministic rename/replacement/read races, depth/count/size/cancel and zero descriptor leaks.");
}
