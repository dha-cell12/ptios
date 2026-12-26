#import "TLinkJSManifest.h"
#include "TLinkJSContract.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cmath>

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
        @"execution", @"profile", @"requiredCapabilities", @"optionalCapabilities"]];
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
    NSSet *required = [NSSet setWithArray:manifest[@"requiredCapabilities"]];
    for (NSString *name in manifest[@"optionalCapabilities"]) if ([required containsObject:name])
        return TLinkJSReject(error,@"invalid_argument",@"Required and optional capabilities must be disjoint");
    return YES;
}

// Foundation checks the grammar. This pass additionally rejects duplicate
// decoded object keys (including escaped aliases) and excessive nesting.
static id TLinkJSStrictJSON(NSData *data, NSError **error) {
    NSString *source = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    if (!source || (source.length && [source characterAtIndex:0] == 0xfeff)) {
        TLinkJSReject(error,@"invalid_argument",@"JSON must be strict UTF-8 without BOM"); return nil;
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

@interface TLinkJSManifest ()
+ (instancetype)openDescriptor:(int)fd bundlePath:(NSString *)bundlePath error:(NSError **)error;
- (NSData *)readRelative:(NSString *)path limit:(NSUInteger)limit error:(NSError **)error;
@end

@implementation TLinkJSManifest {
    int _rootFD;
}
- (instancetype)init {self=[super init];if(self)_rootFD=-1;return self;}
- (void)dealloc {if(_rootFD>=0)close(_rootFD);}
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
    if (!TLinkJSRelativePath(path)) {TLinkJSReject(error,@"invalid_argument",@"Invalid bundle-relative path");return nil;}
    NSArray<NSString *> *parts=[path componentsSeparatedByString:@"/"];
    TLinkJSFD directory(fcntl(_rootFD,F_DUPFD_CLOEXEC,0));
    if(directory.value<0){TLinkJSReject(error,@"backend_unavailable",@"Bundle descriptor unavailable");return nil;}
    for(NSUInteger i=0;i+1<parts.count;++i){
        int child=openat(directory.value,parts[i].fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW);
        if(child<0){TLinkJSReject(error,errno==ENOENT?@"not_found":@"invalid_argument",@"Bundle directory unavailable or symlink refused");return nil;}
        close(directory.value);directory.value=child;
    }
    // O_NONBLOCK avoids blocking on a FIFO before the regular-file check.
    TLinkJSFD file(openat(directory.value,parts.lastObject.fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
    struct stat attributes;
    if(file.value<0){TLinkJSReject(error,errno==ENOENT?@"not_found":@"invalid_argument",@"Bundle file unavailable or symlink refused");return nil;}
    if(fstat(file.value,&attributes)!=0 || !S_ISREG(attributes.st_mode)){
        TLinkJSReject(error,@"invalid_argument",@"Bundle resource must be a regular file");return nil;
    }
    if(attributes.st_size<0 || (uint64_t)attributes.st_size>limit){TLinkJSReject(error,@"output_limit",@"Bundle resource exceeds byte limit");return nil;}
    NSMutableData *data=[NSMutableData dataWithLength:(NSUInteger)attributes.st_size];
    NSUInteger offset=0;
    while(offset<data.length){
        ssize_t amount=read(file.value,(uint8_t *)data.mutableBytes+offset,data.length-offset);
        if(amount<0 && errno==EINTR)continue;
        if(amount<=0){TLinkJSReject(error,@"context_changed",@"Bundle file changed while reading");return nil;}
        offset+=(NSUInteger)amount;
    }
    uint8_t extra;ssize_t amount;
    do {amount=read(file.value,&extra,1);}while(amount<0&&errno==EINTR);
    struct stat after;
    if(amount!=0 || fstat(file.value,&after)!=0 || attributes.st_size!=after.st_size ||
        attributes.st_mtimespec.tv_sec!=after.st_mtimespec.tv_sec || attributes.st_mtimespec.tv_nsec!=after.st_mtimespec.tv_nsec ||
        attributes.st_ctimespec.tv_sec!=after.st_ctimespec.tv_sec || attributes.st_ctimespec.tv_nsec!=after.st_ctimespec.tv_nsec){
        TLinkJSReject(error,@"context_changed",@"Bundle file changed while reading");return nil;
    }
    return data;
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
    for(NSString *part in [relative componentsSeparatedByString:@"/"]){
        int next=openat(directory.value,part.fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW);
        if(next<0){TLinkJSReject(error,@"invalid_argument",@"Project directory unavailable or symlink refused");return nil;}
        close(directory.value);directory.value=next;
    }
    int fd=directory.value;directory.value=-1;
    return [self openDescriptor:fd bundlePath:bundlePath error:error];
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
@end
