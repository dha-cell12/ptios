#ifndef TLINK_OCR_THRESHOLD_H
#define TLINK_OCR_THRESHOLD_H
#include "TLinkOCRPolicy.h"
#include <array>
// Worker-only grayscale thresholding. The parent bounds pixels and owns the
// worker deadline; these loops do not run in the daemon's task queue.
inline bool TLinkOCRThreshold(uint8_t *gray,int width,int height,int mode){
    TLinkOCRImagePlan plan;
    if(!gray||!TLinkOCRPlanImage(width,height,1,false,plan)||mode<0||mode>2)return false;
    if(!mode)return true;
    const size_t count=size_t(plan.pixels);
    if(mode==1){
        std::array<uint64_t,256> bins{};double total=0;
        for(size_t i=0;i<count;++i){++bins[gray[i]];total+=gray[i];}
        uint64_t left=0;double sum=0,best=-1;unsigned threshold=0;
        for(unsigned i=0;i<256;++i){
            left+=bins[i];sum+=double(i)*bins[i];if(!left||left==count)continue;
            const double delta=sum/double(left)-(total-sum)/double(count-left);
            const double variance=double(left)*double(count-left)*delta*delta;
            if(variance>best){best=variance;threshold=i;}
        }
        for(size_t i=0;i<count;++i)gray[i]=gray[i]>threshold?255:0;
        return true;
    }
    const int block=std::max(11,(std::min(width,height)/12)|1),radius=block/2;
    const double sigma=0.3*(double(radius)-1)+0.8;
    std::vector<double> kernel(size_t(block),0);double sum=0;
    for(int i=0;i<block;++i){const double x=i-radius;kernel[size_t(i)]=std::exp(-x*x/(2*sigma*sigma));sum+=kernel[size_t(i)];}
    for(auto &v:kernel)v/=sum;
    std::vector<float> horizontal(count);
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        double v=0;for(int k=0;k<block;++k)v+=kernel[size_t(k)]*gray[size_t(y)*width+std::max(0,std::min(width-1,x+k-radius))];
        horizontal[size_t(y)*width+x]=float(v);
    }
    // Preserve the source until the entire horizontal pass has completed.
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        double v=0;for(int k=0;k<block;++k)v+=kernel[size_t(k)]*horizontal[size_t(std::max(0,std::min(height-1,y+k-radius)))*width+x];
        const int mean=int(std::llround(v));const size_t index=size_t(y)*width+x;
        gray[index]=int(gray[index])>mean-7?255:0;
    }
    return true;
}
#endif
