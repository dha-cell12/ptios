#ifndef TLINK_APP_DIAGNOSTIC_H
#define TLINK_APP_DIAGNOSTIC_H

#import <Foundation/Foundation.h>
#import <fcntl.h>
#import <unistd.h>
#import <pthread.h>
#import <mach/mach_time.h>
#import <stdarg.h>
#import <stdio.h>

static inline void TLinkAppWriteDiagnostic(const char *checkpoint,
                                            const char *format, ...)
{
    const char *lineFormat = "[%llu] [APP][%s] pid=%d tid=%llu main=%d %s\n";
#include "../../shared/TLinkDiagnosticBody.inc"
}

#define APP_DIAG(checkpoint, format, ...) \
    TLinkAppWriteDiagnostic(              \
        checkpoint,                       \
        format,                           \
        ##__VA_ARGS__                     \
    )

#endif
