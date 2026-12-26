#pragma once
#include "RoomWire.h"
#include <string>

// Include after the platform's Win32 declarations. This portable consumer
// is also compiled by the no-UE self-test with normal Windows headers.
namespace QRoom {
struct Mailbox final : Wire {
    HANDLE mapping=nullptr, ready=nullptr, writable=nullptr;
    bool held=false;
    int DpWidth=1280,DpHeight=720;
    const std::uint8_t* DataFor(const Video& h)const {
        if(!page || (h.jack!=1 && h.jack!=2))return nullptr;
        const bool wide=DpWidth!=1280;
        if(page->words[60]!=(wide?U(DpWidth):0u) || page->words[61]!=(wide?U(DpHeight):0u))return nullptr;
        if(wide && h.jack==2){
            if(h.reserved[0]!=U(DpWidth) || h.reserved[1]!=U(DpHeight))return nullptr;
            return reinterpret_cast<const std::uint8_t*>(page)+sizeof(Page);
        }
        return h.reserved[0] || h.reserved[1]?nullptr:page->pixels;
    }
    Mailbox()=default;
    Mailbox(const Mailbox&)=delete;
    Mailbox& operator=(const Mailbox&)=delete;
    bool Open(const wchar_t* id) {
        const std::wstring key(id);
        if (key.size()!=32 || key.find_first_not_of(L"0123456789abcdef")!=std::wstring::npos) return false;
        const std::wstring prefix=L"Local\\QilanCast_"+key;
        mapping=::OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,0,(prefix+L"_mem").c_str());
        ready=::OpenEventW(SYNCHRONIZE,0,(prefix+L"_ready").c_str());
        writable=::OpenEventW(EVENT_MODIFY_STATE,0,(prefix+L"_write").c_str());
        if(!mapping||!ready||!writable)return false;
        page=static_cast<Page*>(::MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(Page)));
        if(!page)return false;
        if(page->words[7]!=Magic || page->words[63]!=Version) {
            ::UnmapViewOfFile(page);
            page=nullptr;
            return false;
        }
        const U w=page->words[60],h=page->words[61];
        if(w||h){
            ::UnmapViewOfFile(page);
            page=nullptr;
            if(!((w==2560 && h==1080)||(w==5120 && h==2160)))return false;
            // Ask the OS to validate the *full* mapped length. Never trust a
            // size, stride or offset supplied by a frame's mutable header.
            page=static_cast<Page*>(::MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(Page)+w*h*4u));
            if(!page)return false;
            if(page->words[7]!=Magic || page->words[63]!=Version || page->words[60]!=w || page->words[61]!=h){
                ::UnmapViewOfFile(page);
                page=nullptr;
                return false;
            }
            DpWidth=int(w);
            DpHeight=int(h);
        }
        if(Mux() && page->words[19]<=2)source=page->words[19];
        return true;
    }
    void Pulse() {
        page->words[18]=page->words[18]+1;
        page->words[33]=U(::GetTickCount64());
    }
    bool AliveNow() const {return Alive(U(::GetTickCount64()));}
    bool Acquire() {
        if(!held)held=::WaitForSingleObject(ready,0)==WAIT_OBJECT_0;
        return held;
    }
    void Release() {
        if(held) {held=false; ::SetEvent(writable);}
    }
    void Close() {
        if(page){page->words[0]=1;Release();::UnmapViewOfFile(page);}
        if(ready)::CloseHandle(ready);
        if(writable)::CloseHandle(writable);
        if(mapping)::CloseHandle(mapping);
        mapping=ready=writable=nullptr;held=false;
        static_cast<Wire&>(*this)=Wire{};DpWidth=1280;DpHeight=720;
    }
    ~Mailbox(){Close();
    }
};
}
