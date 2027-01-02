#import "TLinkJSManifest.h"
#include "TLinkJSContract.h"
#include "TLinkJSStorageCreatePOSIX.h"
#include "TLinkJSStorageCore.h"
#include "TLinkJSStorageListDarwin.h"
#include "TLinkJSStorageStatDarwin.h"
#include "TLinkJSStorageDigestDarwin.h"
#include "TLinkJSImageCore.h"
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cmath>
#include <algorithm>
#include <vector>
#include <string>

static NSError *TLinkJSBundleError(NSString *code, NSString *message) {
    return [NSError errorWithDomain:@"com.tlinkauto.js-sdk-v2" code:2
        userInfo:@{NSLocalizedDescriptionKey:message, @"code":code}];
}
static BOOL TLinkJSReject(NSError **error, NSString *code, NSString *message) {
    if (error) *error = TLinkJSBundleError(code, message);
    return NO;
}
static BOOL TLinkJSRelativePath(NSString *path) {
    if (![path isKindOfClass:NSString.class] || !path.length || path.length > 1024 ||
        [path hasPrefix:@"/"] || [path rangeOfString:@"\\"].location != NSNotFound ||
        [path rangeOfString:@":"].location != NSNotFound ||
        [path rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location != NSNotFound) return NO;
    for (NSString *part in [path componentsSeparatedByString:@"/"])
        if (!part.length || [part isEqualToString:@"."] || [part isEqualToString:@".."]) return NO;
    return YES;
}
static BOOL TLinkJSStringList(id value) {
    if (![value isKindOfClass:NSArray.class] || [value count] > 128) return NO;
    NSMutableSet *names = [NSMutableSet set];
    NSCharacterSet *invalid = [[NSCharacterSet characterSetWithCharactersInString:
        @"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789."] invertedSet];
    for (id name in value) {
        if (![name isKindOfClass:NSString.class] || ![name length] || [name length] > 128 ||
            [name rangeOfCharacterFromSet:invalid].location != NSNotFound || [names containsObject:name] ||
            [name rangeOfString:@"^[a-z][a-zA-Z0-9]*(\\.[a-z][a-zA-Z0-9]*)*$" options:NSRegularExpressionSearch].location==NSNotFound) return NO;
        [names addObject:name];
    }
    return YES;
}
BOOL TLinkJSValidateManifestV2(NSDictionary *manifest, NSError **error) {
    if (![manifest isKindOfClass:NSDictionary.class]) return TLinkJSReject(error,@"invalid_argument",@"Manifest must be an object");
    NSSet *allowed = [NSSet setWithArray:@[@"name", @"runtime", @"apiVersion", @"entry", @"coordinateSpace",
        @"execution", @"profile", @"requiredCapabilities", @"optionalCapabilities", @"uiTargets", @"uiPublicKeypadTargets"]];
    for (id key in manifest) if (![allowed containsObject:key])
        return TLinkJSReject(error,@"invalid_argument",@"Unknown manifest field");
    id version = manifest[@"apiVersion"];
    if (![version isKindOfClass:NSNumber.class] || CFGetTypeID((__bridge CFTypeRef)version) == CFBooleanGetTypeID() ||
        [version doubleValue] != TLinkJSSDK::ContractVersion)
        return TLinkJSReject(error,@"unsupported",@"JavaScript apiVersion must be numeric 2");
    if (![manifest[@"name"] isKindOfClass:NSString.class] || ![manifest[@"name"] length] || [manifest[@"name"] length] > 128 ||
        [manifest[@"name"] rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location != NSNotFound ||
        ![manifest[@"runtime"] isEqual:@"javascriptcore"] || ![manifest[@"coordinateSpace"] isEqual:@"native-pixels"] ||
        ![@[@"auto",@"native",@"helper"] containsObject:manifest[@"execution"]] ||
        ![@[@"core",@"rich"] containsObject:manifest[@"profile"]])
        return TLinkJSReject(error,@"invalid_argument",@"Invalid manifest runtime, coordinateSpace, execution or profile");
    NSString *entry = manifest[@"entry"];
    if (!TLinkJSRelativePath(entry) || ![[entry pathExtension] isEqualToString:@"js"])
        return TLinkJSReject(error,@"invalid_argument",@"Manifest entry must be a bundle-relative .js path");
    if (!TLinkJSStringList(manifest[@"requiredCapabilities"]) || !TLinkJSStringList(manifest[@"optionalCapabilities"]))
        return TLinkJSReject(error,@"invalid_argument",@"Capability lists must contain unique bounded names");
    id targets=manifest[@"uiTargets"];
    if(targets){
        if(![targets isKindOfClass:NSArray.class]||![targets count]||[targets count]>16)
            return TLinkJSReject(error,@"invalid_argument",@"uiTargets must be a bounded exact app list");
        NSMutableSet *seen=[NSMutableSet set];
        NSCharacterSet *invalid=[[NSCharacterSet characterSetWithCharactersInString:
            @"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-"] invertedSet];
        for(id target in targets){
            if(![target isKindOfClass:NSString.class]||[target length]>255||
                [target rangeOfCharacterFromSet:invalid].location!=NSNotFound||
                [target isEqual:@"com.apple.springboard"]||[seen containsObject:target]||
                [target rangeOfString:@"^[A-Za-z0-9][A-Za-z0-9_-]*(\\.[A-Za-z0-9][A-Za-z0-9_-]*)+$" options:NSRegularExpressionSearch].location==NSNotFound)
                return TLinkJSReject(error,@"invalid_argument",@"Invalid or duplicate exact UI target");
            [seen addObject:target];
        }
    }
    id keypad=manifest[@"uiPublicKeypadTargets"];
    if(keypad){
        if(![targets isKindOfClass:NSArray.class]||![keypad isKindOfClass:NSArray.class]||![keypad count]||[keypad count]>16)
            return TLinkJSReject(error,@"invalid_argument",@"Public keypads must be an explicit UI target subset");
        NSMutableSet *seen=[NSMutableSet set];
        for(id target in keypad){
            if(![target isKindOfClass:NSString.class]||![targets containsObject:target]||[seen containsObject:target])
                return TLinkJSReject(error,@"invalid_argument",@"Invalid or duplicate public keypad target");
            [seen addObject:target];
        }
    }
    NSSet *required = [NSSet setWithArray:manifest[@"requiredCapabilities"]];
    for (NSString *name in manifest[@"optionalCapabilities"]) if ([required containsObject:name])
        return TLinkJSReject(error,@"invalid_argument",@"Required and optional capabilities must be disjoint");
    return YES;
}

// Foundation checks the grammar. This pass additionally rejects duplicate
// decoded object keys (including escaped aliases) and excessive nesting.
static id TLinkJSStrictJSON(NSData *data, NSError **error) {
    const uint8_t *bytes=static_cast<const uint8_t *>(data.bytes);
    if(data.length>=3&&bytes[0]==0xef&&bytes[1]==0xbb&&bytes[2]==0xbf){TLinkJSReject(error,@"invalid_argument",@"JSON must be strict UTF-8 without BOM");return nil;}
    NSString *source = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    if (!source || (source.length && [source characterAtIndex:0] == 0xfeff)) {
        TLinkJSReject(error,@"invalid_argument",@"JSON must be strict UTF-8 without BOM"); return nil;
    }
    NSUInteger depth=0;bool quoted=false,escaped=false;
    for(NSUInteger i=0;i<source.length;++i){
        const unichar c=[source characterAtIndex:i];
        if(quoted){if(escaped)escaped=false;else if(c==92)escaped=true;else if(c==34)quoted=false;continue;}
        if(c==34){quoted=true;continue;}
        if(c==123||c==91){if(++depth>64){TLinkJSReject(error,@"output_limit",@"JSON nesting exceeds 64");return nil;}}
        else if(c==125||c==93){if(!depth){TLinkJSReject(error,@"invalid_argument",@"Invalid JSON nesting");return nil;}--depth;}
    }
    id value = [NSJSONSerialization JSONObjectWithData:data options:NSJSONReadingFragmentsAllowed error:error];
    if (!value) return nil;
    NSMutableArray *objects = [NSMutableArray array];
    NSMutableArray<NSNumber *> *keys = [NSMutableArray array];
    for (NSUInteger i=0;i<source.length;++i) {
        unichar c = [source characterAtIndex:i];
        if (c=='{' || c=='[') {
            if (objects.count == 64) {TLinkJSReject(error,@"output_limit",@"JSON nesting exceeds 64"); return nil;}
            [objects addObject:c=='{'?(id)[NSMutableSet set]:(id)NSNull.null];
            [keys addObject:@(c=='{')];
        } else if (c=='}' || c==']') {
            [objects removeLastObject]; [keys removeLastObject];
        } else if (c==',') {
            if (objects.lastObject != NSNull.null && objects.count) keys[keys.count-1]=@YES;
        } else if (c=='"') {
            NSUInteger start=i;
            for (++i;i<source.length;++i) {
                unichar next=[source characterAtIndex:i];
                if (next=='\\') ++i;
                else if (next=='"') break;
            }
            if (keys.lastObject.boolValue) {
                NSString *quoted=[source substringWithRange:NSMakeRange(start,i-start+1)];
                NSData *encoded=[[NSString stringWithFormat:@"[%@]",quoted] dataUsingEncoding:NSUTF8StringEncoding];
                NSArray *decoded=[NSJSONSerialization JSONObjectWithData:encoded options:0 error:nil];
                NSString *key=decoded.firstObject;
                NSMutableSet *seen=objects.lastObject;
                if (!key || [seen containsObject:key]) {TLinkJSReject(error,@"invalid_argument",@"Duplicate JSON object key");return nil;}
                [seen addObject:key];keys[keys.count-1]=@NO;
            }
        }
    }
    return value;
}

struct TLinkJSFD {
    int value;
    explicit TLinkJSFD(int fd=-1):value(fd){}
    ~TLinkJSFD(){if(value>=0)close(value);}
    TLinkJSFD(const TLinkJSFD &)=delete;
    TLinkJSFD &operator=(const TLinkJSFD &)=delete;
};


static bool TLinkJSStorageStop(NSString *(^stop)(void),NSError **error){
    NSString *code=stop?stop():@"cancelled";
    if(!code)return false;
    TLinkJSReject(error,code,@"Storage read stopped");return true;
}
static BOOL TLinkJSStoragePath(NSString *path){
    if(!TLinkJSRelativePath(path)||path.length>1016||![path dataUsingEncoding:NSUTF8StringEncoding])return NO;
    NSArray<NSString *> *parts=[path componentsSeparatedByString:@"/"];
    if(parts.count>64)return NO; // Bound retained directory descriptors.
    for(NSString *part in parts)if([part lengthOfBytesUsingEncoding:NSUTF8StringEncoding]>255||
        [part.lowercaseString hasPrefix:@".ptios-sdk-stage-"])return NO;
    return YES;
}
static bool TLinkJSIdentity(const struct stat &a,const struct stat &b){return a.st_dev==b.st_dev&&a.st_ino==b.st_ino;}
static NSString *TLinkJSStorageOpenCode(int code){
    return code==ENOENT?@"not_found":(code==EACCES||code==EPERM)?@"permission_denied":
        (code==ELOOP||code==ENOTDIR)?@"invalid_argument":@"backend_unavailable";
}
class TLinkJSStorageWalk{
    std::vector<int> directories_;
    NSArray<NSString *> *parts_;
    TLinkJSFD file_;
public:
    struct stat initial{},namedInitial{};
    ~TLinkJSStorageWalk(){for(int fd:directories_)close(fd);}
    int fd()const{return file_.value;}
    int release(){int fd=file_.value;file_.value=-1;return fd;}
    bool recheck(NSError **error)const{
        struct stat opened{},named{};
        for(size_t i=1;i<directories_.size();++i){
            if(fstat(directories_[i],&opened)!=0||fstatat(directories_[i-1],[parts_[i-1] fileSystemRepresentation],&named,AT_SYMLINK_NOFOLLOW)!=0||
                !S_ISDIR(opened.st_mode)||!S_ISDIR(named.st_mode)||!TLinkJSIdentity(opened,named)){
                TLinkJSReject(error,@"context_changed",@"Storage directory changed");return false;
            }
        }
        if(fstat(file_.value,&opened)!=0||fstatat(directories_.back(),parts_.lastObject.fileSystemRepresentation,&named,AT_SYMLINK_NOFOLLOW)!=0||
            !S_ISREG(opened.st_mode)||!S_ISREG(named.st_mode)||!TLinkJSIdentity(initial,opened)||!TLinkJSIdentity(opened,named)||
            opened.st_nlink!=1||named.st_nlink!=1){
            TLinkJSReject(error,@"context_changed",@"Storage file identity changed");return false;
        }
        return true;
    }
    bool statSnapshot(struct stat &out,NSString *(^stop)(void),NSError **error)const{
        using namespace TLinkJSSDK::Storage;
        out={};struct stat opened{},named{};
        if(TLinkJSStorageStop(stop,error))return false;
        if(!recheck(error))return false;
        if(fstat(file_.value,&opened)!=0||
            fstatat(directories_.back(),parts_.lastObject.fileSystemRepresentation,&named,AT_SYMLINK_NOFOLLOW)!=0||
            !sameFileStat(namedInitial,initial)||!sameFileStat(initial,opened)||!sameFileStat(opened,named)){
            TLinkJSReject(error,@"context_changed",@"Storage file changed while observing metadata");return false;
        }
        if(!recheck(error))return false;
        // Sample again after ancestor/identity rejoin. No result is published
        // when a same-inode mutation was observable during either boundary.
        struct stat finalOpened{},finalNamed{};
        if(fstat(file_.value,&finalOpened)!=0||
            fstatat(directories_.back(),parts_.lastObject.fileSystemRepresentation,&finalNamed,AT_SYMLINK_NOFOLLOW)!=0||
            !sameFileStat(opened,finalOpened)||!sameFileStat(finalOpened,finalNamed)){
            TLinkJSReject(error,@"context_changed",@"Storage file changed while observing metadata");return false;
        }
        out=finalOpened;return true;
    }
    bool open(int root,NSString *relative,NSString *(^stop)(void),NSError **error,NSString *folder=@"storage"){
        if(!TLinkJSStoragePath(relative)){TLinkJSReject(error,@"invalid_argument",@"Invalid storage-relative path");return false;}
        if(TLinkJSStorageStop(stop,error))return false;
        parts_=[[folder stringByAppendingFormat:@"/%@",relative] componentsSeparatedByString:@"/"];
        directories_.reserve(parts_.count);
        TLinkJSFD rootCopy(fcntl(root,F_DUPFD_CLOEXEC,0));
        if(rootCopy.value<0){TLinkJSReject(error,@"backend_unavailable",@"Bundle descriptor unavailable");return false;}
        directories_.push_back(rootCopy.value);rootCopy.value=-1;
        for(NSUInteger i=0;i+1<parts_.count;++i){
            if(TLinkJSStorageStop(stop,error))return false;
            TLinkJSFD child(openat(directories_.back(),[parts_[i] fileSystemRepresentation],O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW));
            if(child.value<0){TLinkJSReject(error,TLinkJSStorageOpenCode(errno),@"Storage directory open failed");return false;}
            directories_.push_back(child.value);child.value=-1;
        }
        if(TLinkJSStorageStop(stop,error))return false;
        // Refuse known special files before even opening them; compare the actual descriptor after open.
        const char *leaf=parts_.lastObject.fileSystemRepresentation;struct stat named{};
        if(fstatat(directories_.back(),leaf,&named,AT_SYMLINK_NOFOLLOW)!=0){TLinkJSReject(error,TLinkJSStorageOpenCode(errno),@"Storage leaf unavailable");return false;}
        if(!S_ISREG(named.st_mode)){TLinkJSReject(error,@"invalid_argument",@"Storage file must be regular");return false;}
        if(named.st_nlink!=1){TLinkJSReject(error,@"permission_denied",@"Hard-linked storage file refused");return false;}
        namedInitial=named;
        file_.value=openat(directories_.back(),leaf,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        if(file_.value<0){TLinkJSReject(error,TLinkJSStorageOpenCode(errno),@"Storage leaf open failed");return false;}
        if(fstat(file_.value,&initial)!=0||!S_ISREG(initial.st_mode)||!TLinkJSIdentity(initial,named)){
            TLinkJSReject(error,@"context_changed",@"Storage leaf changed during open");return false;
        }
        if(initial.st_nlink!=1){TLinkJSReject(error,@"permission_denied",@"Hard-linked storage file refused");return false;}
        return !TLinkJSStorageStop(stop,error)&&recheck(error);
    }
};
static NSString *TLinkJSExactUTF8(NSData *data){
    if(!data.length)return @"";
    const UInt8 *bytes=static_cast<const UInt8 *>(data.bytes);NSUInteger prefix=0;
    while(data.length-prefix>=3&&bytes[prefix]==0xef&&bytes[prefix+1]==0xbb&&bytes[prefix+2]==0xbf)prefix+=3;
    CFStringRef value=CFStringCreateWithBytes(kCFAllocatorDefault,bytes+prefix,
        static_cast<CFIndex>(data.length-prefix),kCFStringEncodingUTF8,false);
    NSString *text=CFBridgingRelease(value);if(!text||!prefix)return text;
    NSString *leading=[@"" stringByPaddingToLength:prefix/3 withString:@"\ufeff" startingAtIndex:0];
    return [leading stringByAppendingString:text];
}


class TLinkJSStorageWriteWalk{
    std::vector<int> directories_;
    NSArray<NSString *> *parts_;
    uid_t owner_=0;
    dev_t device_=0;
public:
    ~TLinkJSStorageWriteWalk(){for(int fd:directories_)close(fd);}
    int parent()const{return directories_.back();}
    uid_t owner()const{return owner_;}
    dev_t device()const{return device_;}
    const char *leaf()const{return parts_.lastObject.fileSystemRepresentation;}
    bool recheck(NSError **error)const{
        using namespace TLinkJSStorageCreatePOSIX;
        struct stat opened{},named{};
        if(fstat(directories_[0],&opened)!=0||!directory(opened,device_,owner_))
            return TLinkJSReject(error,@"context_changed",@"Scripts root changed");
        for(size_t i=1;i<directories_.size();++i){
            if(fstat(directories_[i],&opened)!=0||fstatat(directories_[i-1],[parts_[i-1] fileSystemRepresentation],&named,AT_SYMLINK_NOFOLLOW)!=0||
                !directory(opened,device_,owner_)||!directory(named,device_,owner_)||!identity(opened,named))
                return TLinkJSReject(error,@"context_changed",@"Storage parent changed");
        }
        return true;
    }
    bool open(int scripts,int bundle,NSString *bundleRelative,NSString *relative,NSString *(^stop)(void),NSError **error){
        using namespace TLinkJSStorageCreatePOSIX;
        if(!eligibleOwner(owner_))return TLinkJSReject(error,@"permission_denied",@"Invalid storage owner");
        if(scripts<0||bundle<0||!TLinkJSRelativePath(bundleRelative))return TLinkJSReject(error,@"permission_denied",@"No native write admission");
        if(!TLinkJSStoragePath(relative))return TLinkJSReject(error,@"invalid_argument",@"Invalid storage-relative path");
        if(TLinkJSStorageStop(stop,error))return false;
        NSArray<NSString *> *bundleParts=[bundleRelative componentsSeparatedByString:@"/"];
        if(bundleParts.count>64)return TLinkJSReject(error,@"invalid_argument",@"Bundle path too deep");
        parts_=[[[bundleRelative stringByAppendingString:@"/storage/"] stringByAppendingString:relative] componentsSeparatedByString:@"/"];
        directories_.reserve(parts_.count);
        TLinkJSFD root(fcntl(scripts,F_DUPFD_CLOEXEC,0));
        struct stat rootStat{},bundleStat{};
        if(root.value<0||fstat(root.value,&rootStat)!=0||fstat(bundle,&bundleStat)!=0)
            return TLinkJSReject(error,@"context_changed",@"Native scripts descriptor unavailable");
        device_=rootStat.st_dev;
        if(!directory(rootStat,device_,owner_)||!directory(bundleStat,device_,owner_))
            return TLinkJSReject(error,@"permission_denied",@"Unsafe scripts or project owner/mode");
        directories_.push_back(root.value);root.value=-1;
        for(NSUInteger i=0;i+1<parts_.count;++i){
            if(TLinkJSStorageStop(stop,error))return false;
            const char *part=[parts_[i] fileSystemRepresentation];
            TLinkJSFD next(openat(directories_.back(),part,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));
            if(next.value<0)return TLinkJSReject(error,i<bundleParts.count?@"context_changed":TLinkJSStorageOpenCode(errno),@"Storage parent unavailable");
            struct stat opened{};
            if(fstat(next.value,&opened)!=0||!directory(opened,device_,owner_))
                return TLinkJSReject(error,@"permission_denied",@"Unsafe storage directory owner/mode");
            if(i+1==bundleParts.count&&!identity(opened,bundleStat))return TLinkJSReject(error,@"context_changed",@"Project identity changed");
            directories_.push_back(next.value);next.value=-1;
        }
        return !TLinkJSStorageStop(stop,error)&&recheck(error);
    }
};

// Error envelopes never include the destination, producer bytes, or private error text.
static NSDictionary *TLinkJSStorageCreateFailure(NSString *code,NSString *reason,BOOL cleanup,BOOL uncertain){
    NSMutableDictionary *reply=[@{@"ok":@NO,@"code":code?:@"backend_unavailable",@"error":@"Storage create unavailable",@"retryable":@NO,@"cleanupComplete":@(cleanup)} mutableCopy];
    if(reason)reply[@"reason"]=reason;
    if(uncertain)reply[@"effect"]=@"maybe_created";
    return [reply copy];
}
static NSDictionary *TLinkJSStorageDestinationFailure(const TLinkJSStorageWriteWalk &walk,const char *destinationBytes){
    struct stat destination{};
    if(fstatat(walk.parent(),destinationBytes,&destination,AT_SYMLINK_NOFOLLOW)==0)
        return TLinkJSStorageCreateFailure(@"context_changed",@"destination_exists",YES,NO);
    if(errno!=ENOENT)return TLinkJSStorageCreateFailure(TLinkJSStorageOpenCode(errno),nil,YES,NO);
    return nil;
}
// The caller owns the admitted descriptor walk for the entire transaction. The
// stage writer is shared with text/JSON; screenshot authorization adds no new
// publication lane. A nil authorize preserves the original text/JSON callbacks.
static NSDictionary *TLinkJSCommitStorageBytes(TLinkJSStorageWriteWalk &walk,const char *destinationBytes,NSData *snapshot,
    NSString *(^stop)(void),NSString *(^authorize)(void),TLinkJSSDK::Storage::CreatePublicationFence &publication){
    using namespace TLinkJSStorageCreatePOSIX;
    const auto fail=TLinkJSStorageCreateFailure;
    NSError *error=nil;
    NSString *stageName=[@".ptios-sdk-stage-" stringByAppendingString:NSUUID.UUID.UUIDString];
    const std::string stagePath(stageName.fileSystemRepresentation);
    const char *stageBytes=stagePath.c_str();
    Stage stageFile(walk.parent(),stageBytes);
    const auto failure=[&](NSString *code,NSString *reason,BOOL uncertain){return fail(code,reason,stageFile.cleanup(),uncertain);};
    @try{try{
        if(TLinkJSStorageStop(stop,&error)||!walk.recheck(&error))return failure(error.userInfo[@"code"],nil,NO);
        if(!stageFile.open())return failure(@"backend_unavailable",nil,NO);
        const uid_t writer=geteuid(); // A privileged helper keeps staging private until the bytes are complete.
        if(fchmod(stageFile.fd(),0600)!=0||!stageFile.verified(stageBytes,walk.device(),writer,0))return failure(@"context_changed",nil,NO);
        NSUInteger offset=0;
        while(offset<snapshot.length){
            if(TLinkJSStorageStop(stop,&error)||!walk.recheck(&error)||!stageFile.verified(stageBytes,walk.device(),writer,offset))
                return failure(error.userInfo[@"code"]?:@"context_changed",nil,NO);
            const ssize_t amount=write(stageFile.fd(),static_cast<const uint8_t *>(snapshot.bytes)+offset,
                std::min(NSUInteger(8192),snapshot.length-offset));
            if(amount<0&&errno==EINTR)continue;
            if(amount<=0)return failure(@"backend_unavailable",nil,NO);
            offset+=static_cast<NSUInteger>(amount);
        }
        if(TLinkJSStorageStop(stop,&error)||!walk.recheck(&error)||!stageFile.verified(stageBytes,walk.device(),writer,snapshot.length))
            return failure(error.userInfo[@"code"]?:@"context_changed",nil,NO);
        if(writer!=walk.owner()&&fchown(stageFile.fd(),walk.owner(),static_cast<gid_t>(-1))!=0)return failure(@"permission_denied",nil,NO);
        const auto exactBytes=[&]{
            uint8_t buffer[8192];NSUInteger checked=0;
            while(checked<snapshot.length){
                if(TLinkJSStorageStop(stop,&error))return false;
                const ssize_t amount=pread(stageFile.fd(),buffer,std::min(sizeof(buffer),snapshot.length-checked),static_cast<off_t>(checked));
                if(amount<0&&errno==EINTR)continue;
                if(amount<=0||std::memcmp(buffer,static_cast<const uint8_t *>(snapshot.bytes)+checked,static_cast<size_t>(amount))!=0)return false;
                checked+=static_cast<NSUInteger>(amount);
            }
            return true;
        };
        const auto verifyExact=[&](const char *name){
            struct stat before{},after{};
            if(TLinkJSStorageStop(stop,&error)||!walk.recheck(&error)||
                !stageFile.verified(name,walk.device(),walk.owner(),snapshot.length,&before)||!exactBytes())return false;
            // For screenshots, renew authorization after exact readback, before the final stop and named checks.
            // No callback occurs between those final checks and exclusive publication.
            if((authorize&&TLinkJSStorageStop(authorize,&error))||TLinkJSStorageStop(stop,&error)||!walk.recheck(&error)||
                !stageFile.verified(name,walk.device(),walk.owner(),snapshot.length,&after))return false;
            return contentStamp(before,after);
        };
        int syncResult;do{if(TLinkJSStorageStop(stop,&error))return failure(error.userInfo[@"code"],nil,NO);syncResult=fsync(stageFile.fd());}while(syncResult<0&&errno==EINTR);
        if(syncResult!=0)return failure(@"backend_unavailable",nil,NO);
        if(!verifyExact(stageBytes))return failure(error.userInfo[@"code"]?:@"context_changed",nil,NO);
        if(!publication.begin())return failure(@"backend_unavailable",nil,NO);
        if(publish(walk.parent(),stageBytes,destinationBytes)!=0){
            const int saved=errno;
            if(saved==EEXIST){publication.provedNoPublication();return failure(@"context_changed",@"destination_exists",NO);}
            if(unsupported(saved)){publication.provedNoPublication();return failure(@"unsupported",nil,NO);}
            return failure(@"outcome_uncertain",nil,YES);
        }
        publication.committed();
        stageFile.committed(); // Retire stage-name cleanup immediately after success, before any postcheck/exception.
        const bool ownedDestination=verifyExact(destinationBytes);
        if(!ownedDestination)return fail(@"outcome_uncertain",nil,YES,YES);
        return @{@"ok":@YES,@"code":@"ok",@"value":@{@"bytesWritten":@(snapshot.length),@"created":@YES,@"mode":@"createExclusive",@"atomic":@YES,@"crashDurable":@NO}};
    }catch(...){const BOOL uncertain=publication.mayHavePublished();return failure(uncertain?@"outcome_uncertain":@"backend_unavailable",nil,uncertain);}}
    @catch(__unused NSException *exception){const BOOL uncertain=publication.mayHavePublished();return failure(uncertain?@"outcome_uncertain":@"backend_unavailable",nil,uncertain);}
}
static NSString *TLinkJSScreenshotFailureCode(id code){
    if([code isKindOfClass:NSString.class]&&[@[@"invalid_argument",@"unsupported",@"license_required",@"permission_denied",@"busy",@"cancelled",@"timeout",@"output_limit",@"owner_mismatch",@"context_changed",@"backend_unavailable",@"expired",@"not_found"] containsObject:code])return code;
    return @"backend_unavailable";
}
static bool TLinkJSScreenshotPath(NSString *path,NSString *format){
    if(!TLinkJSStoragePath(path)||![format isKindOfClass:NSString.class])return false;
    NSString *ext=path.pathExtension;
    return ([format isEqualToString:@"png"]&&[ext isEqualToString:@"png"])||
        ([format isEqualToString:@"jpeg"]&&([ext isEqualToString:@"jpg"]||[ext isEqualToString:@"jpeg"]));
}
// ImageIO already validated static format/dimensions at the native encoder.
// Refuse an incorrect signature/terminator independently at the write boundary.
static bool TLinkJSScreenshotSignature(NSData *data,NSString *format){
    const uint8_t *p=static_cast<const uint8_t *>(data.bytes);
    const size_t n=data.length;
    if(!p||!n||n>TLinkJSSDK::Image::MaxEncodedBytes)return false;
    if([format isEqualToString:@"png"]){
        static const uint8_t head[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
        static const uint8_t tail[]={0,0,0,0,73,69,78,68,174,66,96,130};
        return n>=45&&std::memcmp(p,head,sizeof(head))==0&&std::memcmp(p+n-sizeof(tail),tail,sizeof(tail))==0;
    }
    return [format isEqualToString:@"jpeg"]&&n>=4&&p[0]==0xff&&p[1]==0xd8&&p[n-2]==0xff&&p[n-1]==0xd9;
}

@interface TLinkJSManifest ()
+ (instancetype)openDescriptor:(int)fd bundlePath:(NSString *)bundlePath error:(NSError **)error;
- (NSData *)readRelative:(NSString *)path limit:(NSUInteger)limit error:(NSError **)error;
- (NSData *)readRelative:(NSString *)path limit:(NSUInteger)limit stop:(NSString *(^)(void))stop metadataOnly:(BOOL)metadataOnly storageOnly:(BOOL)storageOnly error:(NSError **)error;
@end

@implementation TLinkJSManifest {
    int _rootFD;
    int _scriptsFD;
    NSString *_originalBundleRelative;
}
- (instancetype)init {self=[super init];if(self){_rootFD=-1;_scriptsFD=-1;}return self;}
- (void)dealloc {if(_rootFD>=0)close(_rootFD);if(_scriptsFD>=0)close(_scriptsFD); }
+ (NSDictionary *)readMetadataAtBundle:(NSString *)bundlePath error:(NSError **)error {
    if(![bundlePath isKindOfClass:NSString.class] || ![bundlePath isAbsolutePath] ||
        [bundlePath rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location!=NSNotFound){
        TLinkJSReject(error,@"invalid_argument",@"Invalid bundle directory");return nil;
    }
    TLinkJSManifest *bundle=[[self alloc] init];
    bundle->_rootFD=open(bundlePath.fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW);
    if(bundle->_rootFD<0){TLinkJSReject(error,@"invalid_argument",@"Bundle directory unavailable or symlink refused");return nil;}
    NSData *data=[bundle readRelative:@"manifest.json" limit:64*1024 error:error];
    id metadata=data?TLinkJSStrictJSON(data,error):nil;
    if(metadata && ![metadata isKindOfClass:NSDictionary.class]){
        TLinkJSReject(error,@"invalid_argument",@"Manifest must be an object");return nil;
    }
    return metadata;
}
- (NSData *)readRelative:(NSString *)path limit:(NSUInteger)limit error:(NSError **)error {
    return [self readRelative:path limit:limit stop:nil metadataOnly:NO storageOnly:NO error:error];
}
- (NSData *)readRelative:(NSString *)path limit:(NSUInteger)limit stop:(NSString *(^)(void))stop metadataOnly:(BOOL)metadataOnly storageOnly:(BOOL)storageOnly error:(NSError **)error {
    if (!TLinkJSRelativePath(path)) {TLinkJSReject(error,@"invalid_argument",@"Invalid bundle-relative path");return nil;}
    if(storageOnly){
        TLinkJSStorageWalk walk;
        if(![path hasPrefix:@"storage/"]||!walk.open(_rootFD,[path substringFromIndex:8],stop,error))return nil;
        if(metadataOnly)return [NSData data];
        const struct stat &attributes=walk.initial;
        if(attributes.st_size<0||(uint64_t)attributes.st_size>limit){TLinkJSReject(error,@"output_limit",@"Storage file exceeds byte limit");return nil;}
        NSMutableData *data=[NSMutableData dataWithLength:(NSUInteger)attributes.st_size];
        NSUInteger offset=0;
        while(offset<data.length){
            if(TLinkJSStorageStop(stop,error)||!walk.recheck(error))return nil;
            const ssize_t amount=read(walk.fd(),(uint8_t *)data.mutableBytes+offset,std::min(NSUInteger(8192),data.length-offset));
            if(amount<0&&errno==EINTR)continue;
            if(amount<=0){TLinkJSReject(error,@"context_changed",@"Storage file changed while reading");return nil;}
            offset+=(NSUInteger)amount;
        }
        uint8_t extra;ssize_t amount;
        do{if(TLinkJSStorageStop(stop,error))return nil;amount=read(walk.fd(),&extra,1);}while(amount<0&&errno==EINTR);
        struct stat after;
        if(TLinkJSStorageStop(stop,error)||!walk.recheck(error))return nil;
        if(amount!=0||fstat(walk.fd(),&after)!=0||attributes.st_size!=after.st_size||
            attributes.st_mtimespec.tv_sec!=after.st_mtimespec.tv_sec||attributes.st_mtimespec.tv_nsec!=after.st_mtimespec.tv_nsec||
            attributes.st_ctimespec.tv_sec!=after.st_ctimespec.tv_sec||attributes.st_ctimespec.tv_nsec!=after.st_ctimespec.tv_nsec){
            TLinkJSReject(error,@"context_changed",@"Storage file changed while reading");return nil;
        }
        return data;
    }
    const auto stopped=[&]{NSString *code=stop?stop():nil;
        if(code)TLinkJSReject(error,code,@"Bundle read stopped");return code!=nil;};
    const auto openFailure=[&]{return errno==ENOENT?@"not_found":storageOnly&&(errno==EACCES||errno==EPERM)?@"permission_denied":@"invalid_argument";};
    if(stopped())return nil;
    NSArray<NSString *> *parts=[path componentsSeparatedByString:@"/"];
    TLinkJSFD directory(fcntl(_rootFD,F_DUPFD_CLOEXEC,0));
    if(directory.value<0){TLinkJSReject(error,@"backend_unavailable",@"Bundle descriptor unavailable");return nil;}
    for(NSUInteger i=0;i+1<parts.count;++i){
        if(stopped())return nil;
        int child=openat(directory.value,parts[i].fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW);
        if(child<0){TLinkJSReject(error,openFailure(),@"Bundle directory unavailable or symlink refused");return nil;}
        close(directory.value);directory.value=child;
    }
    // O_NONBLOCK avoids blocking on a FIFO before the regular-file check.
    if(stopped())return nil;
    TLinkJSFD file(openat(directory.value,parts.lastObject.fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
    struct stat attributes;
    if(file.value<0){TLinkJSReject(error,openFailure(),@"Bundle file unavailable or symlink refused");return nil;}
    if(fstat(file.value,&attributes)!=0 || !S_ISREG(attributes.st_mode)){
        TLinkJSReject(error,@"invalid_argument",@"Bundle resource must be a regular file");return nil;
    }
    if(stopped())return nil;
    if(metadataOnly)return [NSData data];
    if(attributes.st_size<0 || (uint64_t)attributes.st_size>limit){TLinkJSReject(error,@"output_limit",@"Bundle resource exceeds byte limit");return nil;}
    NSMutableData *data=[NSMutableData dataWithLength:(NSUInteger)attributes.st_size];
    NSUInteger offset=0;
    while(offset<data.length){
        if(stopped())return nil;
        const NSUInteger remaining=data.length-offset;
        ssize_t amount=read(file.value,(uint8_t *)data.mutableBytes+offset,remaining);
        if(amount<0 && errno==EINTR)continue;
        if(amount<=0){TLinkJSReject(error,@"context_changed",@"Bundle file changed while reading");return nil;}
        offset+=(NSUInteger)amount;
    }
    uint8_t extra;ssize_t amount;
    do {if(stopped())return nil;amount=read(file.value,&extra,1);}while(amount<0&&errno==EINTR);
    struct stat after;
    if(amount!=0 || fstat(file.value,&after)!=0 || attributes.st_size!=after.st_size ||
        attributes.st_mtimespec.tv_sec!=after.st_mtimespec.tv_sec || attributes.st_mtimespec.tv_nsec!=after.st_mtimespec.tv_nsec ||
        attributes.st_ctimespec.tv_sec!=after.st_ctimespec.tv_sec || attributes.st_ctimespec.tv_nsec!=after.st_ctimespec.tv_nsec){
        TLinkJSReject(error,@"context_changed",@"Bundle file changed while reading");return nil;
    }
    return stopped()?nil:data;
}
+ (instancetype)openBundle:(NSString *)bundlePath error:(NSError **)error {
    if(![bundlePath isKindOfClass:NSString.class] || ![bundlePath isAbsolutePath] ||
        [bundlePath rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location!=NSNotFound){
        TLinkJSReject(error,@"invalid_argument",@"Absolute bundle path is required");return nil;
    }
    NSString *rootPath=bundlePath;
    while(rootPath.length>1 && [rootPath hasSuffix:@"/"])rootPath=[rootPath substringToIndex:rootPath.length-1];
    int fd=open(rootPath.fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW);
    if(fd<0){TLinkJSReject(error,@"not_found",@"Bundle directory unavailable or symlink refused");return nil;}
    return [self openDescriptor:fd bundlePath:rootPath error:error];
}
+ (instancetype)openBundle:(NSString *)bundlePath underRoot:(NSString *)trustedRoot error:(NSError **)error {
    if(![bundlePath isKindOfClass:NSString.class] || ![trustedRoot isKindOfClass:NSString.class] ||
        ![trustedRoot isAbsolutePath] || [trustedRoot hasSuffix:@"/"] ||
        ![bundlePath hasPrefix:[trustedRoot stringByAppendingString:@"/"]]){
        TLinkJSReject(error,@"permission_denied",@"Bundle must be inside the native scripts root");return nil;
    }
    NSString *relative=[bundlePath substringFromIndex:trustedRoot.length+1];
    if(!TLinkJSRelativePath(relative)){TLinkJSReject(error,@"invalid_argument",@"Invalid project path");return nil;}
    TLinkJSFD directory(open(trustedRoot.fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW));
    if(directory.value<0){TLinkJSReject(error,@"not_found",@"Native scripts root unavailable");return nil;}
    TLinkJSFD scripts(fcntl(directory.value,F_DUPFD_CLOEXEC,0));
    if(scripts.value<0){TLinkJSReject(error,@"backend_unavailable",@"Native scripts descriptor unavailable");return nil;}
    for(NSString *part in [relative componentsSeparatedByString:@"/"]){
        int next=openat(directory.value,part.fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW);
        if(next<0){TLinkJSReject(error,@"invalid_argument",@"Project directory unavailable or symlink refused");return nil;}
        close(directory.value);directory.value=next;
    }
    int fd=directory.value;directory.value=-1;
    TLinkJSManifest *bundle=[self openDescriptor:fd bundlePath:bundlePath error:error];
    if(bundle){bundle->_originalBundleRelative=[relative copy];bundle->_scriptsFD=scripts.value;scripts.value=-1;}
    return bundle;
}
+ (instancetype)openDescriptor:(int)fd bundlePath:(NSString *)bundlePath error:(NSError **)error {
    TLinkJSFD admitted(fd);
    TLinkJSManifest *bundle=[[self alloc] init];
    if(!bundle){TLinkJSReject(error,@"backend_unavailable",@"Bundle allocation failed");return nil;}
    bundle->_rootFD=admitted.value;admitted.value=-1;
    bundle->_bundlePath=[bundlePath copy];
    NSData *data=[bundle readRelative:@"manifest.json" limit:64*1024 error:error];
    id manifest=data?TLinkJSStrictJSON(data,error):nil;
    if(!manifest || !TLinkJSValidateManifestV2(manifest,error))return nil;
    // Freeze the validated metadata. JSON parser containers are immutable.
    bundle->_manifest=[manifest copy];
    NSDictionary *record=[bundle moduleAtRelativePath:manifest[@"entry"]];
    if(![record[@"ok"] boolValue]){TLinkJSReject(error,record[@"code"],record[@"error"]);return nil;}
    bundle->_entrySource=record[@"source"];
    // info.plist is optional for v2. When present it must tell the same truth.
    NSError *plistError=nil;
    bundle->_infoMetadata=@{};
    NSData *plistData=[bundle readRelative:@"info.plist" limit:64*1024 error:&plistError];
    if(plistData){
        id info=[NSPropertyListSerialization propertyListWithData:plistData options:NSPropertyListImmutable format:nil error:error];
        if(![info isKindOfClass:NSDictionary.class] || (info[@"Entry"] && ![info[@"Entry"] isEqual:manifest[@"entry"]])){
            TLinkJSReject(error,@"invalid_argument",@"info.plist Entry disagrees with manifest");return nil;
        }
        bundle->_infoMetadata=[info copy];
    } else if(![plistError.userInfo[@"code"] isEqual:@"not_found"]){if(error)*error=plistError;return nil;}
    return bundle;
}
- (NSDictionary *)moduleAtRelativePath:(NSString *)relativePath {
    if(_entrySource && [relativePath isEqualToString:_manifest[@"entry"]])
        return @{@"ok":@YES,@"code":@"ok",@"id":relativePath,@"source":_entrySource};
    NSString *extension=[relativePath isKindOfClass:NSString.class]?[relativePath pathExtension]:nil;
    if(![@[@"js",@"json"] containsObject:extension])return @{@"ok":@NO,@"code":@"invalid_argument",@"error":@"Module must be .js or .json"};
    NSError *error=nil;
    NSData *data=[self readRelative:relativePath limit:TLinkJSSDK::MaxTransferBytes error:&error];
    NSString *source=data?[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]:nil;
    if(data && (!source || (source.length && [source characterAtIndex:0]==0xfeff)))
        error=TLinkJSBundleError(@"invalid_argument",@"Module must be strict UTF-8 without BOM");
    if(source && !error && [extension isEqualToString:@"json"])TLinkJSStrictJSON(data,&error);
    if(!source || error)return @{@"ok":@NO,@"code":error.userInfo[@"code"]?:@"invalid_argument",@"error":error.localizedDescription?:@"Invalid UTF-8 module"};
    return @{@"ok":@YES,@"code":@"ok",@"id":relativePath,@"source":source};
}
- (NSDictionary *)storageAtRelativePath:(NSString *)relativePath operation:(NSString *)operation stop:(NSString *(^)(void))stop {
    const auto failed=[](NSString *code){return @{@"ok":@NO,@"code":code,@"error":@"Storage observation unavailable",@"retryable":@NO};};
    if(!TLinkJSStoragePath(relativePath)||![@[@"readText",@"readJSON",@"exists",@"stat",@"sha256"] containsObject:operation])return failed(@"invalid_argument");
    if(!stop)return failed(@"cancelled");
    if(NSString *code=stop())return failed(code);
    NSError *error=nil;const BOOL exists=[operation isEqual:@"exists"];
    if([operation isEqual:@"stat"]){
        if(![_manifest[@"requiredCapabilities"] containsObject:@"storage.stat"]&&
            ![_manifest[@"optionalCapabilities"] containsObject:@"storage.stat"])return failed(@"permission_denied");
        TLinkJSStorageWalk walk;
        if(!walk.open(_rootFD,relativePath,stop,&error))return failed(error.userInfo[@"code"]?:@"backend_unavailable");
        struct stat snapshot{};
        if(!walk.statSnapshot(snapshot,stop,&error))return failed(error.userInfo[@"code"]?:@"backend_unavailable");
        NSDictionary *value=TLinkJSSDK::Storage::statValue(snapshot);
        if(!value)return failed(@"backend_unavailable");
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":value};
        // The same held descriptor/ancestor chain must remain eligible after
        // boxing metadata. Never reopen by name or read file contents.
        struct stat last{};
        if(!walk.statSnapshot(last,stop,&error))return failed(error.userInfo[@"code"]?:@"backend_unavailable");
        if(!TLinkJSSDK::Storage::sameFileStat(snapshot,last))return failed(@"context_changed");
        if(NSString *code=stop())return failed(code);
        return reply;
    }
    if([operation isEqual:@"sha256"]){
        if(![_manifest[@"requiredCapabilities"] containsObject:@"storage.sha256"]&&
            ![_manifest[@"optionalCapabilities"] containsObject:@"storage.sha256"])return failed(@"permission_denied");
        TLinkJSStorageWalk walk;
        if(!walk.open(_rootFD,relativePath,stop,&error))return failed(error.userInfo[@"code"]?:@"backend_unavailable");
        struct stat snapshot{};
        if(!walk.statSnapshot(snapshot,stop,&error))return failed(error.userInfo[@"code"]?:@"backend_unavailable");
        // The digest provider uses this exact descriptor and held ancestor chain.
        // Publication never relies on a fresh reopen or script-controlled proof.
        return TLinkJSSDK::Storage::digestReadOnlyDescriptor(walk.fd(),snapshot,[stop]{return stop();},[&]()->NSString *{
            struct stat current{};NSError *checkError=nil;
            if(!walk.statSnapshot(current,stop,&checkError))return checkError.userInfo[@"code"]?:@"backend_unavailable";
            if(!TLinkJSSDK::Storage::sameFileStat(snapshot,current))return @"context_changed";
            return nil;
        });
    }
    NSData *data=[self readRelative:[@"storage/" stringByAppendingString:relativePath] limit:TLinkJSSDK::MaxTransferBytes
        stop:stop metadataOnly:exists storageOnly:YES error:&error];
    if(NSString *code=stop())return failed(code);
    if(!data){
        if(exists&&[error.userInfo[@"code"] isEqual:@"not_found"])return @{@"ok":@YES,@"code":@"ok",@"value":@NO};
        return failed(error.userInfo[@"code"]?:@"backend_unavailable");
    }
    if(exists)return @{@"ok":@YES,@"code":@"ok",@"value":@YES};
    id value=nil;
    if([operation isEqual:@"readJSON"]){value=TLinkJSStrictJSON(data,&error);if(!value||error)return failed(error.userInfo[@"code"]?:@"invalid_argument");}
    else {value=TLinkJSExactUTF8(data);if(!value)return failed(@"invalid_argument");}
    if(NSString *code=stop())return failed(code);
    return @{@"ok":@YES,@"code":@"ok",@"value":value};
}
- (NSDictionary *)listStorageAtRelativePath:(NSString *)relativePath limit:(NSUInteger)limit stop:(NSString *(^)(void))stop {
    namespace L=TLinkJSSDK::Storage::Listing;
    if(![relativePath isKindOfClass:NSString.class]||limit<1||limit>L::MaxLimit||
        (relativePath.length&&!TLinkJSStoragePath(relativePath)))return L::failure(@"invalid_argument");
    if(!stop)return L::failure(@"cancelled");
    if(NSString *code=stop())return L::failure(code);
    if(![_manifest[@"requiredCapabilities"] containsObject:@"storage.list"]&&
        ![_manifest[@"optionalCapabilities"] containsObject:@"storage.list"])return L::failure(@"permission_denied");
    NSString *path=[relativePath copy];
    if(!path||(path.length&&!TLinkJSStoragePath(path)))return L::failure(@"invalid_argument");
    NSArray<NSString *> *parts=path.length?[[@"storage/" stringByAppendingString:path] componentsSeparatedByString:@"/"]:@[@"storage"];
    return L::listDirectory(_rootFD,parts,limit,[stop]{return stop();},[path](NSString *name){
        if(!name.length||[name rangeOfString:@"/"].location!=NSNotFound)return false;
        NSString *relative=path.length?[path stringByAppendingFormat:@"/%@",name]:name;
        return TLinkJSStoragePath(relative)!=NO;
    });
}
- (NSData *)imageAssetAtRelativePath:(NSString *)relativePath stop:(NSString *(^)(void))stop error:(NSError **)error {
    if(!TLinkJSStoragePath(relativePath)){TLinkJSReject(error,@"invalid_argument",@"Invalid asset-relative path");return nil;}
    NSString *ext=relativePath.pathExtension.lowercaseString;
    if(![@[@"png",@"jpeg",@"jpg"] containsObject:ext]){TLinkJSReject(error,@"invalid_argument",@"Unsupported asset format");return nil;}
    if(![_manifest[@"requiredCapabilities"] containsObject:@"image.open"]&&![_manifest[@"optionalCapabilities"] containsObject:@"image.open"]){
        TLinkJSReject(error,@"permission_denied",@"Image declaration required");return nil;
    }
    TLinkJSStorageWalk walk;if(!walk.open(_rootFD,relativePath,stop,error,@"assets"))return nil;
    const struct stat initial=walk.initial;
    if(initial.st_size<=0||(uint64_t)initial.st_size>TLinkJSSDK::Image::MaxEncodedBytes){
        TLinkJSReject(error,initial.st_size<=0?@"invalid_argument":@"output_limit",@"Asset size invalid");return nil;
    }
    NSMutableData *data=[NSMutableData dataWithLength:NSUInteger(initial.st_size)];
    if(!data){TLinkJSReject(error,@"backend_unavailable",@"Asset buffer unavailable");return nil;}
    NSUInteger offset=0;
    while(offset<data.length){
        if(TLinkJSStorageStop(stop,error)||!walk.recheck(error))return nil;
        const ssize_t n=read(walk.fd(),static_cast<uint8_t *>(data.mutableBytes)+offset,std::min(NSUInteger(8192),data.length-offset));
        if(n<0&&errno==EINTR)continue;
        if(n<=0){TLinkJSReject(error,@"context_changed",@"Asset changed while reading");return nil;}
        offset+=NSUInteger(n);
    }
    uint8_t extra=0;ssize_t n;
    do{if(TLinkJSStorageStop(stop,error))return nil;n=read(walk.fd(),&extra,1);}while(n<0&&errno==EINTR);
    struct stat after{};
    if(TLinkJSStorageStop(stop,error)||!walk.recheck(error))return nil;
    if(n!=0||fstat(walk.fd(),&after)||initial.st_size!=after.st_size||
        initial.st_mtimespec.tv_sec!=after.st_mtimespec.tv_sec||initial.st_mtimespec.tv_nsec!=after.st_mtimespec.tv_nsec||
        initial.st_ctimespec.tv_sec!=after.st_ctimespec.tv_sec||initial.st_ctimespec.tv_nsec!=after.st_ctimespec.tv_nsec){
        TLinkJSReject(error,@"context_changed",@"Asset changed while reading");return nil;
    }
    return data;
}
- (int)openStorageReadOnlyDescriptor:(NSString *)relativePath stop:(NSString *(^)(void))stop identity:(struct stat *)identity error:(NSError **)error {
    if(!identity){TLinkJSReject(error,@"invalid_argument",@"Storage descriptor identity required");return -1;}
    TLinkJSStorageWalk walk;if(!walk.open(_rootFD,relativePath,stop,error))return -1;
    *identity=walk.initial;return walk.release();
}
- (BOOL)storageReadOnlyPath:(NSString *)relativePath matchesIdentity:(const struct stat *)identity stop:(NSString *(^)(void))stop error:(NSError **)error {
    if(!identity||!S_ISREG(identity->st_mode)||identity->st_nlink!=1)return TLinkJSReject(error,@"invalid_argument",@"Storage descriptor identity required");
    TLinkJSStorageWalk walk;if(!walk.open(_rootFD,relativePath,stop,error))return NO;
    if(!TLinkJSIdentity(*identity,walk.initial))return TLinkJSReject(error,@"context_changed",@"Storage file identity changed");
    return YES;
}
- (BOOL)storageReadOnlyPath:(NSString *)relativePath matchesStat:(const struct stat *)snapshot stop:(NSString *(^)(void))stop error:(NSError **)error {
    if(!snapshot||!TLinkJSSDK::Storage::statStamp(*snapshot).valid())return TLinkJSReject(error,@"invalid_argument",@"Storage metadata snapshot required");
    TLinkJSStorageWalk walk;if(!walk.open(_rootFD,relativePath,stop,error))return NO;
    struct stat current{};
    if(!walk.statSnapshot(current,stop,error))return NO;
    if(!TLinkJSSDK::Storage::sameFileStat(*snapshot,current))return TLinkJSReject(error,@"context_changed",@"Storage metadata changed");
    return YES;
}

- (NSDictionary *)createStorageAtRelativePath:(NSString *)relativePath data:(NSData *)data requireJSON:(BOOL)requireJSON stop:(NSString *(^)(void))stop {
    using namespace TLinkJSStorageCreatePOSIX;
    const auto fail=TLinkJSStorageCreateFailure;
    if(!TLinkJSStoragePath(relativePath)||![data isKindOfClass:NSData.class])return fail(@"invalid_argument",nil,YES,NO);
    if(data.length>TLinkJSSDK::MaxTransferBytes)return fail(@"output_limit",nil,YES,NO);
    if(_scriptsFD<0)return fail(@"permission_denied",nil,YES,NO);
    NSString *capability=requireJSON?@"storage.writeJSON":@"storage.writeText";
    if(![_manifest[@"requiredCapabilities"] containsObject:capability]&&![_manifest[@"optionalCapabilities"] containsObject:capability])return fail(@"permission_denied",nil,YES,NO);
    if(!supported())return fail(@"unsupported",nil,YES,NO);
    NSError *error=nil;if(TLinkJSStorageStop(stop,&error))return fail(error.userInfo[@"code"],nil,YES,NO);
    NSData *snapshot=[data copy];
    if(!snapshot||snapshot.length>TLinkJSSDK::MaxTransferBytes)return fail(@"output_limit",nil,YES,NO);
    if(requireJSON){NSError *jsonError=nil;if(!TLinkJSStrictJSON(snapshot,&jsonError))return fail(jsonError.userInfo[@"code"]?:@"invalid_argument",nil,YES,NO);}
    else if(!TLinkJSExactUTF8(snapshot))return fail(@"invalid_argument",nil,YES,NO);
    if(TLinkJSStorageStop(stop,&error))return fail(error.userInfo[@"code"],nil,YES,NO);
    TLinkJSStorageWriteWalk walk;
    if(!walk.open(_scriptsFD,_rootFD,_originalBundleRelative,relativePath,stop,&error))return fail(error.userInfo[@"code"]?:@"backend_unavailable",nil,YES,NO);
    const std::string destinationPath(walk.leaf());const char *destinationBytes=destinationPath.c_str();
    if(NSDictionary *failure=TLinkJSStorageDestinationFailure(walk,destinationBytes))return failure;
    TLinkJSSDK::Storage::CreatePublicationFence publication;
    return TLinkJSCommitStorageBytes(walk,destinationBytes,snapshot,stop,nil,publication);
}

- (NSDictionary *)createScreenshotAtRelativePath:(NSString *)relativePath format:(NSString *)format
    produce:(NSData *(^)(NSError **))produce authorize:(NSString *(^)(void))authorize stop:(NSString *(^)(void))stop {
    using namespace TLinkJSStorageCreatePOSIX;
    const auto fail=TLinkJSStorageCreateFailure;
    TLinkJSSDK::Storage::CreatePublicationFence publication;
    bool enteredCommit=false;
    @try{try{
        if(!TLinkJSScreenshotPath(relativePath,format)||!produce)return fail(@"invalid_argument",nil,YES,NO);
        if(_scriptsFD<0||!authorize)return fail(@"permission_denied",nil,YES,NO);
        for(NSString *capability in @[@"screen.capture",@"screen.screenshot"])
            if(![_manifest[@"requiredCapabilities"] containsObject:capability]&&![_manifest[@"optionalCapabilities"] containsObject:capability])return fail(@"permission_denied",nil,YES,NO);
        if(!supported())return fail(@"unsupported",nil,YES,NO);
        NSString *(^check)(void)=^NSString *{
            NSString *code=stop?stop():@"cancelled";
            return code?TLinkJSScreenshotFailureCode(code):nil;
        };
        NSString *(^renew)(void)=^NSString *{
            NSString *code=authorize();return code?TLinkJSScreenshotFailureCode(code):nil;
        };
        NSString *formatSnapshot=[format copy],*pathSnapshot=[relativePath copy];
        if(!TLinkJSScreenshotPath(pathSnapshot,formatSnapshot))return fail(@"invalid_argument",nil,YES,NO);
        NSError *error=nil;
        TLinkJSStorageWriteWalk walk;
        if(!walk.open(_scriptsFD,_rootFD,_originalBundleRelative,pathSnapshot,check,&error))return fail(error.userInfo[@"code"]?:@"backend_unavailable",nil,YES,NO);
        const std::string destinationPath(walk.leaf());const char *destinationBytes=destinationPath.c_str();
        if(NSDictionary *failure=TLinkJSStorageDestinationFailure(walk,destinationBytes))return failure;
        // Check again after authorization; callbacks must not change the pinned destination.
        if(TLinkJSStorageStop(renew,&error)||TLinkJSStorageStop(check,&error)||!walk.recheck(&error))return fail(error.userInfo[@"code"],nil,YES,NO);
        if(NSDictionary *failure=TLinkJSStorageDestinationFailure(walk,destinationBytes))return failure;
        error=nil;
        NSData *data=produce(&error); // Capture/encode, but no stage/publication yet.
        if(!data||error)return fail(TLinkJSScreenshotFailureCode(error.userInfo[@"code"]),nil,YES,NO);
        if(![data isKindOfClass:NSData.class])return fail(@"invalid_argument",nil,YES,NO);
        if(data.length>TLinkJSSDK::Image::MaxEncodedBytes)return fail(@"output_limit",nil,YES,NO);
        NSData *snapshot=[data copy];
        if(!snapshot||snapshot.length>TLinkJSSDK::Image::MaxEncodedBytes)return fail(@"output_limit",nil,YES,NO);
        if(!TLinkJSScreenshotSignature(snapshot,formatSnapshot))return fail(@"invalid_argument",nil,YES,NO);
        if(TLinkJSStorageStop(check,&error)||!walk.recheck(&error))return fail(error.userInfo[@"code"]?:@"context_changed",nil,YES,NO);
        if(NSDictionary *failure=TLinkJSStorageDestinationFailure(walk,destinationBytes))return failure;
        // Use exactly the same descriptor walk, not a second path lookup/staging lane.
        enteredCommit=true;
        return TLinkJSCommitStorageBytes(walk,destinationBytes,snapshot,check,renew,publication);
    }catch(...){const BOOL uncertain=publication.mayHavePublished();return fail(uncertain?@"outcome_uncertain":@"backend_unavailable",nil,!enteredCommit,uncertain);}}
    @catch(__unused NSException *exception){const BOOL uncertain=publication.mayHavePublished();return fail(uncertain?@"outcome_uncertain":@"backend_unavailable",nil,!enteredCommit,uncertain);}
}

@end
