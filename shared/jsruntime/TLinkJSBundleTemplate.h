#pragma once
#import <Foundation/Foundation.h>

// UI-only project creation shared by Root and TrollStore. No native permissions.
static inline NSString *TLinkJSSDKTemplateEntry(void){return @"main.js";}
static inline NSDictionary *TLinkJSSDKTemplateManifest(NSString *name){
    return @{@"name":name?:@"Script",@"runtime":@"javascriptcore",@"apiVersion":@2,
        @"entry":TLinkJSSDKTemplateEntry(),@"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",
        @"requiredCapabilities":@[@"runtime.info",@"sleep"],@"optionalCapabilities":@[]};
}
static inline NSString *TLinkJSSDKTemplateSource(void){
    return @"if(typeof device==='undefined'||!device.runtime||device.runtime.apiVersion!==2)throw new Error('PTIOS SDK v2 is required');\n"
        "var info=device.runtime.info().value;\n"
        "console.log('SDK v2',info.runtime,info.execution);\n"
        "var delay=device.sleep(20);\n"
        "if(!delay.ok)throw new Error(delay.code);\n"
        "console.log('Requested milliseconds:',delay.value.requestedMs);\n";
}
