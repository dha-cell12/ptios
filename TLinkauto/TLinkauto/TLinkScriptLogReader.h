#pragma once
#import <Foundation/Foundation.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>

// Bounded, read-only snapshots. Never follow links below shared app data,
// repair directories, start scripts, or delete console/history evidence.
static inline NSData *TLinkScriptLogRead(NSString *root, NSString *relative, NSUInteger limit) {
    if (!root.length || !relative.length || relative.length > 4096 || [relative hasPrefix:@"/"] ||
        [relative rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location != NSNotFound) return nil;
    NSArray<NSString *> *parts = [relative componentsSeparatedByString:@"/"];
    for (NSString *part in parts) if (!part.length || [part isEqual:@"."] || [part isEqual:@".."]) return nil;
    int directory = open(root.fileSystemRepresentation, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (directory < 0) return nil;
    for (NSUInteger i = 0; i + 1 < parts.count; ++i) {
        int child = openat(directory, parts[i].fileSystemRepresentation, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        close(directory); directory = child;
        if (directory < 0) return nil;
    }
    int fd = openat(directory, parts.lastObject.fileSystemRepresentation, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    close(directory);
    if (fd < 0) return nil;
    struct stat state;
    if (fstat(fd, &state) || !S_ISREG(state.st_mode) || state.st_nlink != 1 || state.st_size < 0 ||
        (uint64_t)state.st_size > limit) { close(fd); return nil; }
    NSMutableData *data = [NSMutableData dataWithLength:(NSUInteger)state.st_size];
    NSUInteger offset = 0;
    while (offset < data.length) {
        ssize_t n = read(fd, (uint8_t *)data.mutableBytes + offset, data.length - offset);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { close(fd); return nil; }
        offset += (NSUInteger)n;
    }
    close(fd); return data;
}
static inline NSString *TLinkScriptLogProject(NSString *dataRoot, id candidate) {
    if (![candidate isKindOfClass:NSString.class] || ![candidate length] || [candidate length] > 4096 ||
        [candidate rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location != NSNotFound ||
        ![candidate isEqual:[candidate stringByStandardizingPath]]) return nil;
    NSMutableArray *roots = [NSMutableArray arrayWithObject:dataRoot];
    NSArray *production = @[@"/var/mobile/Library/TLinkauto", @"/private/var/mobile/Library/TLinkauto",
        @"/rootfs/var/mobile/Library/TLinkauto", @"/rootfs/private/var/mobile/Library/TLinkauto"];
    if ([production containsObject:dataRoot]) [roots addObjectsFromArray:production];
    for (NSString *root in roots) {
        NSString *prefix = [root stringByAppendingString:@"/scripts/"];
        if (![candidate hasPrefix:prefix] || ![[candidate pathExtension] isEqual:@"tl"]) continue;
        NSString *relative = [candidate substringFromIndex:prefix.length];
        for (NSString *part in [relative componentsSeparatedByString:@"/"])
            if (!part.length || [part isEqual:@"."] || [part isEqual:@".."]) return nil;
        return relative;
    }
    return nil;
}
static inline NSDictionary *TLinkScriptLogSnapshot(NSString *dataRoot, NSString *preferredBundle) {
    NSString *selected = TLinkScriptLogProject(dataRoot, preferredBundle);
    NSData *indexData = TLinkScriptLogRead(dataRoot, @"run-history/index.json", 1024 * 1024);
    id index = indexData ? [NSJSONSerialization JSONObjectWithData:indexData options:0 error:nil] : nil;
    NSArray *runs = [index isKindOfClass:NSDictionary.class] && [index[@"schema"] isEqual:@"run_history_v1"] &&
        [index[@"runs"] isKindOfClass:NSArray.class] ? index[@"runs"] : nil;
    NSDictionary *record = nil;
    if (runs.count <= 256) for (id run in runs) {
        if (![run isKindOfClass:NSDictionary.class]) continue;
        NSString *project = TLinkScriptLogProject(dataRoot, run[@"bundle_path"]);
        if (project && (!selected || [selected isEqual:project])) { record = run; selected = project; break; }
    }
    if (selected) {
        NSString *relative = [NSString stringWithFormat:@"scripts/%@/_logs/latest.log", selected];
        NSData *bytes = TLinkScriptLogRead(dataRoot, relative, 512 * 1024);
        NSString *body = bytes ? [[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding] : nil;
        NSString *state = [record[@"state"] isKindOfClass:NSString.class] ? record[@"state"] : @"Status unavailable";
        NSString *failure = [record[@"error"] isKindOfClass:NSString.class] ? record[@"error"] : @"";
        if (state.length > 128) state = @"Status unavailable";
        if (failure.length > 4096) failure = [failure substringToIndex:4096];
        NSString *message = body.length ? body : @"No console output for this script. A script can finish without printing or changing the screen.";
        return @{@"text": [NSString stringWithFormat:@"Script: %@\nStatus: %@%@\n\n%@", selected, state,
            failure.length ? [@"\nError: " stringByAppendingString:failure] : @"", message], @"project": selected};
    }
    NSData *legacy = TLinkScriptLogRead(dataRoot, @"coreutils/ScriptRuntime/output", 512 * 1024);
    NSString *body = legacy ? [[NSString alloc] initWithData:legacy encoding:NSUTF8StringEncoding] : nil;
    return @{@"text": body.length ? body : @"No script log is available. Run a script, then pull down to refresh.", @"project": @""};
}
