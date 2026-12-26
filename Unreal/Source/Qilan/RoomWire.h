#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <atomic>

namespace QRoom {
using U = std::uint32_t;
constexpr U Magic=0x514c5631, Version=0x524c3101, Multiplex=0x4d555831;
constexpr int Payload=1280*720*4, Samples=960, Slots=10;
struct Video {
    U serial, gen, mask, jack, lan;
    U reserved[11];
};
struct Page {
    volatile U words[64];
    U commands[64][8];
    Video header;
    std::uint8_t pixels[Payload];
    float pcm[Slots][Samples];
};
static_assert(offsetof(Page,commands)==256 && offsetof(Page,header)==2304);
static_assert(offsetof(Page,pixels)==2368 && offsetof(Page,pcm)==3688768 && sizeof(Page)==3727168);
inline void Barrier() { std::atomic_thread_fence(std::memory_order_seq_cst); }

// No waiting or graphics API calls. One UE consumer owns commands/read heads.
struct Wire {
    Page* page=nullptr;
    U gen=0, mask=0, lan=0, preferred=2, tag=0;
    U sequences[3]={};
    U source=0;
    bool Mux() const {return page && page->words[62]==Multiplex;}
    U Expected(U pcMask) const {return pcMask|((Mux()&&source)?1u:0u);}
    bool Control(U action,U value) {
        if(!Mux() || action>4 || value>(action==0?2u:action==4?3u:1u))return false;
        if(!Post(6,gen+1,action,value))return false;
        ++gen;
        if(action==0)source=value;
        if(!(Expected(mask)&preferred))preferred=(mask&2)?2:Expected(mask);
        return true;
    }
    bool Post(U op,U generation,U a=0,U b=0,U c=0,U d=0) {
        if (!page || page->words[0] || page->words[13]) return false;
        auto* s=page->words;
        const U head=s[16], used=head-s[17];
        // Reserve slots for releasing held buttons and changing route.
        if (used>=64 || (used>=60 && op!=5 && op!=1)) return false;
        U data[8]={head+1,op,generation,a,b,c,d,++tag};
        std::memcpy(page->commands[head%64],data,sizeof data);
        Barrier();
        s[16]=head+1;
        return true;
    }
    bool Route(U newMask,U newLan,U next) {
        if(newMask>3 || newLan>1 || next>2 || (Expected(newMask)&next)!=next) return false;
        if(!Post(1,gen+1,newLan,newMask,next)) return false;
        ++gen;mask=newMask;lan=newLan;preferred=next;
        return true;
    }
    U Actual() const {
        if(!page || !gen || page->words[23]!=gen) return 0;
        Barrier();
        if(Mux() && page->words[19]!=source)return 0;
        return page->words[10]&Expected(mask);
    }
    bool Accepts(const Video& h) const {
        if(!page || h.gen!=gen || !h.serial || (h.jack!=1 && h.jack!=2))return false;
        if(h.mask!=page->words[10] || h.lan!=page->words[1] || !(Actual()&h.jack))return false;
        const U last=sequences[h.jack];
        return !last || (h.serial!=last && U(h.serial-last)<0x80000000u);
    }
    bool Alive(U now) const {
        return page && page->words[7]==Magic && page->words[63]==Version &&
            !page->words[0] && !page->words[13] && U(now-page->words[32])<1800;
    }
    // One stereo PC mix. Explicitly tagged streams play only on their connector.
    bool Audio(float* dst,U jack) {
        if(!page)return false;
        auto* s=page->words;
        const U tail=s[31], count=s[30]-tail;
        if(!count)return false;
        if(count>Slots){s[31]=s[30];return false;}
        const U pos=tail%Slots;
        Barrier();
        const bool use=jack && (Actual()&jack) && s[40+pos]==gen &&
                      (!s[50+pos] || s[50+pos]==jack);
        if(use)std::memcpy(dst,page->pcm[pos],Samples*sizeof(float));
        Barrier();
        s[31]=tail+1;
        return use;
    }
};
}
