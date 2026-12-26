// Included once, after QilanRemote.h and QilanPawn.h in QilanRemote.cpp.
// No player, decoder, filesystem, audio, capture or external device dependencies.
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#include <atomic>
#include "Components/LocalLightComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// Linear-light sampling of the complete displayed BGRA frame. The existing
// rectangular emitter supplies the scalar photometric ceiling and direction.
#include <algorithm>
#include <cmath>

namespace RLProjection
{
    struct FOutput
    {
        float Red=0.f,Green=0.f,Blue=0.f;
        float MaxChannel()const{return std::max(Red,std::max(Green,Blue));}
        float Y()const{return .2126f*Red+.7152f*Green+.0722f*Blue;}
    };
    struct FSRGBTable
    {
        float Values[256]{};
        FSRGBTable()
        {
            for(int I=0;I<256;++I)
            {
                const float C=float(I)/255.f;
                Values[I]=C<=.04045f ? C/12.92f : std::pow((C+.055f)/1.055f,2.4f);
            }
        }
    };
    inline FOutput Sample(const unsigned char* Bytes,int Width,int Height)
    {
        if(!Bytes||Width<128||Height<64||Width>4096||Height>2160)return {};
        static const FSRGBTable LUT;
        FOutput Result;
        constexpr int Cols=128,Rows=64;
        // A fixed stratified pattern avoids beating against moving subtitles
        // and still gives hard letterboxing the correct black contribution.
        for(int J=0;J<Rows;++J)
        {
            const int Shift=2+((J*7)%13);
            for(int I=0;I<Cols;++I)
            {
                const int Y=((16*J+2+((I*7+J*3)%13))*Height)/(16*Rows);
                const unsigned char* Row=Bytes+4*Width*Y;
                const int X=((16*I+Shift)*Width)/(16*Cols);
                Result.Red+=LUT.Values[Row[4*X+2]];
                Result.Green+=LUT.Values[Row[4*X+1]];
                Result.Blue+=LUT.Values[Row[4*X]];
            }
        }
        constexpr float K=1.f/(Cols*Rows);
        return {Result.Red*K,Result.Green*K,Result.Blue*K};
    }
    inline FOutput ReturnLight(FOutput Frame,float Level)
    {
        // S-shaped gain is unnecessary here. Use one soft shoulder for all
        // three channels to preserve the cast of warm and cold material.
        const float L=std::clamp(Level,0.f,1.5f);
        const float Head=L*Frame.MaxChannel();
        const float K=L/(.365f+.778f*Head);
        const float White=.026f*Frame.Y();
        return {K*(.974f*Frame.Red+White),K*(.974f*Frame.Green+White),K*(.974f*Frame.Blue+White)};
    }
    struct FResponse
    {
        FOutput Last;
        bool Fresh=true;
        FOutput Approach(FOutput To,double Seconds)
        {
            const float Alpha=Fresh?1.f:float(-std::expm1(-std::clamp(Seconds,0.,1.)/.082));
            Fresh=false;
            Last.Red+=Alpha*(To.Red-Last.Red);
            Last.Green+=Alpha*(To.Green-Last.Green);
            Last.Blue+=Alpha*(To.Blue-Last.Blue);
            return Last;
        }
    };
}


namespace QPanelAV
{
    // UV0 directly samples Albedo. ImageFrame only describes the procedural overlay.
    // Place the native decoded rectangle within an unscaled, non-streamed texture.
    // Geometry/check.py verifies the four authored UVs stay inside the bilinear
    // footprint, including the inclined tablet. UV origin/size is in 4096ths.
    struct FLayout
    {
        int32 W,H,TW,TH,X,Y;
    };
    inline constexpr FLayout Layouts[]={
        {1920,804,1926,1936,3,3},    // 2 ClubScope      (9,8,4078,1698)
        {1536,864,2056,2062,3,905},  // 3 ClubSong       (8,1800,3056,1712)
        {768,300,2486,2462,4,2158}   // 4 ClubKtvTouch   (8,3592,1263,495)
    };
    inline bool Valid(int32 Target){return Target>=2 && Target<=4;}

    struct FTransfer
    {
        FUpdateTextureRegion2D Area;
        TArray<uint8> Bytes;
        std::atomic<bool> Free{true};
        uint64 Issued=0;
        int32 Frame=INDEX_NONE;
        RLProjection::FOutput Colour;
        explicit FTransfer(const FLayout& L):Area(L.X,L.Y,0,0,L.W,L.H){}
    };

    struct FFace
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        // Keep the genuinely bound asset across changes to the same MID. Saving
        // the original texture is sufficient: the mesh, material and all optical
        // parameters, including ScreenRest, Dimmer and ScreenPower, stay intact.
        TStrongObjectPtr<UTexture> Original;
        TStrongObjectPtr<UTexture2D> Picture;
        TSharedPtr<FTransfer,ESPMode::ThreadSafe> Jobs[2];
        TArray<uint8> Pending;
        float LastGain=-1.f;
        TWeakObjectPtr<ULocalLightComponent> Emitter;
        FLinearColor Baseline=FLinearColor::White;
        RLProjection::FResponse Diffusion;
        RLProjection::FOutput Projected;
        uint64 Queued=0,Shown=0;
        int32 PendingFrame=INDEX_NONE,MountedFrame=INDEX_NONE;
        bool Retinted=false;
        void Connect(ULocalLightComponent* Panel)
        {
            if(!Panel)return;
            Emitter=Panel;Baseline=Panel->GetLightColor();
        }
        void Return(double Dt)
        {
            auto* Panel=Emitter.Get();
            if(!Panel||!Mounted||!Active||!Shown||LastGain<0.f)return;
            const auto Light=Diffusion.Approach(RLProjection::ReturnLight(Projected,LastGain),Dt);
            const FLinearColor Tone(Baseline.R*Light.Red,Baseline.G*Light.Green,Baseline.B*Light.Blue,1.f);
            if(Panel->GetLightColor().ToFColor(true)!=Tone.ToFColor(true))
            {
                Panel->SetLightColor(Tone);Retinted=true;
            }
        }
        bool Active=false,Mounted=false;

        void Bind(UMaterialInstanceDynamic* Source)
        {
            if(!Source)return;
            UTexture* Prior=Source->K2_GetTextureParameterValue(TEXT("Albedo"));
            if(!Prior)return;
            Material=Source;
            Original.Reset(Prior);
        }
        bool Ready()const{return Material.IsValid() && Original.IsValid();}

        bool Allocate(const FLayout& L)
        {
            if(Picture.IsValid())return true;
            // One allocation on first use only. No per-frame atlas assembly,
            // Texture2D creation, copies of the payload, or UpdateResource().
            TArray64<uint8> Zero;
            Zero.SetNumZeroed(int64(L.TW)*L.TH*4);
            UTexture2D* T=UTexture2D::CreateTransient(L.TW,L.TH,PF_B8G8R8A8,NAME_None,
                TConstArrayView64<uint8>(Zero.GetData(),Zero.Num()));
            if(!T)return false;
            Picture.Reset(T);
            T->SRGB=true;
            T->NeverStream=true;
            T->Filter=TF_Bilinear;
            T->AddressX=T->AddressY=TA_Clamp;
            T->UpdateResource();
            for(auto& Job:Jobs)Job=MakeShared<FTransfer,ESPMode::ThreadSafe>(L);
            return true;
        }

        void Pump(const FLayout& L,bool Programme,float Gain)
        {
            auto* Mat=Material.Get();
            auto* Tex=Picture.Get();
            if(!Active || !Mat || !Tex)return;

            bool Completed=false;
            for(auto& Job:Jobs)
            {
                if(!Job || !Job->Free.load(std::memory_order_acquire) || Job->Bytes.IsEmpty())continue;
                // With two transfers completing in the same frame, only the
                // most recently presented picture owns the reflected light.
                if(Job->Issued>Shown)
                {
                    Projected=Job->Colour;
                    MountedFrame=Job->Frame;
                    Shown=Job->Issued;
                }
                Job->Bytes.Empty();
                Completed=true;
            }
            // Leave the old card visible until a real region has completed. A
            // paused source with only one submitted frame still reaches here.
            if(Completed && !Mounted)
            {
                Mat->SetTextureParameterValue(TEXT("Albedo"),Tex);
                Mounted=true;
            }
            if(Mounted && Programme && Gain!=LastGain)
            {
                // Theatre.ush selects the albedo card at reel zero. Its existing
                // exposure control remains effective without a procedural overlay.
                Mat->SetVectorParameterValue(TEXT("AlbumReel"),FLinearColor(0.f,0.f,Gain));
                LastGain=Gain;
            }

            if(Pending.IsEmpty() || !Tex->GetResource() ||
                !Tex->GetResource()->GetTexture2DResource() || Tex->IsCurrentlyVirtualTextured())return;
            for(auto& Job:Jobs)
            {
                // Only the game thread reads/writes Bytes as an array. A recently
                // completed transfer still holding bytes is retired next tick.
                if(!Job || !Job->Bytes.IsEmpty() || !Job->Free.load(std::memory_order_acquire))continue;
                Job->Free.store(false,std::memory_order_relaxed);
                Job->Bytes=MoveTemp(Pending);
                // The tablet and unlit screens use the same completion protocol.
                Job->Issued=Queued;
                Job->Frame=PendingFrame;
                PendingFrame=INDEX_NONE;
                if(Emitter.IsValid())
                {
                    Job->Colour=RLProjection::Sample(Job->Bytes.GetData(),L.W,L.H);
                }
                Tex->UpdateTextureRegions(0,1,&Job->Area,uint32(L.W)*4u,4u,Job->Bytes.GetData(),
                    [Keep=Job](uint8*,const FUpdateTextureRegion2D*)
                    {
                        // No UObject, owner, material or decoder reference crosses
                        // threads. A detached session gets entirely separate jobs.
                        Keep->Free.store(true,std::memory_order_release);
                    });
                return;
            }
        }

        void Restore()
        {
            if(Mounted && Ready())
            {
                auto* Mat=Material.Get();
                if(Mat->K2_GetTextureParameterValue(TEXT("Albedo"))==Picture.Get())
                    Mat->SetTextureParameterValue(TEXT("Albedo"),Original.Get());
            }
            Pending.Empty();
            for(auto& Job:Jobs)Job.Reset();
            Picture.Reset();
            if(Retinted&&Emitter.IsValid())Emitter->SetLightColor(Baseline);
            Queued=Shown=0;Retinted=false;
            PendingFrame=MountedFrame=INDEX_NONE;
            Diffusion=RLProjection::FResponse{};Projected=RLProjection::FOutput{};
            Active=Mounted=false;
            LastGain=-1.f;
        }
    };
}

struct FQilanPanelSet
{
    QPanelAV::FFace Faces[3];
};

void FQilanRemote::BindAV()
{
    if(!IsInGameThread())return;
    RestoreAV();
    PanelAV=MakeShared<FQilanPanelSet>();
    for(int32 I=2;I<=3;++I)PanelAV->Faces[I-2].Bind(Panels[I].Surface.Get());
    if(!FParse::Param(FCommandLine::Get(),TEXT("QFixedScreenFlux")))
        for(const auto& Lamp:Owner.Lamps)
        {
            if((Lamp.Device==2&&Lamp.Role==TEXT("cinema"))||(Lamp.Device==3&&Lamp.Role==TEXT("karaoke")))
                PanelAV->Faces[Lamp.Device-2].Connect(Lamp.Light.Get());
        }
    for(const auto& M:Owner.Skins)
    {
        if(M.Name!=TEXT("ClubKtvTouch") || !M.Screen || M.Device!=3 || !M.Item.IsValid())continue;
        PanelAV->Faces[2].Bind(M.Item.Get());
        break; // Never touch ClubKtvRack on slot 1 of the same mesh.
    }
}
bool FQilanRemote::AVReady(int32 Target)const
{
    return IsInGameThread() && QPanelAV::Valid(Target) && PanelAV && PanelAV->Faces[Target-2].Ready();
}
bool FQilanRemote::AVLive(int32 Target)const
{
    return AVReady(Target) && PanelAV->Faces[Target-2].Active;
}
int32 FQilanRemote::AVFrame(int32 Target)const
{
    if(!AVLive(Target))return INDEX_NONE;
    const auto& Face=PanelAV->Faces[Target-2];
    return Face.Mounted?Face.MountedFrame:INDEX_NONE;
}

bool FQilanRemote::AVSettled(int32 Target,int32 Frame)const
{
    if(Frame<0 || AVFrame(Target)!=Frame)return false;
    const auto& Face=PanelAV->Faces[Target-2];
    // A fast A -> B -> A seek must not accept old A while B is in flight.
    return Face.Shown==Face.Queued && Face.Pending.IsEmpty();
}

bool FQilanRemote::PresentAV(int32 Target,TArray<uint8>&& BGRA,int32 Frame)
{
    if(!AVReady(Target) || !Owner.DeviceOn(Target==4?3:Target))return false;
    const auto& L=QPanelAV::Layouts[Target-2];
    if(Frame<0 || BGRA.Num()!=L.W*L.H*4)return false;
    auto& Face=PanelAV->Faces[Target-2];
    if(!Face.Allocate(L))return false;
    // Keep only the latest pending frame during GPU pressure. The last complete
    // picture remains bound while both staging transfers are in flight.
    ++Face.Queued;
    Face.PendingFrame=Frame;
    Face.Pending=MoveTemp(BGRA);
    Face.Active=true;
    Face.Pump(L,Target!=4,Target==4?1.f:float(Panels[Target].Reel.Gain()));
    return true;
}
void FQilanRemote::TickAV(double Dt)
{
    if(!IsInGameThread() || !PanelAV)return;
    for(int32 I=2;I<=4;++I)
    {
        if(!AVLive(I))continue;
        PanelAV->Faces[I-2].Pump(QPanelAV::Layouts[I-2],I!=4,I==4?1.f:float(Panels[I].Reel.Gain()));
        if(I<4)PanelAV->Faces[I-2].Return(Dt);
    }
}
void FQilanRemote::RestoreAV(int32 Target)
{
    if(!IsInGameThread() || !PanelAV)return;
    for(int32 I=2;I<=4;++I)
    {
        if(Target!=INDEX_NONE && Target!=I)continue;
        auto& Face=PanelAV->Faces[I-2];
        if(!Face.Active)continue;
        Face.Restore();
        if(I==4)continue;
        Panels[I].Dirty=true;
        Emit(I);
    }
}
