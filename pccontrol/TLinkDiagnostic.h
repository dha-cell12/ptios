#ifndef TLINK_DIAGNOSTIC_H
#define TLINK_DIAGNOSTIC_H

#import <Foundation/Foundation.h>
#import <fcntl.h>
#import <unistd.h>
#import <pthread.h>
#import <mach/mach_time.h>
#import <stdarg.h>
#import <stdio.h>

static inline void TLinkWriteDiagnostic(const char *checkpoint,
                                 const char *format, ...)
{
    const char *lineFormat = "[%llu] [%s] pid=%d tid=%llu main=%d %s\n";
#include "../shared/TLinkDiagnosticBody.inc"
}

#define JS_DIAG(checkpoint, format, ...) \
    TLinkWriteDiagnostic(                \
        checkpoint,                      \
        format,                          \
        ##__VA_ARGS__                    \
    )

#endif
