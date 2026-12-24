#ifndef TLINK_GRAY_SAD_H
#define TLINK_GRAY_SAD_H
#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

// Mat-compatible immutable grayscale rows. Callers own geometry/storage admission
// and supply their existing stop, row-work and 4096-pixel-work policies.
// Policies run synchronously and never escape, so adapters may borrow their
// function-local request owners without extra shared_ptr retains per scan.
template<class Image,class Template,class Stop,class RowWork,class ChunkWork>
inline long long TLinkGraySAD(const Image &image,const Template &templ,
        int x0,int y0,int x1,int y1,int step,int *bestX,int *bestY,
        Stop stopped,RowWork rowWork,ChunkWork chunkWork){
    const int width=templ.cols,height=templ.rows;
    const int64_t left=std::max(x0,0),top=std::max(y0,0);
    const int64_t right=std::min(int64_t(x1),int64_t(image.cols)-width);
    const int64_t bottom=std::min(int64_t(y1),int64_t(image.rows)-height);
    const int64_t increment=step<=0?1:step;
    long long best=LLONG_MAX;int bx=0,by=0;
    if(left>right||top>bottom){
        if(bestX)*bestX=0;
        if(bestY)*bestY=0;
        return best;
    }
    for(int64_t y=top;y<=bottom;y+=increment){
        if(stopped())return LLONG_MAX;
        for(int64_t x=left;x<=right;x+=increment){
            long long sad=0;
            for(int ty=0;ty<height;++ty){
                if((ty&31)==0&&stopped())return LLONG_MAX;
                if(!rowWork(size_t(width)))return LLONG_MAX;
                const unsigned char *source=image.template ptr<unsigned char>(int(y)+ty)+int(x);
                const unsigned char *target=templ.template ptr<unsigned char>(ty);
                for(int tx=0;tx<width;++tx){
                    if((tx&4095)==0&&!chunkWork(tx,width))return LLONG_MAX;
                    sad+=std::abs(int(source[tx])-int(target[tx]));
                }
                if(sad>=best)break;
            }
            if(sad<best){best=sad;bx=int(x);by=int(y);}
        }
    }
    // Cancellation and provider exceptions leave caller outputs untouched;
    // an empty search window publishes zero as on the original adapters.
    if(bestX)*bestX=bx;
    if(bestY)*bestY=by;
    return best;
}
#endif
