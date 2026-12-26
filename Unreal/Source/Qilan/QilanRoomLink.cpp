#include "QilanRoomLink.h"
#include "QilanPawn.h"
#include "QilanDesk.h"
#include "QilanHome.h"
#include "RoomGeometry.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "CollisionQueryParams.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "ProceduralMeshComponent.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "ShaderCompiler.h"
#endif
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/StrongObjectPtr.h"
#include "TextureResource.h"
#include "UnrealClient.h"
#include "InputCoreTypes.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include "RoomMailbox.h"
#include "Windows/HideWindowsPlatformTypes.h"
#else
#include "RoomWire.h"
// The optional external desktop feed uses Windows named memory. Keep
// the in-world equipment, controls and local media on every platform.
namespace QRoom {
struct Mailbox final : Wire {
    int DpWidth=1280,DpHeight=720;
    bool Open(const TCHAR*) { return false; }
    bool AliveNow()const { return false; }
    bool Acquire() { return false; }
    const std::uint8_t* DataFor(const Video&)const { return nullptr; }
    void Pulse() {}
    void Release() {}
    void Close() { static_cast<Wire&>(*this)=Wire{}; }
};
}
#endif
#include "ResidenceLease.h"
#include "Components/BoxComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogQilanRoom,Log,All);

#include "RoomDevices.inl"
#include "RoomPorts.inl"
#include "RoomSalon.inl"

namespace QRoom {
struct FUpload {
    FUpdateTextureRegion2D Region;
    TArray<uint8> Bytes;
    std::atomic<bool> Busy{false};
    FUpload(int Jack,int Dp):Region(Pad(Jack,Dp),0,0,0,PixelWidth(Jack,Dp),PixelHeight(Jack,Dp)) {
        Bytes.SetNumUninitialized(int32(Region.Width*Region.Height*4u));
    }
};

// One live material on the real static-mesh slot. The original dynamic instance
// remains owned by the room's lighting logic. Never render another scene view.
struct FSurface {
    TStrongObjectPtr<UMaterialInstanceDynamic> Original;
    TWeakObjectPtr<UMaterialInstanceDynamic> Live;
    TWeakObjectPtr<UStaticMeshComponent> Body;
    TWeakObjectPtr<UTexture2D> Screen;
    TSharedPtr<FUpload,ESPMode::ThreadSafe> Uploads[2];
    int32 Slot=INDEX_NONE;
    int Dp=Width;
    FLinearColor ReturnTint=FLinearColor::Black;
    double ReturnUpdate=0.;
    float LastPower=-1.f, LastDimmer=-1.f;
    bool Create(int Jack,UMaterialInterface* Parent,UMaterialInstanceDynamic* From,
                UStaticMeshComponent* Component,int32 Index,int DpTiming) {
        if(!Parent || !From || !Component || Slot!=Index || Live.IsValid())return false;
        Dp=DpTiming;
        const int TW=TexWidth(Jack,Dp),TH=PixelHeight(Jack,Dp);
        TArray64<uint8> Black;
        Black.SetNumZeroed(TW*TH*4);
        auto* Tex=UTexture2D::CreateTransient(TW,TH,PF_B8G8R8A8,NAME_None,
                                              TConstArrayView64<uint8>(Black.GetData(),Black.Num()));
        if(!Tex)return false;
        Tex->SRGB=true;
        Tex->NeverStream=true;
        Tex->Filter=TF_Bilinear;
        Tex->AddressX=Tex->AddressY=TA_Clamp;
        Tex->UpdateResource();
        auto* MID=UMaterialInstanceDynamic::Create(Parent,Component);
        if(!MID)return false;
        MID->SetTextureParameterValue(TEXT("Albedo"),Tex);
        if(MID->K2_GetTextureParameterValue(TEXT("Albedo"))!=Tex)return false;
        for(const FName& Key:{FName(TEXT("Finish")),FName(TEXT("Metal")),FName(TEXT("Luminance"))})
            MID->SetScalarParameterValue(Key,From->K2_GetScalarParameterValue(Key));
        MID->SetVectorParameterValue(TEXT("Pigment"),FLinearColor::White);
        MID->SetScalarParameterValue(TEXT("ScreenPower"),0.f);
        MID->SetScalarParameterValue(TEXT("Dimmer"),0.f);
        if(Original.Get()!=From)Original.Reset(From);
        Live=MID;Body=Component;Screen=Tex;Slot=Index;
        Component->SetMaterial(Index,MID);
        return true;
    }
    bool Enqueue(int Jack,const uint8* Pixels) {
        UTexture2D* Tex=Screen.Get();
        if(!Tex || !Tex->GetResource() || !Tex->GetResource()->GetTexture2DResource() ||
           Tex->IsCurrentlyVirtualTextured())return false;
        for(auto& Job:Uploads){
            if(!Job)Job=MakeShared<FUpload,ESPMode::ThreadSafe>(Jack,Dp);
            if(Job->Busy.exchange(true))continue;
            FMemory::Memcpy(Job->Bytes.GetData(),Pixels,Job->Bytes.Num());
            // Measure the active picture, excluding transport padding. The
            // light is filtered in linear space and never sends pixels back.
            const double Now=FPlatformTime::Seconds();
            if(Jack==2 && Now>=ReturnUpdate){
                FLinearColor Sum(0,0,0,0);
                const uint32 W=Job->Region.Width,H=Job->Region.Height;
                for(uint32 Y=0;Y<12;++Y)for(uint32 X=0;X<28;++X){
                    const uint32 I=((2*Y+1)*H/24*W+(2*X+1)*W/56)*4;
                    Sum+=FLinearColor::FromSRGBColor(FColor(Pixels[I+2],Pixels[I+1],Pixels[I],255));
                }
                ReturnTint=Sum*(1.f/(28*12));
                ReturnUpdate=Now+.072;
            }
            // The queued RHI work owns its CPU snapshot and region until the
            // engine callback. Neither UObjects nor the host page are captured.
            Tex->UpdateTextureRegions(0,1,&Job->Region,Job->Region.Width*4u,4,Job->Bytes.GetData(),
                [Keep=Job](uint8*,const FUpdateTextureRegion2D*){Keep->Busy.store(false);});
            return true;
        }
        return false;
    }
    bool Shine(bool Visible){
        auto* MID=Live.Get();
        if(!MID || !Original.IsValid() || !Body.IsValid())return false;
        const float P=Visible && Original->K2_GetScalarParameterValue(TEXT("ScreenPower"))>.5f ? 1.f : 0.f;
        const float D=P>0.f?Original->K2_GetScalarParameterValue(TEXT("Dimmer")):0.f;
        if(P!=LastPower){MID->SetScalarParameterValue(TEXT("ScreenPower"),P);LastPower=P;}
        if(D!=LastDimmer){MID->SetScalarParameterValue(TEXT("Dimmer"),D);LastDimmer=D;}
        return P>0.f && D>0.f;
    }
    void Restore(){
        if(auto* Mesh=Body.Get();Mesh && Original.IsValid() && Mesh->GetMaterial(Slot)==Live.Get())
            Mesh->SetMaterial(Slot,Original.Get());
        Live.Reset();Screen.Reset();LastPower=LastDimmer=-1.f;
        ReturnTint=FLinearColor::Black;ReturnUpdate=0.;
        for(auto& Job:Uploads)Job.Reset();
    }
};
inline Vec V(const FVector& In){return {In.X,In.Y,In.Z};}
inline int Field(const TSharedPtr<FJsonObject>& J,const TCHAR* Key,int Upper) {
    double D;
    if(!J || !J->TryGetNumberField(Key,D) || !FMath::IsFinite(D) || D<0. || D>Upper || D!=int(D))return -1;
    return int(D);
}
}

struct FRoomState {
    QRoom::Mailbox Link;
    QDeskSurface::FKit Gear;
    QPortSurface::FPlugs Ports;
    QSalonSurface::FDock Dock;
    QRoom::FSurface Screens[3];
    TStrongObjectPtr<UMaterialInterface> Master;
    uint32 Bound=0, Seen=0, Visible=0, Focus=0, Preferred=2;
    uint32 Rejected=0, Posted=0, Played=0;
    uint32 InitialMask=3, InitialLan=0, ProbeMask=0, ProbeTicks=0, Stalls=0;
    double WaitingSince=0.;
    TWeakObjectPtr<URectLightComponent> PanelReturn;
    FLinearColor PanelColor=FLinearColor::Black;
    float ReturnDay=-1.f;
    bool Rooms=false;
    bool Active=false, Sound=false, NativeMode=false, MustRelease=false;
#include "ResidenceKitState.inl"
    double LastInput=0.;
    ~FRoomState(){
        Lease.Signal();
        for(auto& Surface:Screens)Surface.Restore();
    }
    uint32 InputStatus()const{
        if(!Active || !Link.Mux() || Link.page->words[23]!=Link.gen)return 0u;
        return Link.page->words[39]&127u;
    }
    void ReleaseKeys(){
        Gear.Release();
        if(Focus || MustRelease)MustRelease=!Link.Post(5,Link.gen);
        Focus=0;
    }
    void Send(uint32 Op,uint32 A,uint32 B,uint32 Jack,uint32 D=0){
        if(!Active || !Jack || !(Visible&Jack) || !(Link.Actual()&Jack) || MustRelease)return;
        if(!Link.Post(Op,Link.gen,A,B,Jack,D)){
            ++Rejected;
            ReleaseKeys();
        }else{
            ++Posted;
            if(Jack==2 || (Jack==1 && !Link.source))Gear.Signal(Op,A,B,D);
            LastInput=FPlatformTime::Seconds();
        }
    }
    bool Route(uint32 Mask,uint32 Lan,uint32 Pick){
        ReleaseKeys();
        if(!Link.Route(Mask,Lan,Pick))return false;
        PCM.Clear();
        if(Link.page)Link.page->words[31]=Link.page->words[30];
        Seen&=Link.Expected(Mask);Visible&=Link.Expected(Mask);
        Preferred=Pick;
        UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK route gen=%u mask=%u lan=%u preferred=%u"),
               Link.gen,Mask,Lan,Pick);
        return true;
    }
    void Request(uint32 Mask,uint32 Lan,uint32 Pick){
        if(Mask>3 || Lan>1 || Pick>2 || (Link.Expected(Mask)&Pick)!=Pick)return;
        if(!Ports.Ready){Route(Mask,Lan,Pick);return;}
        ReleaseKeys();
        Ports.DesiredJack=Pick;
        Ports.Rack.Request(Mask|(Lan<<2));
        // A camera change selects the listening seat. The monitors are
        // already attached. Avoid asking Windows to renegotiate a layout.
        const uint32 Physical=Dock.Ready?Dock.Rack.PC(Mask):Mask;
        if(Physical==Link.mask && Lan==Link.lan && !Ports.Rack.Busy()){
            const uint32 ActiveView=Link.Expected(Physical);
            Link.preferred=Preferred=(ActiveView&Pick)==Pick?Pick:(ActiveView&2)?2:ActiveView;
        }
    }
    void Contacts(){
        if(!Active || !Ports.Ready)return;
        if(Dock.Ready && (Lease.Session&6)){
            const uint32 Wants=Dock.Rack.Outputs();
            for(int Action=1;Action<=3;++Action){
                const uint32 Which=1u<<(Action-1);
                if(!((Wants^Dock.PreviousOutputs)&Which))continue;
                if(!Control(Action,(Wants&Which)?1:0))break;
                Dock.PreviousOutputs^=Which;
            }
        }
        const uint32 Physical=Ports.Rack.Contacts();
        const uint32 Bits=Dock.Ready?Dock.Rack.PC(Physical):Physical,Mask=(Lease.Session&1)?Bits&3u:0u,Lan=0;
        if(Mask==Link.mask && Lan==Link.lan)return;
        const uint32 View=Link.Expected(Mask),Want=Ports.DesiredJack;
        const uint32 Pick=(View&Want)==Want?Want:(View&2)?2:View;
        // A full queue leaves the mechanical state intact. Retry next tick.
        Route(Mask,Lan,Pick);
    }
    bool Control(int Action,int Value){
        if(Action<0 || Value<0 || !Link.Mux())return false;
        if(Action==0 && ((Value==0 && !(Lease.Session&1)) || (Value!=0 && !(Lease.Session&6))))return false;
        if(Action==4 && (!(Lease.Session&6) || !Link.source || !(Lease.Power&2)))return false;
        if(Action==4 && Link.source==2 && (!(Lease.Power&4) || !(Dock.Rack.Outputs()&4)))return false;
        ReleaseKeys();
        const uint32 Old=Link.source;
        if(!Link.Control(Action,Value))return false;
        PCM.Clear();
        if(Link.page)Link.page->words[31]=Link.page->words[30];
        Preferred=Link.preferred;
        if(Old!=Link.source || (Action==3 && Link.source==2)){
            Seen&=2;Visible&=2;
        }
        UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK control gen=%u source=%u"),
               Link.gen,Link.source);
        return true;
    }
    void Frame(double Now){
        if(!Link.Acquire())return;
        const auto H=Link.page->header;
        const auto* Pixels=Link.DataFor(H);
        if(Pixels && Link.Accepts(H) && (Bound&H.jack)){
            // If both render-thread staging buffers are busy, retain ownership
            // until the next tick. The producer still replaces pending frames.
            if(!Screens[H.jack].Enqueue(int(H.jack),Pixels)){
                if(WaitingSince<=0.)WaitingSince=Now;
                if(Now-WaitingSince<.15)return;
                // A dead texture must not starve the other connector indefinitely.
                if(!Stalls++)UE_LOG(LogQilanRoom,Warning,TEXT("ROOMLINK upload stalled jack=%u"),H.jack);
                WaitingSince=0.;
                Link.Release();
                return;
            }
            if(!(Seen&H.jack))
                UE_LOG(LogQilanRoom,Display,TEXT("ROOMLINK upload-queued jack=%u gen=%u serial=%u"),
                       H.jack,H.gen,H.serial);
            Link.sequences[H.jack]=H.serial;
            Seen|=H.jack;
        }else ++Rejected;
        WaitingSince=0.;
        Link.Release();
    }
#include "ResidenceState.inl"
};

FQilanRoomLink::FQilanRoomLink(AQilanPawn& In):Owner(In),Data(MakeUnique<FRoomState>()){}
FQilanRoomLink::~FQilanRoomLink(){if(Data)Data->ReleaseKeys();}

#include "ResidenceLink.inl"
bool FQilanRoomLink::Ray(double X,double Y,int& Jack,int& PX,int& PY)const{
    if(Data->Rooms){
        if(!Owner.Stations.IsValidIndex(Owner.Station))return false;
        // All equipment views consume only physical inspection commands.
        if(!CameraAllowed(Owner.Stations[Owner.Station].Name))return false;
    }
    if(!Owner.Lens || !Owner.GetWorld() || !Data->Visible || X<0. || Y<0. || X>1. || Y>1.)return false;
    auto* Client=Owner.GetWorld()->GetGameViewport();
    const auto Size=Client && Client->Viewport?Client->Viewport->GetSizeXY():FIntPoint(0,0);
    if(Size.X<=0 || Size.Y<=0)return false;
    const double F=FMath::Tan(FMath::DegreesToRadians(.5*Owner.Lens->FieldOfView));
    // Use the local player's real projection when available, including any
    // aspect constraint. A newly spawned viewport can lack projection data.
    FVector PlaneOrigin,Dir;
    const auto* PC=Cast<APlayerController>(Owner.GetController());
    if(!PC || !PC->DeprojectScreenPositionToWorld(float(X*Size.X),float(Y*Size.Y),PlaneOrigin,Dir)
       || Dir.ContainsNaN() || Dir.IsNearlyZero()) {
        Dir=Owner.Lens->GetComponentQuat().RotateVector(
            FVector(1.,(2.*X-1.)*F,(1.-2.*Y)*F*double(Size.Y)/Size.X).GetSafeNormal());
    }else Dir.Normalize();
    const FVector Eye=Owner.Lens->GetComponentLocation();
    const auto E=QRoom::V(Eye),R=QRoom::V(Dir);
    const auto Hit=QRoom::Pick(E,R,Data->Visible,Data->Link.DpWidth);
    if(!Hit.jack)return false;
    const auto Stops=[&](const auto& Box,double Margin){
        return QRoom::Blocks(E,R,Hit.cm-Margin,QRoom::V(Box.Center),QRoom::V(Box.Half),Box.C,Box.S);
    };
    int32 Index=-1;
    for(const auto& B:Owner.Solids){
        ++Index;
        if(!Owner.WalkOnly.Contains(Index) && Stops(B,6.4))return false;
    }
    for(const auto& B:Owner.BathSupports)if(Stops(B,.15))return false;
    for(const auto& B:Owner.HandSupports){
        if(!Stops(B,.15))continue;
        if(Hit.jack==2 && Owner.StudyDesk && Owner.StudyDesk->OwnGuard(QDrawing::Time,B.Center,B.Half))continue;
        return false;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RoomLink),false,&Owner);
    if(auto* Screen=Data->Screens[Hit.jack].Body.Get())Query.AddIgnoredComponent(Screen);
    if(Owner.GetWorld()->LineTraceTestByChannel(Eye,Eye+Dir*(Hit.cm-.15),ECC_Visibility,Query))return false;
    Jack=Hit.jack;PX=Hit.x;PY=Hit.y;
    return true;
}

void FQilanRoomLink::Pointer(double X,double Y,int Action){
    auto& D=*Data;
    int Jack=0,PX=0,PY=0;
    if(Action<0 || Action==7 || Action>13)return;
    if(!Ray(X,Y,Jack,PX,PY)){
        if(Action!=0)D.ReleaseKeys();
        return;
    }
    if(Action>=8){
        const uint32 Capability=1u<<((Action-8)/2);
        if((Jack==1 && D.Link.source) || D.Focus!=uint32(Jack) || !(D.InputStatus()&Capability)){
            D.ReleaseKeys();return;
        }
    }
    if(Action==1 || Action==3 || Action==7){
        if(D.Focus!=uint32(Jack))D.ReleaseKeys();
        if(!D.MustRelease)D.Focus=Jack;
    }
    if(D.Focus!=uint32(Jack)){
        if(Action==2 || Action==4)D.ReleaseKeys();
        return;
    }
    D.Send(Action==7?2:4,PX,PY,Jack,Action==7?0:Action);
}

bool FQilanRoomLink::Native(APlayerController* PC){
    if(!PC || Owner.bStreaming)return false;
    auto* Client=Owner.GetWorld()->GetGameViewport();
    if(!Client || !Client->Viewport || !Client->Viewport->HasFocus()){
        Blur();return false;
    }
    auto& D=*Data;
    if(PC->WasInputKeyJustPressed(EKeys::F10) && Here()){
        if(D.NativeMode || D.Lease.Session){Blur();Select(0);}
        else{
            const auto& Name=Owner.Stations[Owner.Station].Name;
            const bool Lounge=Name==TEXT("Stereogram") || Name==TEXT("SofaEast") || Name.StartsWith(TEXT("Salon"));
            Select(PC->IsInputKeyDown(EKeys::LeftShift)?7:Lounge?6:1);
            if(!D.Lease.Pending && !D.Lease.Session)return true;
            D.SavedCursor=PC->bShowMouseCursor;
            PC->bShowMouseCursor=true;D.NativeMode=true;
        }
        return true;
    }
    if(!D.NativeMode)return false;
    if(PC->WasInputKeyJustPressed(EKeys::Escape) || D.Lease.Phase==3 || !Here()){
        Blur();Select(0);return true;
    }
    if(!D.Active)return true;
    if(D.Link.Mux()){
        if(PC->WasInputKeyJustPressed(EKeys::F1)){D.Control(0,1);return true;}
        if(PC->WasInputKeyJustPressed(EKeys::F2)){D.Control(0,2);return true;}
        if(PC->WasInputKeyJustPressed(EKeys::F3)){D.Control(0,0);return true;}
        if(PC->WasInputKeyJustPressed(EKeys::F4)){D.Control(4,0);return true;}
        if(PC->WasInputKeyJustPressed(EKeys::F5)){D.Control(4,1);return true;}
        if(PC->WasInputKeyJustPressed(EKeys::F6)){D.Control(4,2);return true;}
        if(PC->WasInputKeyJustPressed(EKeys::F7)){D.Control(4,3);return true;}
    }
    const uint32 Toggle=PC->WasInputKeyJustPressed(EKeys::F8)?1u:
                        PC->WasInputKeyJustPressed(EKeys::F9)?2u:0u;
    if(Toggle){
        const uint32 Mask=D.Link.mask^Toggle;
        D.Request(Mask,D.Link.lan,(Mask&2)?2:D.Link.Expected(Mask));
        return true;
    }
    const auto Size=Client->Viewport->GetSizeXY();
    float X=0.f,Y=0.f;
    if(Size.X<1 || Size.Y<1 || !PC->GetMousePosition(X,Y)){
        if(D.Focus)D.ReleaseKeys();
        return true;
    }
    const double U=X/Size.X,V=Y/Size.Y;
    if(PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))Pointer(U,V,1);
    if(PC->WasInputKeyJustReleased(EKeys::LeftMouseButton))Pointer(U,V,2);
    if(PC->WasInputKeyJustPressed(EKeys::RightMouseButton))Pointer(U,V,3);
    if(PC->WasInputKeyJustReleased(EKeys::RightMouseButton))Pointer(U,V,4);
    if(D.Focus && (D.Focus==2 || D.Link.source==0)){
        const uint32 Cap=D.InputStatus();
        auto Aux=[&](const FKey& Key,int Code,uint32 Bit){
            if(!(Cap&Bit))return;
            if(PC->WasInputKeyJustPressed(Key))Pointer(U,V,Code);
            if(PC->WasInputKeyJustReleased(Key))Pointer(U,V,Code+1);
        };
        Aux(EKeys::MiddleMouseButton,8,1);
        Aux(EKeys::ThumbMouseButton,10,2);
        Aux(EKeys::ThumbMouseButton2,12,4);
    }
    if(!D.Focus)return true;
    if(PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))Pointer(U,V,5);
    if(PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))Pointer(U,V,6);
    if(PC->GetInputAnalogKeyState(EKeys::MouseX)!=0.f || PC->GetInputAnalogKeyState(EKeys::MouseY)!=0.f)
        Pointer(U,V,0);
    struct FBinding{FKey Key;int Code;};
    static const FBinding Known[]={
        {EKeys::BackSpace,8},{EKeys::Tab,9},{EKeys::Enter,13},{EKeys::SpaceBar,32},
        {EKeys::Pause,19},{EKeys::CapsLock,20},{EKeys::NumLock,144},{EKeys::ScrollLock,145},
        {EKeys::NumPadZero,96},{EKeys::NumPadOne,97},{EKeys::NumPadTwo,98},
        {EKeys::NumPadThree,99},{EKeys::NumPadFour,100},{EKeys::NumPadFive,101},
        {EKeys::NumPadSix,102},{EKeys::NumPadSeven,103},{EKeys::NumPadEight,104},
        {EKeys::NumPadNine,105},{EKeys::Multiply,106},{EKeys::Add,107},
        {EKeys::Subtract,109},{EKeys::Decimal,110},{EKeys::Divide,111},
        {EKeys::PageUp,33},{EKeys::PageDown,34},{EKeys::End,35},{EKeys::Home,36},
        {EKeys::Left,37},{EKeys::Up,38},{EKeys::Right,39},{EKeys::Down,40},
        {EKeys::Insert,45},{EKeys::Delete,46},{EKeys::LeftShift,160},{EKeys::RightShift,161},
        {EKeys::LeftControl,162},{EKeys::RightControl,163},{EKeys::LeftAlt,164},{EKeys::RightAlt,165},
        {EKeys::Semicolon,186},{EKeys::Equals,187},{EKeys::Comma,188},{EKeys::Hyphen,189},
        {EKeys::Period,190},{EKeys::Slash,191},{EKeys::Tilde,192},{EKeys::LeftBracket,219},
        {EKeys::Backslash,220},{EKeys::RightBracket,221},{EKeys::Apostrophe,222}};
    static const FKey Letters[]={EKeys::A,EKeys::B,EKeys::C,EKeys::D,EKeys::E,EKeys::F,EKeys::G,
        EKeys::H,EKeys::I,EKeys::J,EKeys::K,EKeys::L,EKeys::M,EKeys::N,EKeys::O,EKeys::P,EKeys::Q,
        EKeys::R,EKeys::S,EKeys::T,EKeys::U,EKeys::V,EKeys::W,EKeys::X,EKeys::Y,EKeys::Z};
    static const FKey Digits[]={EKeys::Zero,EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,
        EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    const auto Poll=[this,PC](const FKey& Key,int Code) {
        if(PC->WasInputKeyJustPressed(Key))Keyboard(Code,1);
        if(PC->WasInputKeyJustReleased(Key))Keyboard(Code,2);
    };
    for(const auto& K:Known)Poll(K.Key,K.Code);
    for(int I=0;I<26;++I)Poll(Letters[I],65+I);
    for(int I=0;I<10;++I)Poll(Digits[I],48+I);
    return true;
}

void FQilanRoomLink::Keyboard(int Key,int Action,int Detail){
    if(Key<=0 || Key>254 || Action<1 || Action>2 || !Data->Focus)return;
    if(Detail<0 || Detail>31 || ((Detail&1) && Key!=13))return;
    if(Detail>1 && (Detail<16 || Action!=1 || Key==20 || Key==144 || Key==145))return;
    Data->Send(3,Key,Action,Data->Focus,Detail);
}

void FQilanRoomLink::Browser(const TSharedPtr<FJsonObject>& J){
    FString Key;
    if(!J || !J->TryGetStringField(TEXT("key"),Key))return;
    auto& D=*Data;
    if(Key==TEXT("blur")){Blur();return;}
    if(Key==TEXT("proof")){
        if(!Owner.bStreaming || Owner.SoleViewer.IsEmpty() || !Here() || D.Lease.Session || D.Lease.Pending || D.Lease.Phase==4)return;
        FString Piece;
        if(J->TryGetStringField(TEXT("value"),Piece))
            D.Lease.Fragment(QRoom::Field(J,TEXT("index"),15),Piece,FPlatformTime::Seconds());
        return;
    }
    if(Key==TEXT("session")){
        FString Name;
        if(!J->TryGetStringField(TEXT("profile"),Name))return;
        if(Name==TEXT("off")){Blur();Select(0);}
        else if(Name==TEXT("pc"))Select(1);
        else if(Name==TEXT("tv"))Select(6);
        else if(Name==TEXT("all"))Select(7);
        return;
    }
    if(!Here())return;
    if(Key==TEXT("ping")){
        D.Lease.CheckIn=FPlatformTime::Seconds();
        if(D.Focus)D.LastInput=D.Lease.CheckIn;
        return;
    }
    if(Key==TEXT("power")){
        FString Target;
        const int On=QRoom::Field(J,TEXT("on"),1);
        if(On<0 || !J->TryGetStringField(TEXT("target"),Target))return;
        if(Target==TEXT("pc") && Owner.UtilityOn(0)!=(On!=0))Owner.SystemCommand(TEXT("unit0"));
        if(Target==TEXT("tv") && Owner.DeviceOn(0)!=(On!=0))Owner.SystemCommand(TEXT("media0"));
        if(!On)Blur();
        Owner.NextSignal=0.f;
        return;
    }
    if(Key==TEXT("salon") || Key==TEXT("door")){
        if(!D.Rooms || !D.Dock.Ready || !D.Dock.Installed || D.Focus ||
           !Owner.Stations.IsValidIndex(Owner.Station))return;
        const FString& View=Owner.Stations[Owner.Station].Name;
        const int On=QRoom::Field(J,TEXT("on"),1);
        if(On<0 || !D.Dock.Cabinet(View))return;
        if(Key==TEXT("door"))D.Dock.Rack.Cover(On!=0);
        else{
            const int Bit=QRoom::Field(J,TEXT("bit"),32);
            if(Bit>0 && D.Dock.VisiblePort(View,uint32(Bit)))
                D.Dock.Rack.Command(uint32(Bit),On!=0,D.Dock.Installed,true);
        }
        Owner.NextSignal=0.f;
        return;
    }
    if(Key==TEXT("try") || Key==TEXT("illum")){
        if(!D.Rooms || D.Focus || !Owner.Stations.IsValidIndex(Owner.Station))return;
        const FString& View=Owner.Stations[Owner.Station].Name;
        if(View!=TEXT("StudioKeys") && View!=TEXT("StudioPad") && View!=TEXT("StudioMouse") &&
           View!=TEXT("StudioBoard") && View!=TEXT("StudioTop") && View!=TEXT("StudioThumb") &&
           View!=TEXT("StudioShoulder") && View!=TEXT("StudioWheel"))return;
        if(Key==TEXT("illum")){
            const int Mode=QRoom::Field(J,TEXT("mode"),4);
            if(Mode>=0 && D.Gear.Moving.Num()==133){
                D.Gear.Tone=Mode;
                Owner.NextSignal=0.f;
            }
            return;
        }
        const int X=QRoom::Field(J,TEXT("x"),65535),Y=QRoom::Field(J,TEXT("y"),65535);
        if(X>=0 && Y>=0 && D.Gear.TryPress(Owner.Lens,X/65535.,Y/65535.,View==TEXT("StudioWheel")))Owner.NextSignal=0.f;
        return;
    }
    if(Key==TEXT("route")){
        const int M=QRoom::Field(J,TEXT("mask"),3),L=QRoom::Field(J,TEXT("lan"),1),P=QRoom::Field(J,TEXT("jack"),2);
        if(!D.Ports.Ready || L!=0 || M<0 || P<0 || (D.Active && !(D.Lease.Session&1)))return;
        if(D.Active)D.Request(uint32(M),0,uint32(P));
        else if(!D.Focus){D.Ports.Rack.Request(uint32(M));D.Ports.DesiredJack=uint32(P);}
    }else if(!D.Active)return;
    else if(Key==TEXT("source")){
        FString V;
        if(J->TryGetStringField(TEXT("value"),V))
            D.Control(0,V==TEXT("pc")?0:V==TEXT("tv")?1:V==TEXT("box")?2:-1);
    }else if(Key==TEXT("remote")){
        FString V;
        if(J->TryGetStringField(TEXT("value"),V))
            D.Control(4,V==TEXT("home")?0:V==TEXT("settings")?1:V==TEXT("channel")?2:V==TEXT("wake")?3:-1);
    }else if(Key==TEXT("audio")){
        const int On=QRoom::Field(J,TEXT("on"),1);
        if(On>=0)D.Sound=On==1 && D.Visible && D.Lease.AudioReady;
        if(!D.Sound)D.PCM.Clear();
    }else if(Key==TEXT("pointer")){
        const int X=QRoom::Field(J,TEXT("x"),65535),Y=QRoom::Field(J,TEXT("y"),65535);
        if(X>=0 && Y>=0)Pointer(X/65535.,Y/65535.,QRoom::Field(J,TEXT("action"),13));
    }else if(Key==TEXT("keyboard")){
        const int Detail=J->HasField(TEXT("d"))?QRoom::Field(J,TEXT("d"),31):0;
        Keyboard(QRoom::Field(J,TEXT("vk"),254),QRoom::Field(J,TEXT("action"),2),Detail);
    }
}

FString FQilanRoomLink::Report()const{
    const auto& D=*Data;
    static const uint32 Empty[64]={};
    const volatile uint32* S=D.Link.page?D.Link.page->words:Empty;
    const uint32 Profile=D.Lease.Pending?D.Lease.Pending:D.Lease.Session;
    FString Out=FString::Printf(TEXT(",\"room\":{\"gen\":%u,\"mask\":%u,\"actual\":%u,\"visible\":%u,\"lan\":%u,\"focus\":%u,\"preferred\":%u,\"bound\":%u,\"alive\":%d,\"sound\":%d,\"audioBlocks\":%u,\"hdmi\":%u,\"dp\":%u,\"sent\":%u,\"rejected\":%u"),
        D.Link.gen,D.Active?D.Link.mask:(D.Ports.Rack.Contacts()&3u),D.Link.Actual(),D.Visible,uint32(S[1]),D.Focus,D.Preferred,D.Bound,
        int(D.Active),int(D.Sound),D.Played,D.Link.sequences[1],D.Link.sequences[2],D.Posted,D.Rejected);
    Out+=FString::Printf(TEXT(",\"dpWidth\":%d,\"dpHeight\":%d"),D.Link.DpWidth,D.Link.DpHeight);
    Out+=FString::Printf(TEXT(",\"inputParts\":%d,\"deskActions\":%u"),D.Gear.Moving.Num(),D.Gear.Presses);
    const uint32 Input=D.InputStatus();
    Out+=FString::Printf(TEXT(",\"mouseCaps\":%u,\"lockLeds\":%d"),Input&7u,
        (Input&8u)?int((Input>>4)&7u):-1);
    if(D.Rooms)
        Out+=FString::Printf(TEXT(",\"tryParts\":1,\"tryCount\":%u,\"tryId\":%u,\"tryBrightness\":%d,\"tryTone\":%d"),D.Gear.Trial,D.Gear.Tested,D.Gear.Brightness,D.Gear.Tone);
    if(D.Rooms && D.Ports.Ready && Owner.Stations.IsValidIndex(Owner.Station)){
        Out+=D.Ports.Status(Owner.Lens,Owner.Stations[Owner.Station].Name);
        Out+=D.Dock.Status(Owner.Lens,Owner.Stations[Owner.Station].Name);
    }
    Out+=FString::Printf(TEXT(",\"installed\":%u,\"power\":%u,\"session\":%u,\"profile\":\"%s\",\"available\":%d,\"audioReady\":%d,\"phase\":%u,\"fault\":%u"),
       D.Rooms?7u:0u,D.Lease.Power,Profile,QResidence::Label(Profile),int(D.Lease.Available),int(D.Lease.AudioReady),D.Lease.Phase,D.Lease.Fault);
    Out+=FString::Printf(TEXT(",\"challenge\":\"%s\""),
        Owner.bStreaming && !Owner.SoleViewer.IsEmpty() && Here()?*D.Lease.Challenge:TEXT(""));
    if(D.Sound && D.Active)Data->PCM.Transfer(Out);
    const bool Mux=D.Link.Mux();
    const TCHAR* Source=Mux && S[19]==2?TEXT("box"):Mux && S[19]==1?TEXT("tv"):TEXT("pc");
    Out+=FString::Printf(TEXT(",\"stalls\":%u,\"mux\":%d,\"source\":\"%s\",\"pcMask\":%u,\"tvLan\":%u,\"boxLan\":%u,\"boxHdmi\":%u,\"online\":%u,\"carrier\":%u,\"reachable\":%u,\"pending\":%u}"),
        D.Stalls,int(Mux),Source,unsigned(Mux?S[20]:S[10]),unsigned(S[21]),unsigned(S[22]),
        unsigned(S[24]),unsigned(S[25]),unsigned(S[26]),unsigned(S[27]),unsigned(S[37]));
    return Out;
}
