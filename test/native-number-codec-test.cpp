#include "../shared/TLinkNativeTouchRequest.h"
#include "../shared/TLinkNativeFramePick.h"
#include "../shared/TLinkNativeColorPoints.h"
#include "../shared/TLinkNativeColorMulti.h"
#include "../shared/TLinkNativeFrameImage.h"
#include "../shared/TLinkNativeOCRInput.h"
#include <cassert>
#include <cfenv>
#include <clocale>
#include <climits>
#include <cfloat>
#include <limits>
#include <string>
#include "fixtures/native-number-before-consolidation.inc"

static void equalNumber(double expected,double actual) {
    if(std::isnan(expected))assert(std::isnan(actual));
    else assert(std::memcmp(&expected,&actual,sizeof(actual))==0);
}
static void numberCase(double value) {
    for(bool narrow:{false,true}){
        size_t oldBytes=817,newBytes=817;
        const double expected=PriorNativeNumber::TLinkNativeTouchJSNumber(value,narrow,&oldBytes);
        const double actual=TLinkNativeTouchJSNumber(value,narrow,&newBytes);
        equalNumber(expected,actual);assert(oldBytes==newBytes);
        equalNumber(expected,TLinkNativeTouchJSNumber(value,narrow));
    }
    size_t oldBytes=817,newBytes=817;
    const double expected=PriorNativeNumber::TLinkNativeFrameJSCoordinate(value,&oldBytes);
    equalNumber(expected,TLinkNativeFrameJSCoordinate(value,&newBytes));assert(oldBytes==newBytes);
    equalNumber(expected,TLinkNativeFrameJSCoordinate(value));
}
static void integerCase(int value) {
    char old[32];const int count=std::snprintf(old,sizeof(old),"%d",value);assert(count>0);
    assert(TLinkNativeIntegerBytes(value)==size_t(count));
    assert(TLinkNativeTouchIntegerBytes(value)==size_t(count));
    assert(TLinkFramePickIntegerBytes(value)==size_t(count));
    assert(PriorNativeNumber::TLinkFramePickIntegerBytes(value)==size_t(count));
}
struct NumberRandom {
    uint64_t state=918276;
    uint64_t next(){state=state*6364136223846793005ULL+1442695040888963407ULL;return state;}
    int integer(){const uint32_t bits=uint32_t(next()>>32);int value;static_assert(sizeof(value)==sizeof(bits),"32-bit int");std::memcpy(&value,&bits,sizeof(value));return value;}
    double finiteValue(){uint64_t bits=next();if((bits&0x7ff0000000000000ULL)==0x7ff0000000000000ULL)bits^=0x0010000000000000ULL;
        double value;std::memcpy(&value,&bits,sizeof(value));return value;}
};
static void localeAndRoundingCases() {
    const char *name=std::setlocale(LC_NUMERIC,nullptr);assert(name);const std::string saved(name);
    unsigned locales=0;
    for(const char *candidate:{"C","fr_FR.UTF-8","de_DE.UTF-8","French_France.1252","German_Germany.1252"}){
        if(!std::setlocale(LC_NUMERIC,candidate))continue;
        ++locales;
        for(double value:{-1234.565,-0.005,-0.0,0.005,0.5,1.5,2.5,9999.95,1e308})numberCase(value);
        for(int value:{INT_MIN,-1001,-1,0,1,9999,INT_MAX})integerCase(value);
    }
    assert(locales&&std::setlocale(LC_NUMERIC,saved.c_str()));
    const int savedRounding=std::fegetround();assert(savedRounding!=-1);
    for(int mode:{FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}){
        if(std::fesetround(mode)!=0)continue;
        for(double value:{-2.5,-1.005,-0.5,-0.005,-0.0,0.005,0.5,1.005,2.5,1e308})numberCase(value);
    }
    assert(std::fesetround(savedRounding)==0);
    std::printf("Native number locale/rounding passed: %u available numeric locales and supported rounding modes.\n",locales);
}
static void sizeCases(NumberRandom &random) {
    for(unsigned trial=0;trial<10000;++trial){
        TLinkNativeColorPointsRequest current;PriorNativeNumber::TLinkNativeColorPointsRequest before;
        // Include retained tables beyond the 512-point cap and invalid RGB data.
        const unsigned count=trial<8?510+trial:trial%7;
        for(unsigned n=0;n<count;++n){
            const double x=n%31?double(random.integer()%10000):NAN,y=double(random.integer()%10000);
            const int red=random.integer(),green=random.integer(),blue=random.integer();
            current.append(x,y,red,green,blue);before.append(x,y,red,green,blue);
            assert(current.tableUnits==before.tableUnits&&current.pointCount==before.pointCount&&current.tableValid==before.tableValid);
        }
        assert(current.points.size()==before.points.size());
        for(size_t n=0;n<current.points.size();++n){
            const auto &a=current.points[n],&b=before.points[n];
            assert(a.dx==b.dx&&a.dy==b.dy&&a.r==b.r&&a.g==b.g&&a.b==b.b);
        }
        current.mode=before.mode=random.integer();
        for(size_t units:{size_t(0),size_t(8191),size_t(8192),size_t(8193),SIZE_MAX}){
            current.toleranceUnits=before.toleranceUnits=units;
            assert(TLinkNativeColorPointsInputFits(current)==PriorNativeNumber::TLinkNativeColorPointsInputFits(before));
        }
        TLinkNativeColorMultiRequest multi;PriorNativeNumber::TLinkNativeColorMultiRequest oldMulti;
        multi.colors.mode=oldMulti.colors.mode=current.mode;multi.skip=oldMulti.skip=random.integer();
        multi.regionUnits=oldMulti.regionUnits=size_t(trial%8200);
        multi.colors.tableUnits=oldMulti.colors.tableUnits=trial%13?trial%8200:SIZE_MAX;
        multi.colors.toleranceUnits=oldMulti.colors.toleranceUnits=trial%17?trial%12:SIZE_MAX;
        assert(TLinkNativeColorMultiInputFits(multi)==PriorNativeNumber::TLinkNativeColorMultiInputFits(oldMulti));

        TLinkNativeFrameImageRequest image;image.frameId=random.integer();image.imageId=random.integer();
        image.pixelSkip=random.integer();image.maxAgeMs=random.integer();
        image.regionUnits=trial%19?trial%8200:SIZE_MAX;image.scalarUnits=trial%23?trial%8200:SIZE_MAX;
        const int oem=random.integer(),psm=random.integer();
        for(size_t coord:{size_t(0),size_t(8191),size_t(8192),size_t(8193),SIZE_MAX}){
            assert(TLinkNativeFrameImageInputFits(image,coord)==PriorNativeNumber::TLinkNativeFrameImageInputFits(image,coord));
            assert(TLinkNativeOCRInputFits(image.frameId,oem,psm,image.imageId,image.pixelSkip,image.maxAgeMs,image.regionUnits,image.scalarUnits,0,coord)==
                PriorNativeNumber::TLinkNativeOCRInputFits(image.frameId,oem,psm,image.imageId,image.pixelSkip,image.maxAgeMs,image.regionUnits,image.scalarUnits,0,coord));
        }
        char digits[160];const int bytes=std::snprintf(digits,sizeof(digits),"%d%d%d%d",image.frameId,image.imageId,image.pixelSkip,image.maxAgeMs);
        assert(bytes>0);image.regionUnits=image.scalarUnits=0;const size_t cap=8192-26-size_t(bytes);
        assert(TLinkNativeFrameImageInputFits(image,cap)&&!TLinkNativeFrameImageInputFits(image,cap+1));
        const int ocrBytes=std::snprintf(digits,sizeof(digits),"%d%d%d%d%d%d",image.frameId,oem,psm,image.imageId,image.pixelSkip,image.maxAgeMs);
        assert(ocrBytes>0);const size_t ocrCap=8192-26-size_t(ocrBytes);
        assert(TLinkNativeOCRInputFits(image.frameId,oem,psm,image.imageId,image.pixelSkip,image.maxAgeMs,0,0,0,ocrCap));
        assert(!TLinkNativeOCRInputFits(image.frameId,oem,psm,image.imageId,image.pixelSkip,image.maxAgeMs,0,0,0,ocrCap+1));
    }
}
void testNativeNumberCodec() {
    for(double value:{-DBL_MAX,-DBL_MIN,-std::numeric_limits<double>::denorm_min(),-9999.9,-2.5,-0.005,-0.0,
        0.0,0.005,0.5,1.005,2.5,9999.9,DBL_MIN,DBL_MAX,double(INFINITY),-double(INFINITY),double(NAN)})numberCase(value);
    for(double tie:{0.005,0.5,1.005,9999.5}){
        numberCase(std::nextafter(tie,-INFINITY));numberCase(std::nextafter(tie,INFINITY));
    }
    for(int value:{INT_MIN,-1000,-1,0,1,9999,INT_MAX})integerCase(value);
    NumberRandom random;
    for(unsigned trial=0;trial<100000;++trial){numberCase(random.finiteValue());integerCase(random.integer());}
    localeAndRoundingCases();sizeCases(random);
    puts("Native number codec passed: 100k frozen touch/frame round-trips and integer lengths, signed zero/nonfinite/float overflow, 10k complete color tables/input limits, exact OCR/image ingress and SIZE_MAX boundaries.");
}
