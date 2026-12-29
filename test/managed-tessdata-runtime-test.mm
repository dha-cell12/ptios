#import <Foundation/Foundation.h>
#include "../shared/TLinkManagedTessdata.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

namespace T=TLinkManagedTessdata;
static void requireFixture(bool condition,const char *stage,const char *subject="none"){
    if(!condition)fprintf(stderr,"managed-tessdata fixture precondition failed: stage=%s subject=%s\n",stage,subject);
    assert(condition);
}
static void checkCopiedModel(NSString *file,const T::Model &model,dev_t device){
    // Fixture-only independent metadata and one-shot digest of actual copied
    // bytes. The production resolver continues to use bounded streaming reads
    // and descriptor/named-inode rejoin checks.
    struct stat stamp={};
    requireFixture(lstat(file.fileSystemRepresentation,&stamp)==0,"copied_lstat",model.language);
    requireFixture(S_ISREG(stamp.st_mode),"copied_regular",model.language);
    requireFixture(stamp.st_nlink==1,"copied_single_link",model.language);
    requireFixture((stamp.st_mode&0777)==0644,"copied_mode_0644",model.language);
    requireFixture(stamp.st_dev==device,"copied_same_device",model.language);
    requireFixture(stamp.st_size>=0&&uint64_t(stamp.st_size)==model.bytes,"copied_size",model.language);
    NSData *bytes=[NSData dataWithContentsOfFile:file options:NSDataReadingMappedIfSafe error:nil];
    requireFixture(bytes&&bytes.length==model.bytes&&bytes.length<=UINT32_MAX,"copied_read_size",model.language);
    unsigned char digest[CC_SHA256_DIGEST_LENGTH]={};
    requireFixture(CC_SHA256(bytes.bytes,CC_LONG(bytes.length),digest)==digest,"copied_digest",model.language);
    constexpr char hex[]="0123456789abcdef";
    char encoded[CC_SHA256_DIGEST_LENGTH*2+1]={};
    for(size_t i=0;i<sizeof(digest);++i){
        encoded[2*i]=hex[digest[i]>>4];encoded[2*i+1]=hex[digest[i]&15];
    }
    requireFixture(std::strcmp(encoded,model.sha256)==0,"copied_sha256",model.language);
}
static void expectStatus(const char *label,NSString *anchor,NSString *language,NSString *data,
    const T::Stop &stop,T::Status expected){
    NSString *out=@"fixture-output-must-be-replaced-or-cleared";
    const auto actual=T::verify(anchor,language,&out,stop);
    if(actual!=expected){
        fprintf(stderr,"managed-tessdata fixture status: case=%s expected=%s actual=%s\n",label,T::name(expected),T::name(actual));
        // Isolate model verification from the directory/anchor join if a
        // supposed success actually reports an error. Diagnostic only: never
        // turn a failed whole-anchor verification into a fixture success.
        if(expected==T::Status::Ready&&data.length){
            T::FD directory(open(data.fileSystemRepresentation,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
            if(directory.get()<0)fprintf(stderr,"managed-tessdata fixture model diagnostic: case=%s directory_open_failed\n",label);
            else{
                for(const auto &model:T::Models){
                    struct stat stamp={};
                    const auto fileStatus=T::verifyFile(directory.get(),model,[]{return false;},stamp);
                    fprintf(stderr,"managed-tessdata fixture model diagnostic: case=%s model=%s status=%s\n",
                        label,model.language,T::name(fileStatus));
                }
            }
        }
    }
    assert(actual==expected);
    if(expected!=T::Status::Ready){
        requireFixture(out==nil,"refusal_clears_output",label);return;
    }
    requireFixture(out.length>0&&data.length>0,"ready_nonempty_path",label);
    // Production returns the POSIX realpath of the trusted host anchor plus
    // its descriptor-validated child components. Foundation's path spelling
    // may normalize /private/var differently on macOS. Compare the canonical
    // POSIX bytes directly; a noncanonical alias is not accepted as success.
    char canonical[PATH_MAX]={};
    requireFixture(realpath(data.fileSystemRepresentation,canonical)!=nullptr,"expected_posix_realpath",label);
    const char *actualPath=out.fileSystemRepresentation;
    const bool canonicalMatch=actualPath&&std::strcmp(actualPath,canonical)==0;
    requireFixture(canonicalMatch,"returned_canonical_posix_path",label);
    struct stat expectedStamp={},actualStamp={};
    requireFixture(stat(data.fileSystemRepresentation,&expectedStamp)==0&&S_ISDIR(expectedStamp.st_mode),
        "expected_directory_identity",label);
    requireFixture(lstat(actualPath,&actualStamp)==0&&S_ISDIR(actualStamp.st_mode),
        "returned_directory_identity",label);
    requireFixture(expectedStamp.st_dev==actualStamp.st_dev&&expectedStamp.st_ino==actualStamp.st_ino,
        "same_directory_device_inode",label);
}

int main(int argc,char **argv){@autoreleasepool{
    assert(argc==2);
    NSString *source=[NSString stringWithUTF8String:argv[1]];
    NSString *scratch=[NSTemporaryDirectory() stringByAppendingPathComponent:
        [NSString stringWithFormat:@"ptios-managed-model-%@",NSUUID.UUID.UUIDString]];
    NSString *anchor=[scratch stringByAppendingPathComponent:@"package"];
    NSString *alias=[scratch stringByAppendingPathComponent:@"bootstrap-anchor-alias"];
    NSFileManager *fm=NSFileManager.defaultManager;
    requireFixture([fm createDirectoryAtPath:scratch withIntermediateDirectories:NO attributes:@{NSFilePosixPermissions:@0755} error:nil],
        "create_scratch");
    NSString *parent=[anchor stringByAppendingPathComponent:@"tesseract"];
    NSString *data=[parent stringByAppendingPathComponent:@"tessdata"];
    @try{
        using namespace TLinkManagedTessdata;
        requireFixture([fm createDirectoryAtPath:data withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0755} error:nil],
            "create_managed_dirs");
        requireFixture(chmod(anchor.fileSystemRepresentation,0755)==0&&chmod(parent.fileSystemRepresentation,0755)==0&&
            chmod(data.fileSystemRepresentation,0755)==0,"managed_dirs_0755");
        struct stat anchorStamp={},parentStamp={},dataStamp={};
        requireFixture(lstat(anchor.fileSystemRepresentation,&anchorStamp)==0&&S_ISDIR(anchorStamp.st_mode)&&
            (anchorStamp.st_mode&0777)==0755,"anchor_directory");
        requireFixture(lstat(parent.fileSystemRepresentation,&parentStamp)==0&&S_ISDIR(parentStamp.st_mode)&&
            (parentStamp.st_mode&0777)==0755,"parent_directory");
        requireFixture(lstat(data.fileSystemRepresentation,&dataStamp)==0&&S_ISDIR(dataStamp.st_mode)&&
            (dataStamp.st_mode&0777)==0755,"data_directory");
        requireFixture(anchorStamp.st_dev==parentStamp.st_dev&&parentStamp.st_dev==dataStamp.st_dev,"same_directory_device");
        const Stop running=[] {return false;};
        expectStatus("missing_eng",anchor,@"eng",nil,running,Status::Missing);
        expectStatus("unknown_language",anchor,@"nonexistent",nil,running,Status::UnsupportedLanguage);
        expectStatus("duplicate_language",anchor,@"eng+eng",nil,running,Status::UnsupportedLanguage);
        for(const auto &model:Models){
            NSString *filename=[NSString stringWithUTF8String:model.filename];
            NSString *to=[data stringByAppendingPathComponent:filename];
            requireFixture([fm copyItemAtPath:[source stringByAppendingPathComponent:filename] toPath:to error:nil],
                "copy_model",model.language);
            requireFixture(chmod(to.fileSystemRepresentation,0644)==0,"chmod_model",model.language);
            checkCopiedModel(to,model,dataStamp.st_dev);
        }
        expectStatus("ready_eng",anchor,@"eng",data,running,Status::Ready);
        expectStatus("ready_vie",anchor,@"vie",data,running,Status::Ready);
        expectStatus("ready_eng_vie",anchor,@"eng+vie",data,running,Status::Ready);
        expectStatus("ready_vie_eng",anchor,@"vie+eng",data,running,Status::Ready);
        // Host-selected bootstrap anchors may be symlink aliases (RootHide).
        // Only this outer anchor is canonicalized; the package children below
        // continue to reject symlinks and hard links.
        requireFixture(symlink(anchor.fileSystemRepresentation,alias.fileSystemRepresentation)==0,"create_trusted_anchor_alias");
        expectStatus("ready_trusted_anchor_alias",alias,@"eng+vie",data,running,Status::Ready);
        requireFixture(unlink(alias.fileSystemRepresentation)==0,"remove_trusted_anchor_alias");
        unsigned checks=0;const Stop cancelled=[&]{return ++checks>4;};
        expectStatus("cancelled",anchor,@"eng",nil,cancelled,Status::Stopped);
        NSString *eng=[data stringByAppendingPathComponent:@"eng.traineddata"];
        NSString *backup=[data stringByAppendingPathComponent:@"eng.backup"];
        const char *path=eng.fileSystemRepresentation,*saved=backup.fileSystemRepresentation;
        assert(rename(path,saved)==0);
        expectStatus("composite_missing_eng",anchor,@"eng+vie",nil,running,Status::Missing);
        assert(symlink(saved,path)==0);
        expectStatus("model_symlink",anchor,@"eng",nil,running,Status::Corrupt);
        assert(unlink(path)==0&&link(saved,path)==0);
        expectStatus("model_hardlink",anchor,@"eng",nil,running,Status::Corrupt);
        assert(unlink(path)==0&&rename(saved,path)==0);
        assert(chmod(path,0664)==0);
        expectStatus("model_group_write",anchor,@"eng",nil,running,Status::Corrupt);
        assert(chmod(path,0646)==0);
        expectStatus("model_other_write",anchor,@"eng",nil,running,Status::Corrupt);
        assert(chmod(path,0644)==0);
        NSArray<NSString *> *dirs=@[anchor,parent,data];
        const char *directoryCases[]={"package_directory_group_write_anchor","package_directory_group_write_parent","package_directory_group_write_data"};
        for(NSUInteger i=0;i<dirs.count;++i){
            NSString *dir=dirs[i];
            assert(chmod(dir.fileSystemRepresentation,0775)==0);
            expectStatus(directoryCases[i],anchor,@"eng",nil,running,Status::Corrupt);
            assert(chmod(dir.fileSystemRepresentation,0755)==0);
        }
        int fd=open(path,O_RDWR|O_NOFOLLOW);assert(fd>=0);
        unsigned char first=0;assert(pread(fd,&first,1,0)==1);
        const unsigned char changed=first^0x80;
        assert(pwrite(fd,&changed,1,0)==1&&close(fd)==0);
        expectStatus("eng_same_size_tamper",anchor,@"eng",nil,running,Status::Corrupt);
        expectStatus("composite_same_size_tamper",anchor,@"eng+vie",nil,running,Status::Corrupt);
        expectStatus("untampered_vie_only",anchor,@"vie",data,running,Status::Ready);
        fd=open(path,O_RDWR|O_NOFOLLOW);assert(fd>=0&&pwrite(fd,&first,1,0)==1&&close(fd)==0);
        expectStatus("ready_after_byte_restore",anchor,@"eng",data,running,Status::Ready);
        NSString *other=[anchor stringByAppendingPathComponent:@"moved"];
        assert(rename(parent.fileSystemRepresentation,other.fileSystemRepresentation)==0&&
            symlink(other.fileSystemRepresentation,parent.fileSystemRepresentation)==0);
        expectStatus("tesseract_child_symlink",anchor,@"eng",nil,running,Status::Corrupt);
        assert(unlink(parent.fileSystemRepresentation)==0&&rename(other.fileSystemRepresentation,parent.fileSystemRepresentation)==0);
        NSString *movedData=[parent stringByAppendingPathComponent:@"moved-tessdata"];
        assert(rename(data.fileSystemRepresentation,movedData.fileSystemRepresentation)==0&&
            symlink(movedData.fileSystemRepresentation,data.fileSystemRepresentation)==0);
        expectStatus("tessdata_child_symlink",anchor,@"eng",nil,running,Status::Corrupt);
        assert(unlink(data.fileSystemRepresentation)==0&&rename(movedData.fileSystemRepresentation,data.fileSystemRepresentation)==0);
        expectStatus("ready_after_directory_restore",anchor,@"eng+vie",data,running,Status::Ready);
    }@finally{
        // Do not follow or remove outside the unique fixture scratch directory.
        struct stat linkStamp={};
        if(lstat(alias.fileSystemRepresentation,&linkStamp)==0){
            assert(S_ISLNK(linkStamp.st_mode)&&unlink(alias.fileSystemRepresentation)==0);
        }
        assert([fm removeItemAtPath:scratch error:nil]);
    }
    puts("Managed Tesseract package runtime: exact copied official model bytes, POSIX canonical path and directory identity, trusted anchor alias, composite, missing, corrupt, symlink/hardlink, writable, cancelled; no vendor engine or device qualification.");
    return 0;
}}
