#pragma once
#include <algorithm>

// The B2 extension sits south of the old envelope. The real slabs are at
// -7.030 and -3.780 m. Feather inside the masonry; let the rear overlap the
// existing gym behind the open passage. All coordinates are metres.
namespace QRallyCourt
{
    inline float Weight(float x,float y,float z)
    {
        const float sx=(std::min)(x-21.09f,28.41f-x);
        const float sy=(std::min)(y+1.79f,2.91f-y);
        const float sz=(std::min)(z+7.03f,-3.78f-z);
        const float inside=(std::min)((std::min)(sx,sy),sz);
        const float w=(std::max)(0.f,(std::min)(1.f,(inside+.078f)/.078f));
        return w*w*(3.f-2.f*w);
    }
}
