#ifndef TLINK_APP_QUERIES_JS_H
#define TLINK_APP_QUERIES_JS_H
#include "TLinkAppQueriesBindings.h"
#import <JavaScriptCore/JavaScriptCore.h>

struct TLinkAppQueryJSNames {
    JSPropertyNameArrayRef value;explicit TLinkAppQueryJSNames(JSPropertyNameArrayRef ref):value(ref){}
    ~TLinkAppQueryJSNames(){if(value)JSPropertyNameArrayRelease(value);}
    TLinkAppQueryJSNames(const TLinkAppQueryJSNames &)=delete;
    TLinkAppQueryJSNames &operator=(const TLinkAppQueryJSNames &)=delete;
};
struct TLinkAppQueryJSString {
    JSStringRef value;explicit TLinkAppQueryJSString(JSStringRef ref):value(ref){}
    ~TLinkAppQueryJSString(){if(value)JSStringRelease(value);}
    TLinkAppQueryJSString(const TLinkAppQueryJSString &)=delete;
    TLinkAppQueryJSString &operator=(const TLinkAppQueryJSString &)=delete;
};

// Copy at most the one option and bounded ASCII URI. Never stringify arbitrary
// objects or copy a complete JS object graph into Foundation for this API.
static inline NSDictionary *TLinkAppQueryJSRequest(BOOL lookup,JSValue *url,JSValue *options){
    @try{try{
        NSMutableDictionary *request=[@{@"operation":lookup?@"urlHandler":@"running"} mutableCopy];
        if(options&&!options.isUndefined&&!options.isNull){
            if(!options.isObject||options.isArray||options.isDate)return nil;
            JSContextRef context=options.context.JSGlobalContextRef;JSValueRef exception=nullptr;
            JSObjectRef object=JSValueToObject(context,options.JSValueRef,&exception);if(!object||exception||JSObjectIsFunction(context,object))return nil;
            JSPropertyNameArrayRef keys=JSObjectCopyPropertyNames(context,object);if(!keys)return nil;
            TLinkAppQueryJSNames namesOwner(keys);
            bool valid=true;JSValueRef limit=nullptr;
            const size_t count=JSPropertyNameArrayGetCount(keys);
            if(count>1)valid=false;
            else if(count==1){JSStringRef key=JSPropertyNameArrayGetNameAtIndex(keys,0);
                if(!JSStringIsEqualToUTF8CString(key,"limit"))valid=false;
                else limit=JSObjectGetProperty(context,object,key,&exception);
            }
            if(!valid||exception)return nil;
            if(limit){if(!JSValueIsNumber(context,limit))return nil;const double n=JSValueToNumber(context,limit,&exception);
                if(exception||!std::isfinite(n)||n<1||n>TLinkAppQueries::MaxItems||std::floor(n)!=n)return nil;
                request[@"limit"]=@(uint64_t(n));}
        }
        if(lookup){
            if(!url||!url.isString)return nil;
            JSContextRef context=url.context.JSGlobalContextRef;JSValueRef exception=nullptr;
            JSStringRef string=JSValueToStringCopy(context,url.JSValueRef,&exception);TLinkAppQueryJSString stringOwner(string);if(!string||exception)return nil;
            const size_t length=JSStringGetLength(string);const JSChar *characters=JSStringGetCharactersPtr(string);
            std::string bytes;bool valid=length>0&&length<=TLinkAppQueries::MaxURL&&characters;
            if(valid){bytes.reserve(length);for(size_t i=0;i<length;++i){if(characters[i]>0x7f){valid=false;break;}bytes.push_back(char(characters[i]));}}
            if(!valid)return nil;std::string scheme;
            if(!TLinkAppQueries::scheme(bytes,scheme))return nil;
            // Retain only the scheme in the native request, not URL secrets.
            request[@"url"]=[NSString stringWithUTF8String:(scheme+":").c_str()];
        }
        return request;
    }catch(...){return nil;}}@catch(NSException *exception){(void)exception;return nil;}
}
#endif
