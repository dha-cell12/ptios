#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../shared/TLinkNativeTouchInput.h"
#include "fixtures/native-touch-input-before-consolidation.inc"
#include "NativeTouchInputUnderTest.inc"

static void scalarCase(NSString *text) {
    for (unsigned frontend=0; frontend<2; ++frontend) {
        for (unsigned output=0; output<2; ++output) {
            double expected=127.25,actual=expected;
            const bool oldOK=preceding_zx_parseZoomNumber(text,output?&expected:nullptr);
            const bool newOK=frontend?TLinkParseZoomNumber(text,output?&actual:nullptr):zx_parseZoomNumber(text,output?&actual:nullptr);
            assert(oldOK==newOK&&std::memcmp(&expected,&actual,sizeof(actual))==0);
            int oldInt=187,newInt=oldInt;
            const bool oldInteger=preceding_zx_parseZoomInteger(text,output?&oldInt:nullptr);
            const bool newInteger=frontend?TLinkParseZoomInteger(text,output?&newInt:nullptr):zx_parseZoomInteger(text,output?&newInt:nullptr);
            assert(oldInteger==newInteger&&oldInt==newInt);
        }
    }
}
static void gestureCase(NSString *text) {
    for (unsigned frontend=0; frontend<2; ++frontend) {
        for (unsigned outputs=0; outputs<4; ++outputs) {
            CGFloat oldX=127.25,oldY=-83.5,newX=oldX,newY=oldY;
            const bool expected=preceding_zx_parseGesturePoint(text,(outputs&1)?&oldX:nullptr,(outputs&2)?&oldY:nullptr);
            const bool actual=frontend?TLinkParseGesturePoint(text,(outputs&1)?&newX:nullptr,(outputs&2)?&newY:nullptr):
                zx_parseGesturePoint(text,(outputs&1)?&newX:nullptr,(outputs&2)?&newY:nullptr);
            assert(expected==actual&&std::memcmp(&oldX,&newX,sizeof(newX))==0&&std::memcmp(&oldY,&newY,sizeof(newY))==0);
        }
    }
}
int main() {
    @autoreleasepool {
        puts("Touch input Foundation: actual root/TrollStore wrappers and frozen NSScanner/floatValue parsers");
        const unichar embeddedNUL[]={ '1',0,',','2' };
        NSString *nul=[NSString stringWithCharacters:embeddedNUL length:4];
        NSArray<NSString *> *texts=@[@"",@" ",@"\n",@"0",@"-0",@"+0",@"0.95",@"1e3",@"1e-50",@"1e400",
            @"-1e400",@"nan",@"NaN",@"inf",@"-Infinity",@"1x",@"1 2",@" 123",@"123 ",@"\t-5\n",
            @"2147483647",@"2147483648",@"-2147483648",@"-2147483649",@"9223372036854775807",
            @"9223372036854775808",@"-9223372036854775809",@"0x12",@"1,2",@",",@"1,2,3",@"x, y",
            @"1.0000000596046448,-0",@"1e400,1e-400",@"１２,٣",@"ảnh,测试",nul];
        for (NSString *text in texts) { scalarCase(text);gestureCase(text); }
        scalarCase(nil);gestureCase(nil);
        scalarCase((NSString *)(id)[NSNull null]);scalarCase((NSString *)(id)@42);
        uint32_t random=9173;
        for (unsigned trial=0; trial<10000; ++trial) {
            @autoreleasepool {
                random=random*1664525U+1013904223U;
                const long long integer=(long long)random-2147483648LL;
                NSString *number=[NSString stringWithFormat:@"%lld.%06u",integer,trial%1000000U];
                scalarCase(number);
                gestureCase([NSString stringWithFormat:@"%@,%lld",number,-integer]);
            }
        }
        NSMutableString *changing=[@"12" mutableCopy];scalarCase(changing);
        [changing setString:@"12x"];scalarCase(changing);
        [changing setString:@"1,2"];gestureCase(changing);
        [changing setString:@"3,4,5"];gestureCase(changing);
        // The permissive gesture parser propagates a bad provider's exception;
        // neither adapter should silently convert it to a successful point.
        unsigned exceptions=0;
        for (unsigned frontend=0; frontend<3; ++frontend) {
            @try {
                CGFloat x=0,y=0;
                NSString *bad=(NSString *)(id)[NSNull null];
                if(frontend==0)preceding_zx_parseGesturePoint(bad,&x,&y);
                else if(frontend==1)zx_parseGesturePoint(bad,&x,&y);
                else TLinkParseGesturePoint(bad,&x,&y);
            } @catch (NSException *exception) { assert(exception);++exceptions; }
        }
        assert(exceptions==3);
        puts("Touch input Foundation passed: 10k frozen root/TrollStore scalar/gesture comparisons, integer/float/Unicode/NUL/whitespace boundaries, optional outputs, mutable inputs and exception parity.");
    }
}
