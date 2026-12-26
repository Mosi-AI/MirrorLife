#include "QilanLamplight.h"
#include "QilanPawn.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace QLampData
{
    using FList=TArray<TSharedPtr<FJsonValue>>;
    static FVector Vec(const FList& Values,int32 I)
    {
        return FVector(Values[I]->AsNumber(),Values[I+1]->AsNumber(),Values[I+2]->AsNumber());
    }
    static bool Label(const FString& Text,int32 Limit)
    {
        if(Text.IsEmpty() || Text.Len()>Limit)return false;
        for(TCHAR C:Text)if(!(C>='a' && C<='z') && !(C>='A' && C<='Z') && !(C>='0' && C<='9'))return false;
        return true;
    }
    static bool Number(const FString& Text,int32 Max,int32& Value)
    {
        if(Text.IsEmpty()){Value=-1;return true;}
        if(Text.Len()>3)return false;
        int32 V=0;
        for(TCHAR C:Text)
        {
            if(C<'0' || C>'9')return false;
            V=10*V+int32(C-'0');
        }
        if(V>Max)return false;
        Value=V;
        return true;
    }
}

bool FQilanLamplight::Setup(const TSharedPtr<FJsonObject>& Scene)
{
    // The light array may be reordered. Authored slots are stable even when a
    // future photometric pass inserts another ceiling fixture between lamps.
    Drivers.Reset();BySurface.Reset();
    const auto& Materials=Scene->GetObjectField(TEXT("materials"));
    TSet<FString> Views,Names;
    for(const auto& V:Scene->GetArrayField(TEXT("views")))Views.Add(V->AsObject()->GetStringField(TEXT("key")));
    int32 Count=0;
    for(const auto& Value:Scene->GetArrayField(TEXT("lights")))
    {
        const auto& L=Value->AsObject();
        const TSharedPtr<FJsonObject>* Record=nullptr;
        if(!L->TryGetObjectField(TEXT("handLamp"),Record) || !Record)continue;
        const auto& R=**Record;
        const int32 Slot=R.GetIntegerField(TEXT("slot"));
        if(Slot<0 || Slot>=33)return false;
        if(!Drivers.IsValidIndex(Slot))Drivers.SetNum(Slot+1);
        FDriver& D=Drivers[Slot];
        if(!D.ID.IsEmpty())return false;
        D.ID=R.GetStringField(TEXT("id"));
        D.View=R.GetStringField(TEXT("view"));
        D.Room=L->GetStringField(TEXT("zone"));
        D.Zone=FName(*D.Room);
        D.Line=L->GetIntegerField(TEXT("circuit"));
        for(int32 I=QSupply::PRead;I<QSupply::Ports;++I)
            if(D.ID==ANSI_TO_TCHAR(QSupply::PortName[I]))D.Socket=I;
        if(D.Socket>=0 && D.Line!=QSupply::Zone[D.Socket])return false;
        D.Layer=L->GetIntegerField(TEXT("layer"));
        D.Target=D.Native=float(L->GetNumberField(TEXT("temp")));
        D.NightOnly=L->GetStringField(TEXT("mode"))==TEXT("evening");
        if(!QLampData::Label(D.ID,12) || !QLampData::Label(D.Room,26) || !QLampData::Label(D.View,32) ||
            !Views.Contains(D.View) || Names.Contains(D.ID) || D.Line<0 || D.Line>11 ||
            D.Layer<0 || D.Layer>7 || D.Native<2000.f || D.Native>4600.f)return false;
        Names.Add(D.ID);
        const auto& Surfaces=R.GetArrayField(TEXT("surfaces"));
        if(Surfaces.IsEmpty())return false;
        for(const auto& SurfaceValue:Surfaces)
        {
            const FString Key=SurfaceValue->AsString();
            const TSharedPtr<FJsonObject>* Mat=nullptr;
            if(BySurface.Contains(Key) || !Materials->TryGetObjectField(Key,Mat) || !Mat)return false;
            const auto& M=**Mat;
            if(!M.HasField(TEXT("glow")) || M.GetIntegerField(TEXT("circuit"))!=D.Line ||
               M.GetIntegerField(TEXT("lampLayer"))!=D.Layer || M.GetStringField(TEXT("lampZone"))!=D.Room ||
               M.GetStringField(TEXT("lampMode"))!=L->GetStringField(TEXT("mode")))return false;
            BySurface.Add(Key,Slot);
        }
        uint32 Actions=0;
        for(const auto& PadValue:R.GetArrayField(TEXT("pads")))
        {
            const auto& A=PadValue->AsArray();
            if(A.Num()!=12)return false;
            FPad& P=D.Pads.AddDefaulted_GetRef();
            P.Op=int32(A[0]->AsNumber());
            P.Point=100.*QLampData::Vec(A,1);
            P.Normal=QLampData::Vec(A,4).GetSafeNormal();
            P.U=QLampData::Vec(A,7).GetSafeNormal();
            P.V=FVector::CrossProduct(P.Normal,P.U);
            P.Width=100.*A[10]->AsNumber();
            P.Height=100.*A[11]->AsNumber();
            if(P.Op<0 || P.Op>2 || P.V.SizeSquared()<.999 || P.Point.ContainsNaN() ||
                P.Width<.32 || P.Height<.32 || P.Width>4.61 || P.Height>4.61)return false;
            Actions|=1u<<P.Op;
            ++Count;
        }
        if(Actions!=7u)return false;
        const QLampData::FList* Guard=nullptr;
        if(R.TryGetArrayField(TEXT("guard"),Guard))
        {
            if(!Guard || Guard->Num()!=6 || D.ID!=TEXT("ktv"))return false;
            D.Guard=QLampData::Vec(*Guard,0)*100.;
            D.Half=QLampData::Vec(*Guard,3)*50.;
        }
    }
    if(Names.Num()!=Drivers.Num())return false;
    UE_LOG(LogTemp,Display,TEXT("QILAN_LAMP drivers=%d surfaces=%d keys=%d"),Drivers.Num(),BySurface.Num(),Count);
    return true;
}

int32 FQilanLamplight::Surface(const FString& Material)const
{
    if(const int32* Slot=BySurface.Find(Material))return *Slot;
    return INDEX_NONE;
}
int32 FQilanLamplight::Fixture(const TSharedPtr<FJsonObject>& Source)const
{
    const TSharedPtr<FJsonObject>* R=nullptr;
    return Source->TryGetObjectField(TEXT("handLamp"),R) && R?(**R).GetIntegerField(TEXT("slot")):INDEX_NONE;
}
bool FQilanLamplight::Tick(float Dt,bool Snap)
{
    bool Changed=false;
    for(auto& D:Drivers)
    {
        Changed|=D.Ballast.Step(D.Dial,D.Native,Dt,Snap);
        if(D.Socket>=0)
        {
            constexpr double Rating[]={12.3,18.6,7.3,24.5};
            const double Load=HasSupply(D)?FMath::Clamp(double(D.Demand),0.,1.)*Rating[D.Socket-QSupply::PRead]:0.;
            Owner.MEP.Frame.Load(D.Socket,.31+Load);
        }
    }
    return Changed;
}
bool FQilanLamplight::HasSupply(const FDriver& D) const
{
    return Owner.Powered(D.Line)&&(D.Socket<0||Owner.MEP.Live(D.Socket));
}
void FQilanLamplight::Energize()
{
    for(auto& D:Drivers)D.Dial=QLocalLamp::FDial();
}
void FQilanLamplight::Supply(int32 Slot,float Blend,float& Demand,float& Temperature)
{
    if(!Drivers.IsValidIndex(Slot))return;
    FDriver& D=Drivers[Slot];
    // A daylight tap can explicitly call for a normally evening-only reader.
    // The existing master, branch, trim and mood still have the last word.
    if(D.NightOnly && D.Dial.Manual)Demand=Owner.Gain(D.Line,D.Layer,D.Zone,true,Blend);
    Demand=HasSupply(D)?Demand*D.Ballast.Level:0.f;
    Temperature=D.Ballast.Kelvin(Temperature);
    D.Demand=Demand;
    D.Emitting=Demand>.0001f;
    if(FMath::Abs(Temperature-D.Target)>.05f)
    {
        D.Target=Temperature;
        const FLinearColor A=FLinearColor::MakeFromColorTemperature(D.Native);
        const FLinearColor B=FLinearColor::MakeFromColorTemperature(D.Target);
        auto Scale=[](float Native,float Set){return FMath::Clamp(Set/FMath::Max(.016f,Native),.38f,3.05f);};
        // The emitter texture and painted yarn already carry their native hue.
        // Apply the spectral ratio only to emission, never the dark base colour.
        D.Spectrum=FLinearColor(Scale(A.R,B.R),Scale(A.G,B.G),Scale(A.B,B.B),1.f);
    }
}
float FQilanLamplight::Output(int32 Slot,FLinearColor& Spectrum)const
{
    if(!Drivers.IsValidIndex(Slot))return 0.f;
    const auto& D=Drivers[Slot];
    Spectrum=D.Spectrum;
    // An aperture follows the circuit even when the analytical light is
    // culled for distance. Visibility must not change the physical switch.
    return HasSupply(D)?D.Demand:0.f;
}
int32 FQilanLamplight::Select(const FVector& Eye,const FVector& Direction,double& Distance)const
{
    double Nearest=FMath::Min(Distance,280.);
    int32 Result=INDEX_NONE;
    for(int32 I=0;I<Drivers.Num();I++)for(const FPad& P:Drivers[I].Pads)
    {
        const FVector R=P.Point-Eye;
        if(R.SizeSquared()>FMath::Square(Nearest+7.))continue;
        const double Angle=FVector::DotProduct(Direction,P.Normal);
        if(Angle>=-.05)continue;
        const double T=FVector::DotProduct(R,P.Normal)/Angle;
        if(T<=1.8 || T>=Nearest)continue;
        const FVector X=T*Direction-R;
        if(FMath::Abs(FVector::DotProduct(X,P.U))>P.Width || FMath::Abs(FVector::DotProduct(X,P.V))>P.Height)continue;
        Nearest=T;
        Result=500+3*I+P.Op;
    }
    if(Result>=0)Distance=Nearest;
    return Result;
}
int32 FQilanLamplight::Decode(int32 Button)const
{
    return IsButton(Button) && Drivers.IsValidIndex((Button-500)/3)?(Button-500)/3:INDEX_NONE;
}
bool FQilanLamplight::OwnGuard(int32 Button,const FVector& P,const FVector& H)const
{
    const int32 I=Decode(Button);
    if(I<0)return false;
    const auto& D=Drivers[I];
    return D.Half.Z>0. && P.Equals(D.Guard,.02) && H.Equals(D.Half,.02);
}

FString FQilanLamplight::Action(int32 Button)const
{
    const int32 I=Decode(Button);if(I<0)return FString();
    const int32 Op=(Button-500)%3;
    return FString::Printf(TEXT("lamp_%s_%s"),*Drivers[I].ID,Op==0?TEXT("toggle"):Op==1?TEXT("level"):TEXT("tone"));
}
FString FQilanLamplight::Hint(int32 Button)const
{
    const int32 I=Decode(Button);if(I<0)return FString();
    const auto& D=Drivers[I];
    if(!HasSupply(D))return TEXT("Lamp supply off at the switchboard");
    switch((Button-500)%3)
    {
        case 0:return D.Emitting?TEXT("Tap to switch off this lamp"):TEXT("Tap to light this lamp");
        case 1:return FString::Printf(TEXT("Tap for next light level | %d%%"),D.Dial.Level);
        case 2:return FString::Printf(TEXT("Tap for light colour | %d K"),FMath::RoundToInt(D.Target));
        default:return FString();
    }
}
bool FQilanLamplight::Apply(int32 Slot,QLocalLamp::EControl Control,int32 Value)
{
    if(!Drivers.IsValidIndex(Slot))return false;
    auto& D=Drivers[Slot];
    if(!D.Dial.Apply(Control,Value,HasSupply(D),D.Emitting,D.NightOnly))return false;
    Owner.bAdjusting=true;
    Owner.NextLamps=Owner.NextSignal=0.f;
    UE_LOG(LogTemp,Display,TEXT("QILAN_LAMP %s on=%d level=%d tone=%d branch=%d"),*D.ID,
           int32(D.Dial.Enabled),D.Dial.Level,D.Dial.Tone,D.Line);
    return true;
}
bool FQilanLamplight::Press(int32 Button)
{
    const int32 I=Decode(Button);
    return I>=0 && Apply(I,static_cast<QLocalLamp::EControl>((Button-500)%3));
}
bool FQilanLamplight::Input(const FString& Operation)
{
    using QLocalLamp::EControl;
    if(!Operation.StartsWith(TEXT("lamp_"),ESearchCase::CaseSensitive) || Operation.Len()>27)return false;
    FString ID,Cmd;
    if(!Operation.Mid(5).Split(TEXT("_"),&ID,&Cmd) || ID.IsEmpty() || Cmd.IsEmpty())return false;
    const int32 I=Drivers.IndexOfByPredicate([&ID](const FDriver& D){return D.ID==ID;});
    if(I<0)return false;
    if(Cmd==TEXT("toggle"))return Apply(I,EControl::Toggle);
    if(Cmd==TEXT("on"))return Apply(I,EControl::On);
    if(Cmd==TEXT("off"))return Apply(I,EControl::Off);
    if(Cmd==TEXT("auto"))return Apply(I,EControl::Follow);
    int32 N=-1;
    if(Cmd.StartsWith(TEXT("level"),ESearchCase::CaseSensitive) && QLampData::Number(Cmd.Mid(5),100,N))return Apply(I,EControl::Level,N);
    if(Cmd.StartsWith(TEXT("tone"),ESearchCase::CaseSensitive) && QLampData::Number(Cmd.Mid(4),3,N))return Apply(I,EControl::Tone,N);
    return false;
}
FString FQilanLamplight::Status()const
{
    FString Text;
    Text.Reserve(179*Drivers.Num()+16);
    Text+=TEXT(",\"lamps\":[");
    for(int32 I=0;I<Drivers.Num();I++)
    {
        const auto& D=Drivers[I];
        if(I>0)Text.AppendChar(TEXT(','));
        Text+=FString::Printf(TEXT("{\"id\":\"%s\",\"room\":\"%s\",\"view\":\"%s\",\"on\":%d,\"lit\":%d,\"level\":%d,\"tone\":%d,\"kelvin\":%d,\"powered\":%d,\"line\":%d}"),
            *D.ID,*D.Room,*D.View,int32(D.Dial.Enabled),int32(D.Emitting && HasSupply(D)),D.Dial.Level,D.Dial.Tone,
            FMath::RoundToInt(D.Target),int32(HasSupply(D)),D.Line);
    }
    Text+=TEXT("]");
    return Text;
}
