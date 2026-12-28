#import <Foundation/Foundation.h>
#include "../shared/TLinkManagedTessdata.h"
#include <cassert>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc,char **argv){@autoreleasepool{
    assert(argc==2);
    NSString *source=[NSString stringWithUTF8String:argv[1]];
    NSString *anchor=[NSTemporaryDirectory() stringByAppendingPathComponent:
        [NSString stringWithFormat:@"ptios-managed-model-%@",NSUUID.UUID.UUIDString]];
    NSFileManager *fm=NSFileManager.defaultManager;
    assert([fm createDirectoryAtPath:anchor withIntermediateDirectories:NO attributes:@{NSFilePosixPermissions:@0755} error:nil]);
    NSString *parent=[anchor stringByAppendingPathComponent:@"tesseract"];
    NSString *data=[parent stringByAppendingPathComponent:@"tessdata"];
    @try{
        using namespace TLinkManagedTessdata;
        assert([fm createDirectoryAtPath:data withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0755} error:nil]);
        assert(chmod(parent.fileSystemRepresentation,0755)==0&&chmod(data.fileSystemRepresentation,0755)==0);
        const Stop running=[] {return false;};
        NSString *out=nil;
        assert(verify(anchor,@"eng",&out,running)==Status::Missing&&!out);
        assert(verify(anchor,@"nonexistent",&out,running)==Status::UnsupportedLanguage&&!out);
        assert(verify(anchor,@"eng+eng",&out,running)==Status::UnsupportedLanguage&&!out);
        for(const auto &model:Models){
            NSString *filename=[NSString stringWithUTF8String:model.filename];
            NSString *to=[data stringByAppendingPathComponent:filename];
            assert([fm copyItemAtPath:[source stringByAppendingPathComponent:filename] toPath:to error:nil]);
            assert(chmod(to.fileSystemRepresentation,0644)==0);
        }
        assert(verify(anchor,@"eng",&out,running)==Status::Ready&&[out isEqual:[data stringByResolvingSymlinksInPath]]);
        assert(verify(anchor,@"vie",&out,running)==Status::Ready&&out.length);
        assert(verify(anchor,@"eng+vie",&out,running)==Status::Ready&&out.length);
        assert(verify(anchor,@"vie+eng",&out,running)==Status::Ready&&out.length);
        unsigned checks=0;const Stop cancelled=[&]{return ++checks>4;};
        assert(verify(anchor,@"eng",&out,cancelled)==Status::Stopped&&!out);
        NSString *eng=[data stringByAppendingPathComponent:@"eng.traineddata"];
        NSString *backup=[data stringByAppendingPathComponent:@"eng.backup"];
        const char *path=eng.fileSystemRepresentation,*saved=backup.fileSystemRepresentation;
        assert(rename(path,saved)==0);
        assert(verify(anchor,@"eng+vie",&out,running)==Status::Missing&&!out);
        assert(symlink(saved,path)==0);
        assert(verify(anchor,@"eng",&out,running)==Status::Corrupt&&!out);
        assert(unlink(path)==0&&link(saved,path)==0);
        assert(verify(anchor,@"eng",&out,running)==Status::Corrupt&&!out);
        assert(unlink(path)==0&&rename(saved,path)==0);
        assert(chmod(path,0664)==0);
        assert(verify(anchor,@"eng",&out,running)==Status::Corrupt&&!out);
        assert(chmod(path,0644)==0);
        int fd=open(path,O_RDWR|O_NOFOLLOW);assert(fd>=0);
        unsigned char first=0;assert(pread(fd,&first,1,0)==1);
        const unsigned char changed=first^0x80;
        assert(pwrite(fd,&changed,1,0)==1&&close(fd)==0);
        assert(verify(anchor,@"eng",&out,running)==Status::Corrupt&&!out);
        fd=open(path,O_RDWR|O_NOFOLLOW);assert(fd>=0&&pwrite(fd,&first,1,0)==1&&close(fd)==0);
        assert(verify(anchor,@"eng",&out,running)==Status::Ready&&out.length);
        NSString *other=[anchor stringByAppendingPathComponent:@"moved"];
        assert(rename(parent.fileSystemRepresentation,other.fileSystemRepresentation)==0&&
            symlink(other.fileSystemRepresentation,parent.fileSystemRepresentation)==0);
        assert(verify(anchor,@"eng",&out,running)==Status::Corrupt&&!out);
        assert(unlink(parent.fileSystemRepresentation)==0&&rename(other.fileSystemRepresentation,parent.fileSystemRepresentation)==0);
        assert(verify(anchor,@"eng+vie",&out,running)==Status::Ready&&out.length);
    }@finally{
        assert([fm removeItemAtPath:anchor error:nil]);
    }
    puts("Managed Tesseract package runtime: exact official model bytes, composite, missing, corrupt, symlink/hardlink, writable, cancelled; no vendor engine or device qualification.");
    return 0;
}}
