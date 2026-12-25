#ifndef TLINK_DIAGNOSTIC_LOG_QUERY_NATIVE_H
#define TLINK_DIAGNOSTIC_LOG_QUERY_NATIVE_H
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include "TLinkDiagnosticLogQuery.h"
#include "TLinkNativeDispatch.h"
#include "TLinkConsoleLogBudget.h"
#include <cmath>
static inline NSDictionary *TLinkDiagnosticLogError(NSString *code){return @{@"ok":@NO,@"schema":@"diagnostic_log_query_v1",@"error":code};}
static inline bool TLinkDiagnosticLogInteger(id value,uint64_t low,uint64_t high,uint64_t &out){
    if(![value isKindOfClass:[NSNumber class]])return false;
    const bool decimal=[value isKindOfClass:[NSDecimalNumber class]];
    if(decimal){
        const NSDecimal actual=[(NSDecimalNumber *)value decimalValue];
        if(NSDecimalIsNotANumber(&actual))return false;
    }else if(CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID()){
        return false;
    }
    double number=[value doubleValue];if(!std::isfinite(number)||std::floor(number)!=number||number<double(low)||number>double(high))return false;
    const uint64_t candidate=uint64_t(number);
    if(decimal){
        // Reject exact decimal fractions even if double/NSNumber rounds to
        // the candidate (including near the maximum allowed wall epoch).
        const NSDecimal actual=[(NSDecimalNumber *)value decimalValue];
        const NSDecimal exact=[[NSDecimalNumber decimalNumberWithMantissa:candidate exponent:0 isNegative:NO] decimalValue];
        if(NSDecimalCompare(&actual,&exact)!=NSOrderedSame)return false;
    }else if([value compare:@(candidate)]!=NSOrderedSame){
        return false;
    }
    out=candidate;return true;
}
static inline bool TLinkDiagnosticLogOptions(id input,TLinkDiagnosticLogQuery::Options &options,NSString **subsystem,NSString **category,NSString **failure=nullptr){
    using namespace TLinkDiagnosticLogQuery;
    if(failure)*failure=@"log_query_invalid_options";
    if(!input)input=@{};if(![input isKindOfClass:[NSDictionary class]]||[input count]>10)return false;
    NSDictionary *value=input;NSSet *keys=[NSSet setWithArray:@[@"source",@"severity",@"subsystem",@"category",@"sinceMs",@"untilMs",@"maxLines",@"maxBytes",@"maxScanLines",@"timeoutMs"]];
    for(id key in value)if(![key isKindOfClass:[NSString class]]||![keys containsObject:key])return false;
    id source=value[@"source"];
    if(source&&(![source isKindOfClass:[NSString class]]||![source length]||[source length]>64))return false;
    if(source&&![source isEqual:@"ptios_service_ui"]){if(failure)*failure=@"log_query_source_unsupported";return false;}
    NSArray *levels=@[@"any",@"unknown",@"debug",@"info",@"notice",@"warning",@"error",@"fault"];
    id level=value[@"severity"]?:@"any";NSUInteger index=[levels indexOfObject:level];if(index==NSNotFound)return false;
    options.severity=Severity(index);
    for(NSString *key in @[@"subsystem",@"category"]){id text=value[key];
        if(text&&(![text isKindOfClass:[NSString class]]||![text length]||[text length]>64))return false;
        if(text){for(NSUInteger i=0;i<[text length];++i){unichar c=[text characterAtIndex:i];if(c<33||c>126)return false;}}
    }
    if(subsystem)*subsystem=value[@"subsystem"];if(category)*category=value[@"category"];
    uint64_t number=0;
    if(value[@"maxLines"]){if(!TLinkDiagnosticLogInteger(value[@"maxLines"],1,200,number))return false;options.maxLines=size_t(number);}
    if(value[@"maxBytes"]){if(!TLinkDiagnosticLogInteger(value[@"maxBytes"],EnvelopeBytes,65536,number))return false;options.maxBytes=size_t(number);}
    if(value[@"maxScanLines"]){if(!TLinkDiagnosticLogInteger(value[@"maxScanLines"],1,512,number))return false;options.maxScanLines=size_t(number);}
    if(value[@"timeoutMs"]){if(!TLinkDiagnosticLogInteger(value[@"timeoutMs"],1,250,number))return false;options.timeoutMs=number;}
    if(value[@"sinceMs"]){if(!TLinkDiagnosticLogInteger(value[@"sinceMs"],0,MaxEpoch,number))return false;options.sinceMs=number;}
    if(value[@"untilMs"]){if(!TLinkDiagnosticLogInteger(value[@"untilMs"],0,MaxEpoch,number))return false;options.untilMs=number;}
    return options.valid();
}
static inline NSDictionary *TLinkDiagnosticLogCapabilities(){
    return @{@"schema":@"diagnostic_log_query_capabilities_v1",@"querySchema":@"diagnostic_log_query_v1",@"supported":@YES,
        @"runtime":@"ptios_control_app",@"sources":@[@"ptios_service_ui"],@"scope":@"this_process_retained_service_ui_entries",
        @"filters":@[@"severity",@"subsystem",@"category",@"sinceMs",@"untilMs"],@"severityAttribution":@"unknown_for_legacy_append",
        @"subsystemAttribution":@"ptios_component_not_os_subsystem",@"timestampSource":@"store_ingestion_wall_epoch_ms",
        @"maxLines":@200,@"maxBytes":@65536,@"maxScanLines":@512,@"maxLineUTF16Units":@1024,@"maxTimeoutMs":@250,
        @"streamSupported":@YES,@"streamSchema":@"diagnostic_log_stream_v1",@"crashReportsSupported":@YES,@"crashReportsAPI":@"TLinkDiagnosticCrashReports",@"systemWideSupported":@NO,@"remoteTransportSupported":@NO,
        @"cancellation":@"inherited_native_budget",@"redaction":@"suppress_sensitive_lines_v1"};
}
static inline NSString *TLinkDiagnosticLogText(NSString *line,bool &truncated,bool &redacted){
    const size_t count=TLinkConsoleLogPrefix(line.length,TLinkDiagnosticLogQuery::MaxLineUnits,[line](size_t i){return [line characterAtIndex:i];});
    truncated=count<line.length;
    NSString *text=count<line.length?[line substringToIndex:count]:line;
    // Bounded conservative suppression, before encoding or UI delivery. Never
    // inspect/log unbounded raw text or send known sensitive diagnostic lines.
    for(NSString *word in @[@"password",@"passcode",@"secret",@"token",@"bearer",@"authorization",@"cookie",@"credential",@"license_key",@"license-key",@"licensekey",@"private_key",@"private-key",@"privatekey",@"api_key",@"apikey",@"clipboard",@"pasteboard",@"account",@"serial",@"idfv",@"udid",@"mật khẩu",@"tài khoản"]){
        if([text rangeOfString:word options:NSCaseInsensitiveSearch].location!=NSNotFound){redacted=true;return @"[REDACTED sensitive diagnostic]";}
    }
    return [text copy];
}
static inline bool TLinkDiagnosticLogTime(NSDate *date,uint64_t &value){
    if(!date)return false;
    const double ms=date.timeIntervalSince1970*1000;
    if(!std::isfinite(ms)||ms<0||ms>double(TLinkDiagnosticLogQuery::MaxEpoch))return false;
    value=uint64_t(ms);return true;
}
#endif
