#import <Foundation/Foundation.h>
#include "../shared/TLinkVisionOCRWire.h"
#include <cassert>
#include <climits>
#include <cmath>
#include <cstdio>
#include <stdexcept>

static NSData *pathData=nil;
static unsigned reads=0,sends=0,pathFault=0;
static NSString *lastPath=nil;
static NSData *lastPayload=nil;
static int lastProtocol=0;
static NSData *FixtureReadPath(NSString *path){
    ++reads;lastPath=[path copy];
    if(pathFault==1)[NSException raise:@"FixturePath" format:@"read"];
    if(pathFault==2)throw std::runtime_error("path read");
    return pathData;
}
static NSString *TLinkBase64UTF8String(NSString *value){
    NSData *data=[(value?:@"") dataUsingEncoding:NSUTF8StringEncoding];
    return [data base64EncodedStringWithOptions:0]?:@"";
}
static NSData *TLinkError(NSString *message){return [message dataUsingEncoding:NSUTF8StringEncoding];}
static NSData *TLinkSendUIServiceVisionOCRRequest(NSString *line,NSData *payload,int version){
    ++sends;lastPayload=payload;lastProtocol=version;
    return [line dataUsingEncoding:NSUTF8StringEncoding];
}
namespace Before {
#include "VisionWireBefore.inc"
}
namespace Current {
#include "VisionSenderUnderTest.inc"
}
static bool same(NSData *a,NSData *b){return a==b||[a isEqualToData:b];}
static void senderCases(){
    const unichar nulText[]={'a',0,'b'};
    NSString *nul=[NSString stringWithCharacters:nulText length:3];
    NSArray *strings=@[@"",@"app_cpu",@"xxt_compat",@"Tiếng Việt 测试",@"a;;b\nnext",nul,[NSNull null]];
    for(unsigned n=0;n<1000;++n){@autoreleasepool{
        NSString *words=strings[n%strings.count],*languages=strings[(n+1)%strings.count],*profile=strings[(n+2)%strings.count];
        if((id)words==[NSNull null])words=nil;
        if((id)languages==[NSNull null])languages=nil;
        if((id)profile==[NSNull null])profile=nil;
        const double x=n%13==0?-0.0:(double(n)-500.5),y=n%29==0?NAN:-double(n)*0.5;
        CGRect region=CGRectMake(x,y,n%37==0?INFINITY:double(n)+0.5,double(n%900));
        const CGFloat minimum=n%11==0?-0.0:CGFloat(n)/1000000.0;
        const int level=n%19==0?INT_MIN:int(n%3);
        NSData *png=[NSMutableData dataWithLength:n%15];
        unsigned before=sends;
        NSData *expected=Before::TLinkRunUIServiceVisionOCRPNG(png,region,words,minimum,level,languages,n%2,profile);
        const unsigned effects=sends-before;const int version=lastProtocol;
        before=sends;
        NSData *actual=Current::TLinkRunUIServiceVisionOCRPNG(png,region,words,minimum,level,languages,n%2,profile);
        assert((same(expected,actual)&&sends-before==effects));
        if(effects)assert((lastPayload==png&&lastProtocol==version&&version==3));

        const int width=n%17==0?0:int(n%7+1),height=int(n%9+1),stride=width*4+int(n%3)*4;
        NSData *rgba=[NSMutableData dataWithLength:NSUInteger(height*stride)+(n%23==0?1:0)];
        before=sends;
        expected=Before::TLinkRunUIServiceVisionOCRRawRGBA(rgba,width,height,stride,region,words,minimum,level,languages,n%2,profile);
        const unsigned rawEffects=sends-before;
        before=sends;
        actual=Current::TLinkRunUIServiceVisionOCRRawRGBA(rgba,width,height,stride,region,words,minimum,level,languages,n%2,profile);
        assert((same(expected,actual)&&sends-before==rawEffects));
        if(rawEffects)assert((lastPayload==rgba&&lastProtocol==4));
    }}
    const unsigned before=sends;
    NSData *refused=Current::TLinkRunUIServiceVisionOCRRawRGBA([NSMutableData dataWithLength:1],INT_MAX,INT_MAX,INT_MAX,CGRectZero,nil,0,0,nil,false,nil);
    assert(([refused isEqual:TLinkError(@"uiservice_ocr_bridge_invalid_raw_rgba")]&&sends==before));
    assert((!TLinkVisionOCRWireEncode(TLinkVisionOCRWire::Version::PathPNG,1,0,0,0,CGRectZero,0,0,@"",@"",false,nil)));
}

static void compareDecode(NSString *line,NSData *inlineData){
    reads=0;lastPath=nil;
    id expected=Before::Decode(line,inlineData);
    const unsigned expectedReads=reads;NSString *expectedPath=lastPath;
    reads=0;lastPath=nil;
    TLinkVisionOCRWireRequest actual;
    NSString *error=TLinkVisionOCRWireDecode(line,inlineData,^NSData *(NSString *path){return FixtureReadPath(path);},actual);
    assert((reads==expectedReads&&(expectedPath==lastPath||[expectedPath isEqual:lastPath])));
    if([expected isKindOfClass:[NSString class]]){
        if(![expected isEqual:error])fprintf(stderr,"decode mismatch: %s\n",line.UTF8String);
        assert(([expected isEqual:error]&&!actual.parts&&!actual.imageData));
    }else{
        assert((!error&&[expected[@"parts"] isEqual:actual.parts]&&expected[@"imageData"]==actual.imageData));
        assert(([expected[@"raw"] boolValue]==(actual.version==TLinkVisionOCRWire::Version::InlineRGBA)));
        assert(([expected[@"metadataOffset"] unsignedIntegerValue]==actual.metadataOffset));
    }
    // The ingress contract deliberately precedes trimming/full header validation.
    NSArray *parts=[line componentsSeparatedByString:@";;"];
    const bool inlineHeader=parts.count>=2&&([parts[0] isEqualToString:@"3"]||[parts[0] isEqualToString:@"4"]);
    const auto ingress=TLinkVisionOCRWirePlanIngress(line);
    assert((ingress.inlinePayload==inlineHeader));
    if(inlineHeader)assert((ingress.length==(unsigned long long)[parts[1] longLongValue]));
}
static void decoderCases(){
    NSData *eight=[NSMutableData dataWithLength:8];pathData=eight;
    NSArray *versions=@[@"",@"0",@"1",@"2",@"3",@"4",@"04",@" 4",@"5"];
    NSArray *lengths=@[@"0",@"8",@"7",@"9",@"33554432",@"33554433",@"-1",@"18446744073709551615",@"8tail",@" 8"];
    for(NSString *version in versions)for(NSUInteger count=1;count<19;++count)for(NSString *length in lengths){@autoreleasepool{
        NSMutableArray *fields=[NSMutableArray array];for(NSUInteger n=0;n<count;++n)[fields addObject:@"0"];
        fields[0]=version;if(count>1)fields[1]=[version isEqual:@"2"]?@"/var/mobile/Library/TLinkauto/tmp/appocr-fixture.png":length;
        compareDecode([fields componentsJoinedByString:@";;"],eight);
    }}
    for(NSString *path in @[@"",@"/tmp/appocr-fixture.png",@"/var/mobile/Library/TLinkauto/tmp/appocr-fixture.png"]){
        NSString *line=[NSString stringWithFormat:@"2;;%@;;0;;0;;1;;1;;0;;0;;;;;;0;;app_cpu\r\n",path];
        pathData=nil;compareDecode(line,eight);pathData=eight;compareDecode(line,nil);
    }
    compareDecode(nil,nil);compareDecode(@"\n",nil);
    @autoreleasepool{
        NSData *maximum=[NSMutableData dataWithLength:NSUInteger(TLinkVisionOCRWire::MaxPayloadBytes)];
        compareDecode(@"3;;33554432;;0;;0;;1;;1;;0;;0;;;;;;0;;app_cpu",maximum);
        pathData=maximum;compareDecode(@"2;;/var/mobile/Library/TLinkauto/tmp/appocr-fixture.png;;0;;0;;1;;1;;0;;0;;;;;;0;;app_cpu",nil);
        pathData=nil;
    }
    NSString *valid=@"2;;/var/mobile/Library/TLinkauto/tmp/appocr-fixture.png;;0;;0;;1;;1;;0;;0;;;;;;0;;app_cpu";
    for(unsigned kind=1;kind<=2;++kind){pathFault=kind;unsigned caught=0;
        @try{try{(void)Before::Decode(valid,nil);}catch(const std::runtime_error &){++caught;}}
        @catch(__unused NSException *exception){++caught;}
        @try{try{TLinkVisionOCRWireRequest out;(void)TLinkVisionOCRWireDecode(valid,nil,^NSData *(NSString *path){return FixtureReadPath(path);},out);}catch(const std::runtime_error &){++caught;}}
        @catch(__unused NSException *exception){++caught;}
        assert((caught==2));
    }
    pathFault=0;
}
static void ownershipCases(){
    TLinkVisionOCRWireRequest held;
    @autoreleasepool{
        NSMutableData *bytes=[NSMutableData dataWithLength:8];
        NSMutableString *line=[@"3;;8;;0;;0;;1;;1;;0;;0;;;;;;0;;app_cpu" mutableCopy];
        assert((!TLinkVisionOCRWireDecode(line,bytes,^NSData *(NSString *path){return FixtureReadPath(path);},held)));
        [line setString:@"replaced"];
    }
    assert((held.imageData.length==8&&held.parts.count==12&&[held.parts[11] isEqual:@"app_cpu"]));
    NSArray *before=held.parts;
    assert((TLinkVisionOCRWireDecode(@"invalid",nil,^NSData *(NSString *path){return FixtureReadPath(path);},held)&&held.parts==before));
}
int main(){@autoreleasepool{
    senderCases();decoderCases();ownershipCases();
    pathData=nil;lastPayload=nil;lastPath=nil;
    puts("Vision OCR wire Foundation passed: 2000 frozen sender headers/effects, 1620 receiver admission/error/offset cases, 2/3/4 transport ordering, 32-MiB boundaries, signed/prefix numeric rules, Unicode/nonfinite formatting, NS/C++ path faults and retained request ownership. Vision and device execution remain separate.");
}return 0;}
