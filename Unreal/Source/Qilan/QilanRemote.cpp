#include "QilanRemote.h"
#include "QilanPawn.h"
#include "QilanHandling.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "QilanPanelAV.inl"
#include "RobotLifeShows.inl"

namespace QAlbum
{
    constexpr int32 Count=4;
    const TCHAR* const Keys[]={TEXT("SalonRemote"),TEXT("SalonGamepad"),TEXT("SalonGamepadGuest")};
    const TCHAR* const Screens[]={TEXT("SalonImage"),TEXT("SuiteImage"),TEXT("ClubScope"),TEXT("ClubSong")};
    // Crops of the supplied artwork in ClubProgram and the two full-frame prints.
    struct FSheet { float U,V,W,H,Ratio; };
    constexpr FSheet Crops[]={
        {.0004f,.00071f,.9992f,.99858f,16.f/9.f},
        {.0004f,.00071f,.9992f,.99858f,16.f/9.f},
        {9.f/4096.f,8.f/4096.f,4078.f/4096.f,1698.f/4096.f,2.39f},
        {8.f/4096.f,1800.f/4096.f,3056.f/4096.f,1712.f/4096.f,16.f/9.f}
    };
    inline QProgramme::Op Read(const FString& Message)
    {
        const FTCHARToUTF8 Raw(*Message);
        return QProgramme::Parse(std::string_view(Raw.Get(),static_cast<size_t>(Raw.Length())));
    }
    inline FString Label(QProgramme::Op What)
    {
        return UTF8_TO_TCHAR(QProgramme::Commands[static_cast<int32>(What)]);
    }
}

void FQilanRemote::Setup(const TSharedPtr<FJsonObject>& World)
{
    if(!World || !Owner.Hands)return;
    int32 Total=0;
    for(const auto& Row:World->GetArrayField(TEXT("meshes")))
    {
        const auto& Data=Row->AsObject();
        if(!Data || !Data->HasField(TEXT("keycaps")) || !Data->HasField(TEXT("body")))continue;
        const auto& Spec=Data->GetArrayField(TEXT("body"));
        if(Spec.Num()<5)continue;
        const FString Name=Spec[0]->AsString();
        const int32 Body=Owner.Hands->Items.IndexOfByPredicate([&](const auto& V){return V.ID==Name;});
        if(Body<0)continue;
        FVector Origin=FVector::ZeroVector;
        if(Spec.Num()>5)
        {
            const auto& Shift=Spec[5]->AsArray();
            if(Shift.Num()==3)Origin=FVector(Shift[0]->AsNumber(),Shift[1]->AsNumber(),Shift[2]->AsNumber())*100.;
        }
        for(int32 Slot=0;Slot<3;++Slot)
        {
            if(Name!=QAlbum::Keys[Slot] || Pads[Slot].Body>=0)continue;
            auto& P=Pads[Slot];
            for(const auto& Value:Data->GetArrayField(TEXT("keycaps")))
            {
                const auto& A=Value->AsArray();
                if(A.Num()!=15)continue;
                const auto Point=[&](int32 I){return FVector(A[I]->AsNumber(),A[I+1]->AsNumber(),A[I+2]->AsNumber());};
                FCap K;
                K.Id=int32(A[0]->AsNumber());K.What=QAlbum::Read(A[1]->AsString());K.Actuator=int32(A[2]->AsNumber());
                K.At=Point(3)-Origin;K.U=Point(6).GetSafeNormal();K.Normal=Point(9).GetSafeNormal();
                K.A=A[12]->AsNumber();K.B=A[13]->AsNumber();K.Travel=A[14]->AsNumber();
                if(K.Id<0 || K.Id>=16 || K.Actuator<0 || K.Actuator>=16 || K.What==QProgramme::Op::None ||
                   K.A<.1 || K.B<.1 || K.Travel<.001 || K.Travel>.15 || K.Normal.IsNearlyZero() ||
                   FMath::Abs(FVector::DotProduct(K.U,K.Normal))>.001)continue;
                P.Tops.Add(K);
            }
            if(Data->HasField(TEXT("stickGuards")))
                for(const auto& Value:Data->GetArrayField(TEXT("stickGuards")))
                {
                    const auto& A=Value->AsArray();
                    if(A.Num()!=4)continue;
                    P.Guards.Emplace(A[0]->AsNumber()-Origin.X,A[1]->AsNumber()-Origin.Y,A[2]->AsNumber()-Origin.Z,A[3]->AsNumber());
                }
            if(P.Tops.Num()!=(Slot?11:14)){P.Tops.Reset();continue;}
            P.Body=Body;Total+=P.Tops.Num();
        }
    }
    for(int32 I=0;I<QAlbum::Count;++I)
    {
        for(const auto& M:Owner.Skins)
        {
            if(M.Name!=QAlbum::Screens[I] || !M.Screen || !M.Item.IsValid())continue;
            Panels[I].Surface=M.Item;
            const QAlbum::FSheet& Sheet=QAlbum::Crops[I];
            M.Item->SetVectorParameterValue(TEXT("ImageFrame"),FLinearColor(Sheet.U,Sheet.V,Sheet.W));
            M.Item->SetScalarParameterValue(TEXT("ImageHeight"),Sheet.H);
            SourceMask|=1<<I;
            break;
        }
    }
    Restore();
    BindAV();
    Shows=MakeShared<FRobotLifeShows>();
    UE_LOG(LogTemp,Display,TEXT("QILAN_REMOTE pads=%d/%d/%d controls=%d displays=%d"),Pads[0].Body,Pads[1].Body,Pads[2].Body,Total,SourceMask);
}

int32 FQilanRemote::Pad(int32 Body)const
{
    if(Body>=0)for(int32 I=0;I<3;++I)if(Pads[I].Body==Body)return I;
    return INDEX_NONE;
}
int32 FQilanRemote::Held()const
{
    return Owner.Hands?Pad(Owner.Hands->Holding):INDEX_NONE;
}
int32 FQilanRemote::Current()const
{
    const int32 I=Owner.ActiveAV();
    return I>=0 && I<QAlbum::Count && (SourceMask&(1<<I))?I:INDEX_NONE;
}
bool FQilanRemote::Visible(int32 I)const
{
    return (SourceMask&(1<<I)) && Owner.DeviceOn(I) && (I!=1 || Owner.Extension>.995f);
}
const FQilanRemote::FCap* FQilanRemote::Find(int32 Code)const
{
    if(!IsKey(Code))return nullptr;
    const int32 Key=(Code-700)%20;
    return Pads[(Code-700)/20].Tops.FindByPredicate([=](const FCap& K){return K.Id==Key;});
}
int32 FQilanRemote::Select(int32 Body,const FVector& Eye,const FVector& Aim,double& Distance)const
{
    const int32 Unit=Pad(Body);
    if(Unit<0 || !Owner.Hands || !Owner.Hands->Items.IsValidIndex(Body))return INDEX_NONE;
    const auto& Item=Owner.Hands->Items[Body];
    if(!Item.Shape.IsValid())return INDEX_NONE;
    const FTransform Pose=Item.Shape->GetComponentTransform();
    const FVector O=Pose.InverseTransformPosition(Eye),D=Pose.InverseTransformVectorNoScale(Aim);
    double Score=1.01,Depth=280.;
    int32 Found=INDEX_NONE;
    for(const FCap& K:Pads[Unit].Tops)
    {
        const double Den=FVector::DotProduct(K.Normal,D);
        if(Den>=-.25)continue;
        const double T=FVector::DotProduct(K.At-O,K.Normal)/Den;
        if(T<=1. || T>=280.)continue;
        const FVector Rel=O+D*T-K.At;
        const double Fit=FMath::Square(FVector::DotProduct(Rel,K.U)/K.A)+
                         FMath::Square(FVector::DotProduct(Rel,FVector::CrossProduct(K.Normal,K.U))/K.B);
        if(Fit>1. || Fit>=Score)continue;
        bool Blocked=false;
        for(const FVector4& Ball:Pads[Unit].Guards)
        {
            const FVector R=FVector(Ball.X,Ball.Y,Ball.Z)-O;
            const double Along=FVector::DotProduct(R,D);
            if(Along>0. && Along<T && (R-D*Along).SizeSquared()<Ball.W*Ball.W){Blocked=true;break;}
        }
        if(Blocked)continue;
        Found=700+Unit*20+K.Id;
        Score=Fit;Depth=T;
    }
    if(Found>=700)Distance=Depth;
    return Found;
}


void FQilanRemote::Restore()
{
    if(Shows)Shows->Reset();
    RestoreAV();
    Last=INDEX_NONE;Repeat=0.;Prior=QProgramme::Op::None;
    constexpr int32 Opening[]={1,2,1,3};
    for(int32 I=0;I<QAlbum::Count;++I)
    {
        Panels[I].Reel=QProgramme::Track();
        Panels[I].Reel.Load(Opening[I]);
        Panels[I].Dirty=true;
        Emit(I);
    }
    for(auto& P:Pads){P.Age=1.;P.Moving=INDEX_NONE;P.Dirty=true;P.Started=false;}
    Owner.NextSignal=0.;
}

void FQilanRemote::Emit(int32 Slot)
{
    auto& P=Panels[Slot];
    if(AVLive(Slot)){P.Dirty=false;return;}
    auto* Display=P.Surface.Get();
    if(!Display)return;
    const auto& Data=P.Reel;
    Display->SetVectorParameterValue(TEXT("AlbumReel"),FLinearColor(float(Data.Source),float(Data.Position),float(Data.Gain())));
    if(P.Dirty || (Data.Source==3 && Data.Age<=3.))
    {
        Display->SetVectorParameterValue(TEXT("ShoalGuide"),FLinearColor(float(Data.X),float(Data.Y),QAlbum::Crops[Slot].Ratio));
        Display->SetVectorParameterValue(TEXT("FeedingRing"),FLinearColor(float(Data.AimX),float(Data.AimY),float(Data.Age)));
    }
    P.Dirty=false;
}
void FQilanRemote::ReportPress(int32 Index,QProgramme::Op Request,int32 Exact)
{
    using Op=QProgramme::Op;
    if(Index<0 || Index>=3)return;
    auto& P=Pads[Index];
    const FCap* Top=Find(Exact);
    if(!Top)Top=P.Tops.FindByPredicate([=](const FCap& K){return K.What==Request;});
    if(!Top)
    {
        Op Substitute=Op::None;
        if(!Index && Request==Op::Back)Substitute=Op::Prev;
        if(!Index && Request==Op::Ahead)Substitute=Op::Next;
        if(Index && (Request==Op::Play || Request==Op::Pause))Substitute=Op::Toggle;
        if(Index && Request==Op::Cycle)Substitute=Op::Next;
        if(Substitute!=Op::None)Top=P.Tops.FindByPredicate([=](const FCap& K){return K.What==Substitute;});
    }
    P.Age=.069;P.Started=true;P.Dirty=true;
    P.Moving=Top?(700+20*Index+Top->Id):INDEX_NONE;
    if(Top)Last=P.Moving;
}
bool FQilanRemote::Send(int32 Device,QProgramme::Op Request,int32 PadIndex,int32 Exact)
{
    using Op=QProgramme::Op;
    if(Device<0 || Device>=QAlbum::Count || (SourceMask&(1<<Device))==0 || Request==Op::None)return false;
    if(PadIndex>=0 && Device==0)
    {
        // A held-button command is genuine hand activity. The existing
        // disconnect timeout remains in effect when input stops.
        if(Owner.Hands && Held()==PadIndex)Owner.Hands->LastInput=0.;
        ReportPress(PadIndex,Request,Exact);
    }
    Owner.NextSignal=0.;
    if(!Owner.AVSupply(Device))return false;
    if(Transport(Device,Request))return true;
    if(Request==Op::Power)
    {
        const bool Sent=Owner.SystemCommand(FString::Printf(TEXT("media%d"),Device));
        Panels[Device].Dirty=true;
        return Sent;
    }
    auto& P=Panels[Device];
    if(!P.Reel.Apply(Request,Owner.DeviceOn(Device)))return false;
    P.Dirty=true;
    return true;
}

bool FQilanRemote::Input(const FString& Message)
{
    if(!Message.StartsWith(TEXT("remote_"),ESearchCase::CaseSensitive) ||
       Message.Len()<10 || Message.Len()>20 || Message[8]!='_')return false;
    const TCHAR C=Message[7];
    const int32 Grasp=Held();
    int32 Unit=INDEX_NONE;
    if(C=='h'){if(Grasp<0)return false;Unit=0;}
    else if(C=='s')Unit=Current();
    else if(C>='0' && C<='3')Unit=C-'0';
    if(Unit<0)return false;
    if(ShowInput(Unit,Message.Mid(9)))return true;
    const auto Cmd=QAlbum::Read(Message.Mid(9));
    return Send(Unit,Cmd,Unit==0?Grasp:INDEX_NONE);
}
void FQilanRemote::Press(int32 Code)
{
    if(const FCap* Top=Find(Code))Send(0,Top->What,(Code-700)/20,Code);
}
FString FQilanRemote::Action(int32 Code)const
{
    const FCap* Top=Find(Code);
    return Top?TEXT("remote_0_")+QAlbum::Label(Top->What):FString();
}
FString FQilanRemote::Hint(int32 Code)const
{
    if(!Owner.AVSupply(0))return TEXT("AV supply off");
    const FCap* Top=Find(Code);
    if(!Top)
    {
        if(Held()>0 && Panels[0].Reel.Source==3 && Panels[0].Reel.Playing(Visible(0)))
            return TEXT("Arrows  Guide koi     O  Pause     , .  Programme     U  Power");
        return TEXT("U  Power     O  Play / pause     , .  Programme");
    }
    if(Top->What==QProgramme::Op::Power)return Owner.DeviceOn(0)?TEXT("Switch the TV off"):TEXT("Switch the TV on");
    if(!Owner.DeviceOn(0))return TEXT("Switch the TV on first");
    if(QProgramme::Direction(Top->What))return TEXT("Guide the koi   /   ")+QAlbum::Label(Top->What);
    switch(Top->What)
    {
        case QProgramme::Op::Toggle:return Panels[0].Reel.Run?TEXT("Pause programme"):TEXT("Play programme");
        case QProgramme::Op::Next:return TEXT("Next programme");
        case QProgramme::Op::Prev:return TEXT("Previous programme");
        case QProgramme::Op::Stop:return TEXT("Stop and show the original still");
        case QProgramme::Op::Cycle:return TEXT("Change source");
        case QProgramme::Op::Back:return TEXT("Skip back eight seconds");
        case QProgramme::Op::Ahead:return TEXT("Skip ahead eight seconds");
        case QProgramme::Op::Brighter:return TEXT("Increase picture brightness");
        case QProgramme::Op::Dimmer:return TEXT("Decrease picture brightness");
        default:return QAlbum::Label(Top->What);
    }
}

void FQilanRemote::Animate(int32 Index,double Dt)
{
    auto& P=Pads[Index];
    if(!Owner.Hands || !Owner.Hands->Items.IsValidIndex(P.Body))return;
    const auto& Item=Owner.Hands->Items[P.Body];
    if(!Item.Shape.IsValid())return;
    if(P.Started)P.Started=false;
    else P.Age=FMath::Min(1.,P.Age+Dt);
    const double Flash=QProgramme::Acknowledge(P.Age);
    const float Pilot=(Owner.DeviceOn(0) && Index!=0?.586f:0.f)+float(Flash)*3.82f;
    if(!P.Dirty && P.Age>.47 && Pilot==P.LastPilot)return;
    const FCap* Top=Find(P.Moving);
    const double Stroke=Top?Top->Travel*QProgramme::Press(P.Age):0.;
    const FVector Shift=Stroke>0.?Item.Shape->GetComponentTransform().TransformVectorNoScale(-Top->Normal*Stroke):FVector::ZeroVector;
    TArray<float> Controls={Stroke>0.?float(1+Top->Actuator):0.f,float(Shift.X),float(Shift.Y),float(Shift.Z),Pilot};
    for(const auto& Surface:Item.Coatings)
        if(Surface.IsValid())Surface->SetCustomPrimitiveDataFloatArray(5,Controls);
    P.LastPilot=Pilot;P.Dirty=false;
}
void FQilanRemote::Tick(double Dt)
{
    TickShows();
    for(int32 I=0;I<QAlbum::Count;++I)
    {
        auto& P=Panels[I];
        const bool Play=!AVLive(I) && P.Reel.Playing(Visible(I));
        P.Reel.Advance(Dt,Play);
        if(P.Dirty || Play)Emit(I);
    }
    TickAV(Dt);
    for(int32 I=0;I<3;++I)Animate(I,Dt);
}

bool FQilanRemote::Hardware(APlayerController* PC,double Dt)
{
    using Op=QProgramme::Op;
    const int32 Device=Current();
    if(Device<0 || !PC){Prior=Op::None;Repeat=0.;return false;}
    const int32 Grasp=Held();
    const auto Tap=[PC](const FKey& Key){return PC->WasInputKeyJustPressed(Key);};
    if(Tap(EKeys::O) || Tap(EKeys::Gamepad_FaceButton_Right))Send(Device,Op::Toggle,Grasp);
    if(Tap(EKeys::Gamepad_FaceButton_Bottom))Send(Device,Op::Stop,Grasp);
    if(Tap(EKeys::Comma) || Tap(EKeys::Gamepad_FaceButton_Left))Send(Device,Op::Prev,Grasp);
    if(Tap(EKeys::Period) || Tap(EKeys::Gamepad_FaceButton_Top))Send(Device,Op::Next,Grasp);
    if(Tap(EKeys::Gamepad_LeftShoulder))Send(Device,Op::Back,Grasp);
    if(Tap(EKeys::Gamepad_RightShoulder))Send(Device,Op::Ahead,Grasp);
    const bool Arrows=Grasp>0 && Device==0 && Panels[0].Reel.Source==3 && Panels[0].Reel.Playing(Visible(0));
    auto Down=[PC,Arrows](const FKey& Key,const FKey& Button){return (Arrows && PC->IsInputKeyDown(Key)) || PC->IsInputKeyDown(Button);};
    Op Key=Op::None;
    if(Down(EKeys::Left,EKeys::Gamepad_DPad_Left))Key=Op::Left;
    else if(Down(EKeys::Right,EKeys::Gamepad_DPad_Right))Key=Op::Right;
    else if(Down(EKeys::Up,EKeys::Gamepad_DPad_Up))Key=Op::Up;
    else if(Down(EKeys::Down,EKeys::Gamepad_DPad_Down))Key=Op::Down;
    Repeat=FMath::Max(0.,Repeat-Dt);
    if(Key!=Op::None && (Key!=Prior || Repeat<=0.))
    {
        Send(Device,Key,Grasp);
        Repeat=Prior==Key?.19:.32;
    }
    Prior=Key;
    return Arrows;
}
FString FQilanRemote::Status()const
{
    FString S=FString::Printf(TEXT(",\"remote\":{\"active\":%d,\"held\":%d,\"sourceMask\":%d,\"online\":%d,\"last\":%d,\"displays\":["),
                             Current(),Held(),SourceMask,int32(Owner.AVSupply(Held()>=0?0:Current())),Last);
    for(int32 I=0;I<QAlbum::Count;++I)
    {
        if(I)S+=TEXT(",");
        AppendDisplay(S,I);
    }
    return S+TEXT("]}");
}
