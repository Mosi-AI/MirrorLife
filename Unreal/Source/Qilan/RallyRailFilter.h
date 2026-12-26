#pragma once
#include <cstdint>
#include <cstring>

// RallySled is packed into two *shared* material batches in rigid.bin.
// Identify each complete, connected subrange by its original float bits
// and local topology. The file, other materials and numbered parts stay put.
// No section IDs, absolute offsets or bounding-box triangle deletion.
namespace QRallyRail
{
    struct Slice { int begin=0,count=0; };
    template<class Point>
    inline Slice Locate(unsigned kind,unsigned mask,const Point* v,int nv,const int* indices,int ni)
    {
        static_assert(sizeof(Point)==12);
        if(mask!=15u || (kind!=1u&&kind!=2u) || !v || !indices || ni%3)return {};
        const int width=kind==1u?310:569;
        const int faces=kind==1u?560:926;
        const float firstX=kind==1u?2209.2866f:2234.886f;
        const std::uint32_t geometry=kind==1u?0xb2522789u:0xe9cfa74cu;
        const std::uint32_t topology=kind==1u?0xd2cd14c8u:0xc2149e80u;
        for(int first=0;first+width<=nv;++first){
            if(v[first].X<firstX-.001f || v[first].X>firstX+.001f)continue;
            std::uint32_t signature=2166136261u;
            for(int j=first;j<first+width;++j){
                std::uint32_t bits[3];
                std::memcpy(bits,v+j,sizeof bits);
                for(auto word:bits)signature=(signature^word)*16777619u;
            }
            if(signature!=geometry)continue;
            signature=2166136261u;
            int start=-1,count=0;
            for(int j=0;j<ni;++j){
                const int id=indices[j];
                if(id<first || id>=first+width)continue;
                if(start<0)start=j;
                if(j!=start+count)return {};
                signature=(signature^std::uint32_t(id-first))*16777619u;
                ++count;
            }
            if(start<0 || start%3 || count!=3*faces || signature!=topology)return {};
            return {start,count};
        }
        return {};
    }
}
