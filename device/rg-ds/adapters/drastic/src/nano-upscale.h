#pragma once
#include "session-protocol.h"
#include <cstring>

namespace nano {
// Duplicate texels before the last linear stretch (Sharp), or preserve
// diagonal edges with Scale2x. Each panel has its own clamped border.
inline void upscale2x(const uint32_t* src,uint32_t* dst,int stride,bool edges) {
    constexpr int w=dijon::dsWidth,h=dijon::dsHeight;
    for(int y=0;y<h;++y,src+=w,dst+=stride*2) {
        auto* second=dst+stride;
        if(!edges) {
            for(int x=0;x<w;++x) dst[2*x]=dst[2*x+1]=src[x];
            std::memcpy(second,dst,w*2*sizeof(*dst));
            continue;
        }
        auto* above=y?src-w:src;
        auto* below=y+1<h?src+w:src;
        for(int x=0;x<w;++x) {
            auto c=src[x],u=above[x],d=below[x],l=x?src[x-1]:c,r=x+1<w?src[x+1]:c;
            bool edge=u!=d && l!=r;
            dst[2*x]     =edge && l==u?u:c;
            dst[2*x+1]   =edge && r==u?u:c;
            second[2*x]  =edge && l==d?d:c;
            second[2*x+1]=edge && r==d?d:c;
        }
    }
}
}
