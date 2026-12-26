#pragma once
// UE owns this page. Only the local helper may publish a media identifier.
// Offscreen viewers can select three fixed configurations, never a command,
// file path, host, arbitrary device ID or options for privileged operations.
#include "HAL/PlatformProcess.h"
#include "Misc/Guid.h"
#include "Misc/Base64.h"
namespace QResidence {
inline const TCHAR* Label(uint32 Id) {
    return Id==1?TEXT("pc"):Id==6?TEXT("tv"):Id==7?TEXT("all"):TEXT("off");
}
struct FLease {
    FProcHandle Worker;
#if PLATFORM_WINDOWS
    HANDLE Handle=nullptr;
#endif
    volatile uint32* State=nullptr;
    FString Python,Script,Home;
    uint32 Session=0,Pending=0,Phase=0,Fault=0,Power=0;
    double CheckIn=0.,Launched=0.,Closed=-100.,WithoutPower=0.,Stopping=0.;
    bool Available=false,Calibration=false,AudioReady=false;
    // A nonce per attempt, never a reusable session password. The client
    // supplies a raw P-256 public point and a WebCrypto signature, in order.
    FString Challenge,Chunks,Grant;
    double Issued=0.,Began=0.,Expires=0.;
    uint32 ApprovedMode=0;
    static uint32 Tick(){
#if PLATFORM_WINDOWS
        return uint32(::GetTickCount64());
#else
        return uint32(uint64(FPlatformTime::Seconds()*1000.0));
#endif
    }
    void Refresh(double Now){
        Challenge=FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
        Chunks.Reset();Issued=Now;Began=0.;
    }
    void CancelGrant(double Now){
        Grant.Reset();ApprovedMode=0;Expires=0.;Refresh(Now);
    }
    bool Fragment(int N,const FString& Part,double Now){
        if(N<0 || N>15 || Part.Len()!=16 || Challenge.Len()!=32 ||
           Issued<=0. || Now-Issued>90.)return false;
        for(TCHAR C:Part)if((C<'0'||C>'9') && (C<'a'||C>'f'))return false;
        if(N==0){Chunks.Reset();Began=Now;}
        if(Chunks.Len()!=16*N || Now-Began>6.){Chunks.Reset();return false;}
        Chunks+=Part;
        return true;
    }
    bool Consume(uint32 Profile,double Now){
        const bool Ok=Challenge.Len()==32 && Chunks.Len()==256 && Now-Began<=6. && Now-Issued<=90.;
        if(Ok){
            Grant=Challenge+Chunks;
            ApprovedMode=Profile;
            Expires=Now+12.;
        }else{
            Grant.Reset();ApprovedMode=0;Expires=0.;
        }
        Refresh(Now);
        return Ok;
    }
    void Configure(){Available=false;Calibration=false;}
    void Signal(){if(State){State[4]=1;QRoom::Barrier();}}
    void Drop(){
#if PLATFORM_WINDOWS
        if(State){::UnmapViewOfFile(const_cast<uint32*>(State));State=nullptr;}
        if(Handle){::CloseHandle(Handle);Handle=nullptr;}
#endif
        if(Worker.IsValid())FPlatformProcess::CloseProc(Worker);
    }
    ~FLease(){Signal();Drop();}
    bool Launch(uint32,double,bool){return false;}
    uint32 Poll() {
        if(!State || !Worker.IsValid())return 0;
        if(State[5]==3){QRoom::Barrier();return 3;}
        return FPlatformProcess::IsProcRunning(Worker)?State[5]:5u;
    }
    bool Valid()const{
        QRoom::Barrier();
        return State && State[0]==0x34434c52u && State[1]==FPlatformProcess::GetCurrentProcessId() &&
            State[2]==(Calibration && Session==1?8u:Session) && State[4]==0 && State[5]==2 &&
            State[8]==((Session&1u)?3u:0u) && State[9]==0 && State[10]==Session &&
            State[11]==((Session&6u)?1u:0u) && State[12]<=1u &&
            (State[13]==1280 || State[13]==2560 || State[13]==5120);
    }
    FString Key() const{
        FString Id;
        if(!State)return Id;
        QRoom::Barrier();
        auto* Bytes=reinterpret_cast<const volatile uint8*>(State);
        for(int32 I=64;I<96;++I){
            const uint8 C=Bytes[I];
            if((C<'0'||C>'9') && (C<'a'||C>'f'))return FString();
            Id.AppendChar(TCHAR(C));
        }
        return Id;
    }
};
// 24 kHz stereo mu-law, 10 ms blocks. No browser microphone or OS mix.
// A new packet always starts on a stereo boundary and is self-contained.
struct FAudio {
    uint32 Serial=0;
    TArray<uint8> Bytes;
    static uint8 Sample(float V){
        const int32 S=FMath::IsFinite(V)?FMath::RoundToInt(32767.f*FMath::Clamp(V,-1.f,1.f)):0;
        int32 X=FMath::Min(32635,FMath::Abs(S))+132;
        int32 E=7;
        for(int32 B=0x4000;E>0 && (X&B)==0;B>>=1)--E;
        return uint8(~((S<0?128:0)|(E<<4)|((X>>(E+3))&15)));
    }
    void Append(const float* In){
        if(Bytes.Num()>=480*9)Bytes.RemoveAt(0,480,EAllowShrinking::No);
        for(int32 I=0;I<QRoom::Samples;I+=4){
            Bytes.Add(Sample((In[I]+In[I+2])*.5f));
            Bytes.Add(Sample((In[I+1]+In[I+3])*.5f));
        }
    }
    void Clear(){Bytes.Reset();}
    void Transfer(FString& Out){
        if(Bytes.IsEmpty())return;
        Out+=FString::Printf(TEXT(",\"aseq\":%u,\"pcm\":\"%s\""),++Serial,*FBase64::Encode(Bytes));
        Clear();
    }
};
}
