#define TLINK_RECORDED_ARTIFACT_TEST 1
#import <Foundation/Foundation.h>
#include "../stream-app/streamd/TLinkRecordedArtifact.h"
#include <cassert>
#include <cstdio>
using namespace TLinkRecordedArtifact;
namespace P=TLinkRecordedArtifact::Private;
static NSData *data(NSString *value){return [value dataUsingEncoding:NSUTF8StringEncoding];}
static std::string canonical(const char *path){
    char *resolved=realpath(path,nullptr);assert(resolved);std::string value(resolved);free(resolved);return value;
}
static NSString *path(const std::string &p){return string(p);}
static void write(const std::string &p,NSData *bytes){assert([bytes writeToFile:path(p) atomically:NO]);assert(chmod(p.c_str(),0600)==0);}
static bool exists(const std::string &p){struct stat st{};return lstat(p.c_str(),&st)==0;}
static void directory(const std::string &p){assert(mkdir(p.c_str(),0700)==0);}
static std::string stem(unsigned n){
    char value[64];snprintf(value,sizeof(value),"261227123456-01234567-89ab-cdef-0123-%012u",n);return value;
}
static std::string artifact(const std::string &scripts,const std::string &name){return scripts+"/recording/"+name+".tl";}
int main(){@autoreleasepool{
    NSString *temp=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:temp withIntermediateDirectories:NO attributes:nil error:nil]);
    const std::string root=canonical(temp.fileSystemRepresentation),dataRoot=root+"/TLinkauto",scripts=dataRoot+"/scripts";
    directory(dataRoot);directory(scripts);
    const uid_t uid=geteuid();const gid_t gid=getegid();
    NSData *down=data(@"180\n1011000010000200\n"),*up=data(@"185\n1010000010000200\n");
    NSMutableData *expected=[down mutableCopy];[expected appendData:up];
    NSData *raw=nil;int w=0,h=0;size_t count=0;
    const auto create=[&](const std::string &name){return Writer::createForTest(scripts,name,uid,gid);};
    const auto read=[&](const std::string &name){return P::readStem(scripts,name,uid,gid,raw,w,h,count);};
    @try{
        const std::string name=stem(1),bundle=artifact(scripts,name),rawPath=bundle+"/"+name+".raw";
        assert(validStem(name)&&!validStem("../escape")&&!validStem("261227123456"));
        const auto alias=std::string(PublicRecording)+"/"+name+".tl",direct=std::string(ManagedRecording)+"/"+name+".tl";
        std::string parsed;
        assert(P::selection(path(alias),path(alias+"/"+name+".raw"),parsed)&&parsed==name);
        assert(P::selection(path(alias),path(direct+"/"+name+".raw"),parsed)&&parsed==name);
        assert(!P::selection(path(alias),path(alias+"/../"+name+".raw"),parsed));
        assert(!P::selection(path(alias),path(alias+"/main.js"),parsed));
        assert(!P::selection(path(alias+"/"),path(alias+"/"+name+".raw"),parsed));
        auto writer=create(name);assert(writer&&exists(rawPath)&&!exists(bundle+"/manifest.json")&&!exists(bundle+"/info.plist"));
        assert(writer->append(down)&&writer->append(up)&&!read(name));
        assert(!create(name)&&[[NSData dataWithContentsOfFile:path(rawPath)] isEqual:expected]);
        assert(writer->finish(100,100,2)&&read(name)&&[raw isEqual:expected]&&w==100&&h==100&&count==2);
        assert(!writer->append(down));writer.reset();
        NSDictionary *manifest=[NSJSONSerialization JSONObjectWithData:[NSData dataWithContentsOfFile:path(bundle+"/manifest.json")] options:0 error:nil];
        NSDictionary *info=[NSDictionary dictionaryWithContentsOfFile:path(bundle+"/info.plist")];
        std::string expectedDigest;assert(rawDigest(expected,expectedDigest)&&validDigest(expectedDigest));
        assert(manifest.count==10&&[manifest[@"rawSHA256"] isEqual:string(expectedDigest)]&&[manifest[@"recordingFormat"] isEqual:@"ptios_recorded_raw_v1"]&&[manifest[@"entry"] isEqual:path(name+".raw")]&&
            [manifest[@"eventCount"] intValue]==2&&[manifest[@"state"] isEqual:@"complete"]);
        assert(info.count==4&&[info[@"Entry"] isEqual:path(name+".raw")]&&[info[@"RecordingStatus"] isEqual:@"complete"]);
        // Existing approved mobile group repair modes remain eligible.
        assert(chmod(bundle.c_str(),0775)==0&&chmod(rawPath.c_str(),0664)==0&&chmod((bundle+"/manifest.json").c_str(),0664)==0&&
            chmod((bundle+"/info.plist").c_str(),0664)==0&&read(name));
        assert(chmod(rawPath.c_str(),0666)==0&&!read(name));assert(chmod(rawPath.c_str(),0664)==0&&read(name));
        // All data is immutable and rejoined before exposing output; static
        // edits that violate exact canonical metadata or portable stream fail.
        NSData *lastRaw=raw;const auto lastCount=count;
        write(rawPath,data(@"180\n1011000010000200\n"));assert(!read(name)&&raw==lastRaw&&count==lastCount);write(rawPath,expected);
        NSData *validlyEdited=data(@"180\n1011000011000200\n185\n1010000010000200\n");
        TLinkRecordedReplay::Plan editedPlan;
        assert(validlyEdited.length==expected.length&&
            TLinkRecordedReplay::parse(static_cast<const uint8_t *>(validlyEdited.bytes),validlyEdited.length,100,100,2,editedPlan)==TLinkRecordedReplay::Code::OK);
        write(rawPath,validlyEdited);assert(!read(name));write(rawPath,expected);assert(read(name));
        NSData *good=manifestData(name,100,100,2,expectedDigest);
        NSString *duplicate=[NSString stringWithFormat:@"{\"kind\":\"recording\",%@",[string(std::string(static_cast<const char *>(good.bytes),good.length)) substringFromIndex:1]];
        write(bundle+"/manifest.json",data(duplicate));assert(!read(name));write(bundle+"/manifest.json",good);
        write(bundle+"/info.plist",data(@"<?xml version=\"1.0\"?><plist version=\"1.0\"><dict/></plist>"));assert(!read(name));
        write(bundle+"/info.plist",infoData(name));assert(read(name));
        const std::string backup=rawPath+".saved";
        assert(rename(rawPath.c_str(),backup.c_str())==0&&symlink(backup.c_str(),rawPath.c_str())==0&&!read(name));
        assert(unlink(rawPath.c_str())==0&&link(backup.c_str(),rawPath.c_str())==0&&!read(name));
        assert(unlink(rawPath.c_str())==0&&rename(backup.c_str(),rawPath.c_str())==0&&read(name));
        const auto linked=artifact(scripts,stem(2));assert(symlink(bundle.c_str(),linked.c_str())==0&&!read(stem(2))&&!create(stem(2)));assert(unlink(linked.c_str())==0);
        // Empty, active, oversized or incomplete touch streams never acquire a
        // complete manifest. A failed finish also closes the write descriptor.
        auto empty=create(stem(3));assert(empty&&!empty->finish(100,100,0)&&!exists(artifact(scripts,stem(3))+"/manifest.json")&&!empty->append(down));
        auto incomplete=create(stem(4));assert(incomplete&&incomplete->append(data(@"180\n101100001000020"))&&!incomplete->finish(100,100,1)&&
            !exists(artifact(scripts,stem(4))+"/manifest.json"));
        auto tooLarge=create(stem(5));assert(tooLarge&&!tooLarge->append([NSMutableData dataWithLength:MaxRawBytes+1])&&
            !tooLarge->finish(100,100,2)&&!exists(artifact(scripts,stem(5))+"/manifest.json"));
        auto active=create(stem(6));assert(active&&active->append(down));active.reset();assert(!read(stem(6))&&!exists(artifact(scripts,stem(6))+"/manifest.json"));
        // An existing metadata destination is not overwritten, and the
        // manifest is never published when the first metadata publish fails.
        auto existing=create(stem(7));assert(existing&&existing->append(down)&&existing->append(up));
        const std::string existingInfo=artifact(scripts,stem(7))+"/info.plist";write(existingInfo,data(@"sentinel"));
        assert(!existing->finish(100,100,2)&&[[NSData dataWithContentsOfFile:path(existingInfo)] isEqual:data(@"sentinel")]&&
            !exists(artifact(scripts,stem(7))+"/manifest.json"));
        // Rename the fixed recording root while a writer holds its FD. It
        // must fail closed, not append or publish into the replacement.
        auto drift=create(stem(8));assert(drift&&drift->append(down));
        const std::string recording=scripts+"/recording",moved=scripts+"/recording-moved";
        assert(rename(recording.c_str(),moved.c_str())==0);directory(recording);
        assert(!drift->append(up)&&!drift->finish(100,100,2)&&!exists(artifact(scripts,stem(8))));
        assert(rmdir(recording.c_str())==0&&rename(moved.c_str(),recording.c_str())==0&&
            !exists(artifact(scripts,stem(8))+"/manifest.json"));
    }@finally{
        [[NSFileManager defaultManager] removeItemAtPath:temp error:nil];
    }
    std::puts("Recorded artifact Apple fixture: exclusive new bundle, canonical complete metadata, bounded parser, repair modes, links and path drift PASS.");
}}
