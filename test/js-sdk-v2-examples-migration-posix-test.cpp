#include "../shared/jsruntime/TLinkJSExamplesMigrationPOSIX.h"
#include <CommonCrypto/CommonDigest.h>
#include <cassert>
#include <iostream>
#include <memory>
using namespace TLinkJSSDK::ExamplesMigration;
static bool hash(const unsigned char*b,size_t n,const char*expected){
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];assert(CC_SHA256(b,static_cast<CC_LONG>(n),digest));
    const char hex[]="0123456789abcdef";std::string value;
    for(unsigned char c:digest){value+=hex[c>>4];value+=hex[c&15];}return value==expected;
}
static std::string canonical(const char*p){std::unique_ptr<char,decltype(&free)> s(realpath(p,nullptr),&free);assert(s);return s.get();}
static bool exists(const std::string&p){struct stat s{};return lstat(p.c_str(),&s)==0;}
static void folder(const std::string&p){assert(mkdir(p.c_str(),0700)==0);}
static std::vector<unsigned char> readFile(const std::string&p){
    FD fd(open(p.c_str(),O_RDONLY|O_NOFOLLOW));struct stat s{};assert(fd&&fstat(fd.get(),&s)==0&&regular(s));
    std::vector<unsigned char>b(static_cast<size_t>(s.st_size));size_t n=0;
    while(n<b.size()){ssize_t got=read(fd.get(),b.data()+n,b.size()-n);assert(got>0);n+=static_cast<size_t>(got);}return b;
}
static void writeFile(const std::string&p,const std::vector<unsigned char>&b){
    FD fd(open(p.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600));assert(fd&&writeAll(fd.get(),b,{}));
}
static void removeTree(const std::string&p){
    // Test-owned temporary tree only; never any nominated production path.
    FD fd(open(p.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW));assert(fd);std::set<std::string> entries;assert(list(fd.get(),entries));
    for(const auto&name:entries){struct stat s{};assert(named(fd.get(),name,s));
        if(directory(s))removeTree(p+"/"+name);else assert(unlinkat(fd.get(),name.c_str(),0)==0);
    }assert(rmdir(p.c_str())==0);
}
static void copyV2(const std::string&source,const std::string&target){
    Chain chain;Inventory inventory;Tree tree;assert(chain.open(source,{})&&inventory.load()&&sourceTree(chain,inventory,tree,{},hash));
    folder(target);for(const auto&d:inventory.dirs)if(!d.first.empty())folder(target+"/"+d.first);
    for(const auto&f:inventory.files)writeFile(target+"/"+f.first,f.second.data);
}
static void seedLegacy(const std::string&fixture,const std::string&scripts){
    folder(scripts+"/examples");
    for(const auto&b:legacyInventory()){
        folder(scripts+"/examples/"+b.first);
        for(const auto*f:b.second)writeFile(scripts+"/examples/"+b.first+"/"+f->file,readFile(fixture+"/"+b.first+"/"+f->file));
    }
}
int main(int argc,char**argv){
    assert(argc==3);const auto source=canonical(argv[1]),fixture=canonical(argv[2]);
    const char *env=getenv("TMPDIR");const auto tempBase=canonical(env&&*env?env:"/tmp");
    std::string pattern=tempBase+"/ptios-sdk-migration-XXXXXX";std::vector<char> name(pattern.begin(),pattern.end());name.push_back('\0');
    char *made=mkdtemp(name.data());assert(made);const std::string temp=canonical(made);
    const auto runCase=[&](const std::string&label,const std::function<void(const std::string&,const std::string&)>&fn){
        const auto base=temp+"/"+label;folder(base);folder(base+"/TLinkauto");folder(base+"/TLinkauto/scripts");fn(base,base+"/TLinkauto/scripts");removeTree(base);
    };
    const auto migrate=[&](const std::string&s,const Stop&stop=Stop{},const Hash&hasher=hash){return installAndRetire(source,s,geteuid(),getegid(),stop,hasher);};
    runCase("upgrade",[&](const std::string&,const std::string&s){
        seedLegacy(fixture,s);folder(s+"/examples/User.tl");writeFile(s+"/examples/User.tl/main.js",{1,2});
        folder(s+"/examples/Touch Simulation From Raw Data.tl");writeFile(s+"/examples/Touch Simulation From Raw Data.tl/recording.raw",{3,4});
        const auto r=migrate(s);assert(r.code==Code::OK&&r.removed==21&&!r.preserved&&!r.cleanupPending);
        assert(installedSuite(s+"/"+DestinationName,{},hash));assert(exists(s+"/examples/User.tl/main.js"));
        assert(exists(s+"/examples/Touch Simulation From Raw Data.tl/recording.raw"));
        const auto again=migrate(s);assert(again.code==Code::OK&&again.alreadyInstalled&&again.removed==0);
    });
    runCase("clean",[&](const std::string&,const std::string&s){auto r=migrate(s);assert(r.code==Code::OK&&r.removed==0&&exists(s+"/"+DestinationName));});
    runCase("empty-old",[&](const std::string&,const std::string&s){seedLegacy(fixture,s);auto r=migrate(s);assert(r.removed==21&&!exists(s+"/examples"));});
    runCase("edits",[&](const std::string&,const std::string&s){
        seedLegacy(fixture,s);const auto b=legacyInventory().begin()->first,edited=s+"/examples/"+b+"/main.js";
        assert(unlink(edited.c_str())==0);writeFile(edited,{42});
        const auto r=migrate(s);assert(r.code==Code::OK&&r.removed==20&&r.preserved==1);assert(readFile(edited)==std::vector<unsigned char>{42});
    });
    runCase("extra",[&](const std::string&,const std::string&s){
        seedLegacy(fixture,s);const auto b=legacyInventory().begin()->first;writeFile(s+"/examples/"+b+"/user-data",{8});
        auto r=migrate(s);assert(r.removed==20&&r.preserved==1&&exists(s+"/examples/"+b+"/user-data"));
    });
    runCase("collision",[&](const std::string&,const std::string&s){
        seedLegacy(fixture,s);folder(s+"/"+DestinationName);writeFile(s+"/"+DestinationName+"/user",{9});
        auto r=migrate(s);assert(r.code==Code::DestinationExists&&!r.removed&&exists(s+"/examples/"+legacyInventory().begin()->first));
    });
    runCase("changed-v2",[&](const std::string&,const std::string&s){
        auto r=migrate(s);assert(r.code==Code::OK);seedLegacy(fixture,s);
        writeFile(s+"/"+DestinationName+"/user",{10});r=migrate(s);assert(r.code==Code::DestinationExists&&!r.removed);
    });
    runCase("bad-source",[&](const std::string&base,const std::string&s){
        seedLegacy(fixture,s);copyV2(source,base+"/source");writeFile(base+"/source/extra",{9});
        auto r=installAndRetire(base+"/source",s,geteuid(),getegid(),{},hash);
        assert(r.code==Code::SourceInvalid&&!r.removed&&!exists(s+"/"+DestinationName));
    });
    runCase("links",[&](const std::string&base,const std::string&s){
        seedLegacy(fixture,s);const auto b=legacyInventory().begin()->first,p=s+"/examples/"+b+"/main.js";
        assert(link(p.c_str(),(base+"/outside").c_str())==0);auto r=migrate(s);assert(r.removed==20&&r.preserved==1&&exists(base+"/outside"));
    });
    runCase("parent-link",[&](const std::string&base,const std::string&s){
        folder(base+"/outside");writeFile(base+"/outside/sentinel",{9});assert(symlink((base+"/outside").c_str(),(s+"/examples").c_str())==0);
        auto r=migrate(s);assert(r.code==Code::ContextChanged&&!r.removed&&exists(base+"/outside/sentinel"));
    });
    runCase("cancel",[&](const std::string&,const std::string&s){seedLegacy(fixture,s);auto r=migrate(s,[]{return true;});assert(r.code==Code::Timeout&&!r.removed);});
    runCase("racing-edit",[&](const std::string&,const std::string&s){
        seedLegacy(fixture,s);auto r=migrate(s);assert(r.code==Code::OK);removeTree(s+"/"+DestinationName);
        // Recreate one legacy bundle, mutate after hashing its first file.
        const auto entry=*legacyInventory().begin();folder(s+"/examples");folder(s+"/examples/"+entry.first);
        for(const auto*f:entry.second)writeFile(s+"/examples/"+entry.first+"/"+f->file,readFile(fixture+"/"+entry.first+"/"+f->file));
        bool changed=false;const Hash race=[&](const unsigned char*b,size_t n,const char*h){
            const bool ok=hash(b,n,h);
            if(!changed&&exists(s+"/"+DestinationName)){
                const auto p=s+"/examples/"+entry.first+"/"+entry.second.front()->file;
                FD fd(open(p.c_str(),O_WRONLY|O_APPEND|O_NOFOLLOW));assert(fd);assert(write(fd.get(),"x",1)==1);changed=true;
            }return ok;
        };
        r=migrate(s,{},race);assert(changed&&r.removed==0&&r.preserved==1&&exists(s+"/examples/"+entry.first));
    });
    assert(rmdir(temp.c_str())==0);
    std::cout<<"SDK v2 install migration actual POSIX PASS: clean/upgrade/idempotent, 21 exact removals, edited/custom/RAW preservation, collisions, links, cancellation and racing edits; device not qualified."<<std::endl;
}
