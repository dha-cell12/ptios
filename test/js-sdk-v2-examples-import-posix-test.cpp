#include "../shared/jsruntime/TLinkJSExamplesImportPOSIX.h"
#include <CommonCrypto/CommonDigest.h>
#include <cassert>
#include <iostream>
#include <memory>

using namespace TLinkJSSDK::ExamplesImport;
using namespace TLinkJSSDK::ExamplesImport::POSIX;

static bool sha256(const unsigned char*bytes,size_t length,const char*expected){
    assert(length<=MaxFileBytes);unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    assert(CC_SHA256(bytes,static_cast<CC_LONG>(length),digest));
    const char hex[]="0123456789abcdef";char value[CC_SHA256_DIGEST_LENGTH*2+1]{};
    for(size_t i=0;i<sizeof(digest);++i){value[2*i]=hex[digest[i]>>4];value[2*i+1]=hex[digest[i]&15];}
    return std::strcmp(expected,value)==0;
}
static std::string canonical(const char*path){
    std::unique_ptr<char,decltype(&free)> result(realpath(path,nullptr),&free);assert(result);
    return result.get();
}
static void mkdirExact(const std::string&p){assert(mkdir(p.c_str(),0700)==0);}
static bool exists(const std::string&p){struct stat st{};return lstat(p.c_str(),&st)==0;}
static void removeFile(const std::string&p){assert(unlink(p.c_str())==0);}
static void removeDir(const std::string&p){assert(rmdir(p.c_str())==0);}
static void checkEmpty(const std::string&p){
    FD fd(::open(p.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW));std::set<std::string> actual;
    assert(fd&&list(fd.get(),actual)&&actual.empty());
}
static void writeFile(const std::string&p,const std::vector<unsigned char>&data){
    FD fd(::open(p.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600));assert(fd&&writeAll(fd.get(),data,{}));
}
static void copySuite(const std::string&to,const Inventory&inventory){
    mkdirExact(to);
    for(const auto&d:inventory.dirs)if(!d.first.empty())mkdirExact(to+"/"+d.first);
    for(const auto&f:inventory.files)writeFile(to+"/"+f.first,f.second.data);
}
static void removeSuite(const std::string&base,const Inventory&inventory){
    for(const auto&f:inventory.files)removeFile(base+"/"+f.first);
    for(auto it=inventory.dirs.rbegin();it!=inventory.dirs.rend();++it)if(!it->first.empty())removeDir(base+"/"+it->first);
    removeDir(base);
}
static void checkBytes(const std::string&base,const Inventory&expected){
    Chain chain;Inventory actual;Tree tree;assert(chain.open(base,{}));assert(actual.load());
    assert(sourceTree(chain,actual,tree,{},sha256)&&verifySource(chain,actual,tree,{}));
    for(const auto&f:expected.files)assert(actual.files.at(f.first).data==f.second.data);
    for(const auto&f:tree.files)assert(ownerMode(f.second,geteuid(),getegid(),0644));
    for(const auto&d:tree.dirs)assert(ownerMode(d.second.state,geteuid(),getegid(),d.first.empty()?0700:0755));
}
int main(int argc,char**argv){
    assert(argc==2);const std::string provided=canonical(argv[1]);
    Chain chain;Inventory inventory;Tree sourceSnapshot;
    assert(chain.open(provided,{})&&inventory.load());
    assert(sourceTree(chain,inventory,sourceSnapshot,{},sha256));
    assert(verifySource(chain,inventory,sourceSnapshot,{}));
    const char*tempEnv=getenv("TMPDIR");const std::string tempBase=canonical(tempEnv&&*tempEnv?tempEnv:"/tmp");
    std::string pattern=tempBase+"/ptios-sdk-examples-XXXXXX";std::vector<char> tempName(pattern.begin(),pattern.end());tempName.push_back('\0');
    char*created=mkdtemp(tempName.data());assert(created);
    const std::string temp=canonical(created),source=temp+"/source",data=temp+"/TLinkauto",scripts=data+"/scripts";
    copySuite(source,inventory);mkdirExact(data);mkdirExact(scripts);
    const std::string final=scripts+"/"+DestinationName;
    const auto run=[&](const Stop&stop=Stop{},const Hash&hash=sha256){
        const Result result=importSuite(source,scripts,geteuid(),getegid(),stop,hash);
        std::cout<<name(result.code)<<" cleanupPending="<<result.cleanupPending<<"\n";
        return result;
    };
    size_t prePublishStops=0;
    auto result=run([&]{if(!exists(final))++prePublishStops;return false;});
    assert(result.code==Code::OK&&!result.cleanupPending&&prePublishStops>0);checkBytes(final,inventory);
    result=run();assert(result.code==Code::DestinationExists&&!result.cleanupPending);checkBytes(final,inventory);
    removeSuite(final,inventory);checkEmpty(scripts);

    // An existing unrelated directory/file is never merged or replaced.
    mkdirExact(final);writeFile(final+"/sentinel",{1,2,3});
    result=run();assert(result.code==Code::DestinationExists&&!result.cleanupPending);
    assert(exists(final+"/sentinel"));removeFile(final+"/sentinel");removeDir(final);checkEmpty(scripts);

    // The last prepublication stop callback runs after the final absence
    // check. A competing creator wins; the actual RENAME_EXCL must reject.
    size_t raceStops=0;bool raced=false;
    result=run([&]{
        if(++raceStops==prePublishStops){mkdirExact(final);writeFile(final+"/sentinel",{7});raced=true;}
        return false;
    });
    assert(raced&&result.code==Code::DestinationExists&&!result.cleanupPending);
    assert(exists(final+"/sentinel"));removeFile(final+"/sentinel");removeDir(final);checkEmpty(scripts);

    // Strict fixed size+hash; unknown file, symlink, hardlink and group-write rejected.
    const auto&f=*inventory.files.begin();const std::string victim=source+"/"+f.first;
    std::vector<unsigned char> tampered=f.second.data;tampered[0]^=1;
    removeFile(victim);writeFile(victim,tampered);
    result=run();assert(result.code==Code::SourceInvalid&&!result.cleanupPending);checkEmpty(scripts);
    removeFile(victim);writeFile(victim,f.second.data);
    const std::string outside=temp+"/outside";writeFile(outside,f.second.data);
    removeFile(victim);assert(symlink(outside.c_str(),victim.c_str())==0);
    result=run();assert(result.code==Code::SourceInvalid&&!result.cleanupPending);checkEmpty(scripts);
    removeFile(victim);assert(link(outside.c_str(),victim.c_str())==0);
    result=run();assert(result.code==Code::SourceInvalid&&!result.cleanupPending);checkEmpty(scripts);
    removeFile(victim);writeFile(victim,f.second.data);
    assert(chmod(victim.c_str(),0660)==0);
    result=run();assert(result.code==Code::SourceInvalid&&!result.cleanupPending);checkEmpty(scripts);
    assert(chmod(victim.c_str(),0600)==0);
    writeFile(source+"/extra.txt",{42});
    result=run();assert(result.code==Code::SourceInvalid&&!result.cleanupPending);checkEmpty(scripts);
    removeFile(source+"/extra.txt");

    // Cancellation after the first staged file hash exercises owned cleanup.
    size_t hashCount=0;
    const Hash hashing=[&](const unsigned char*b,size_t n,const char*expected){++hashCount;return sha256(b,n,expected);};
    result=run([&]{return hashCount>FileCount;},hashing);
    assert(result.code==Code::Timeout&&!result.cleanupPending&&hashCount>FileCount);checkEmpty(scripts);

    // Drift of the nominated target name during source verification must
    // leave the old directory untouched and refuse writes to its substitute.
    const std::string moved=data+"/moved";bool drift=false;
    const Hash driftHash=[&](const unsigned char*b,size_t n,const char*expected){
        if(!drift){assert(rename(scripts.c_str(),moved.c_str())==0);mkdirExact(scripts);drift=true;}
        return sha256(b,n,expected);
    };
    result=run({},driftHash);assert(drift&&result.code==Code::ContextChanged&&!result.cleanupPending);
    checkEmpty(scripts);checkEmpty(moved);removeDir(scripts);assert(rename(moved.c_str(),scripts.c_str())==0);

    // Destination drift during actual staged file readback leaves only the
    // already-created private tracked stage, never touches replacement.
    hashCount=0;drift=false;
    const Hash lateDrift=[&](const unsigned char*b,size_t n,const char*expected){
        if(++hashCount>FileCount&&!drift){assert(rename(scripts.c_str(),moved.c_str())==0);mkdirExact(scripts);drift=true;}
        return sha256(b,n,expected);
    };
    result=run({},lateDrift);assert(drift&&result.code==Code::ContextChanged&&result.cleanupPending);
    checkEmpty(scripts);removeDir(scripts);assert(rename(moved.c_str(),scripts.c_str())==0);
    // Explicit cleanup of fixture-created entries only, after restoration.
    FD scriptsFD(::open(scripts.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW));
    std::set<std::string> entries;assert(scriptsFD&&list(scriptsFD.get(),entries)&&entries.size()==1);
    assert(entries.begin()->find(".ptios-sdk-examples-")==0);
    const auto stage=scripts+"/"+*entries.begin();
    assert(exists(stage+"/"+f.first));removeFile(stage+"/"+f.first);
    for(auto it=inventory.dirs.rbegin();it!=inventory.dirs.rend();++it)if(!it->first.empty())removeDir(stage+"/"+it->first);
    removeDir(stage);checkEmpty(scripts);

    // No cancellation response can imply 'not created' after exclusive
    // publication. Postcommit stop yields uncertain and preserves final.
    result=run([&]{return exists(final);});
    assert(result.code==Code::OutcomeUncertain&&!result.cleanupPending);checkBytes(final,inventory);
    removeSuite(final,inventory);checkEmpty(scripts);
    removeFile(outside);removeSuite(source,inventory);removeDir(scripts);removeDir(data);removeDir(temp);
    std::cout<<"SDK v2 POSIX importer: actual exclusive publish, exact SHA-256 inventory, no overwrite, strict links/types/modes, cleanup, name drift and postcommit uncertainty PASS\n";
}
