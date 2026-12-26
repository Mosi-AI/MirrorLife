#include "QilanTaskOptics.h"
#include "QilanLaundry.h"
#include "QilanPawn.h"
#include "QilanGT.h"

bool FQilanTaskOptics::Fed(int32 Index) const
{
    if(Index==0 && Owner.GrandTour && Owner.GrandTour->Mounted())return Owner.GrandTour->MapSupply();
    return Owner.Powered(QOptic::Feed(Index));
}
void FQilanTaskOptics::Bind(int32 Index)
{
    if(QOptic::Valid(Index))Drives[Index].Fitted=true;
}
void FQilanTaskOptics::Restore()
{
    const int32 First=Owner.GrandTour && Owner.GrandTour->Mounted()?1:0;
    for(int32 I=First;I<QOptic::Count;++I)Drives[I].Mode=I==0?QOptic::Lit:QOptic::Auto;
}
bool FQilanTaskOptics::Advance(float Seconds,bool Reset)
{
    bool Changed=false;
    for(int32 I=0;I<QOptic::Count;++I)
    {
        const auto* U=I!=0 && Owner.LaundryRoom && Owner.LaundryRoom->bReady
            ?&Owner.LaundryRoom->Pair[I-1].Unit:nullptr;
        Changed|=Drives[I].Advance(Seconds,Reset,Fed(I),U);
    }
    return Changed;
}
int32 FQilanTaskOptics::Select(const FVector& Eye,const FVector& Direction,double& Distance) const
{
    int32 Hit=INDEX_NONE;
    for(int32 I=0;I<QOptic::Count;++I)
    {
        if(!Drives[I].Fitted)continue;
        const int32 K=QOptic::Pick(I,{Eye.X,Eye.Y,Eye.Z},{Direction.X,Direction.Y,Direction.Z},Distance);
        if(K>=0)Hit=K;
    }
    return Hit;
}
bool FQilanTaskOptics::Set(int32 Index,int32 Setting)
{
    if(!QOptic::Valid(Index) || !Drives[Index].Fitted)return false;
    const bool Supply=Fed(Index);
    if(Drives[Index].Select(Index,Setting,Supply))
        Owner.NextLamps=0.f;
    Owner.NextSignal=0.f;
    return true;
}
void FQilanTaskOptics::Press(int32 Key)
{
    if(!IsKey(Key))return;
    const int32 I=Key-QOptic::FirstKey;
    Set(I,Drives[I].Next(I));
}
FString FQilanTaskOptics::Action(int32 Key) const
{
    if(!IsKey(Key))return FString();
    return Key==810?TEXT("optic_gt_toggle"):Key==811?TEXT("optic_wash_cycle"):TEXT("optic_dry_cycle");
}
bool FQilanTaskOptics::Input(const FString& Op)
{
    static constexpr const TCHAR* Prefix[]={TEXT("optic_gt_"),TEXT("optic_wash_"),TEXT("optic_dry_")};
    for(int32 I=0;I<QOptic::Count;++I)
    {
        if(!Op.StartsWith(Prefix[I],ESearchCase::CaseSensitive))continue;
        if(Op.Equals(Action(QOptic::FirstKey+I),ESearchCase::CaseSensitive))return Set(I,Drives[I].Next(I));
        const FString Tail=Op.Mid(FCString::Strlen(Prefix[I]));
        if(Tail.Equals(TEXT("on"),ESearchCase::CaseSensitive))return Set(I,QOptic::Lit);
        if(Tail.Equals(TEXT("off"),ESearchCase::CaseSensitive))return Set(I,QOptic::Dark);
        if(I!=0 && Tail.Equals(TEXT("auto"),ESearchCase::CaseSensitive))return Set(I,QOptic::Auto);
        return false;
    }
    return false;
}
FString FQilanTaskOptics::Hint(int32 Key) const
{
    if(!IsKey(Key))return FString();
    const int32 I=Key-QOptic::FirstKey;
    const TCHAR* Label=I==0?TEXT("GT reading light"):I==1?TEXT("Washer light"):TEXT("Dryer light");
    const int32 Next=Drives[I].Next(I);
    const TCHAR* Text=!Fed(I)?TEXT("Circuit off"):
        Next==QOptic::Dark?TEXT("Switch off"):Next==QOptic::Auto?TEXT("Automatic door light"):
        I==0?TEXT("Switch on"):TEXT("Keep on");
    return FString::Printf(TEXT("%s   /   %s"),Label,Text);
}
FString FQilanTaskOptics::Status() const
{
    FString Out=TEXT(",\"optics\":[");
    for(int32 I=0;I<QOptic::Count;++I)
    {
        const auto& C=Drives[I];
        const bool Supply=C.Fitted && Fed(I);
        if(I)Out+=TEXT(",");
        Out+=FString::Printf(TEXT("[%d,%d,%d,%d]"),C.Fitted?C.Mode:-1,Supply?1:0,
            Supply?FMath::RoundToInt(float(C.Level)*1000.f):0,I==0?-1:FMath::RoundToInt(float(C.Opening)*1000.f));
    }
    Out+=TEXT("]");
    return Out;
}
float FQilanTaskOptics::Level(int32 Index,float Distance) const
{
    if(!QOptic::Valid(Index) || !Fed(Index))return 0.f;
    return float(Drives[Index].Level*QOptic::Proximity(Index,Distance));
}
float FQilanTaskOptics::Emission(const FString& Name,float Day) const
{
    const int32 I=Name.StartsWith(TEXT("GTMap"))?0:Name.StartsWith(TEXT("WashCell"))?1:
        Name.StartsWith(TEXT("DryCell"))?2:INDEX_NONE;
    if(!QOptic::Valid(I) || !Fed(I) || !Drives[I].Fitted)return 0.f;
    const auto& C=Drives[I];
    if(Name.EndsWith(TEXT("Opal")))return float(C.Level)*(I==0?.86f+11.7f*Day:.92f+13.9f*Day);
    if(I==0)return float(C.Level)*(.41f+2.35f*Day);
    const int32 Mark=Name.EndsWith(TEXT("Auto"))?QOptic::Auto:QOptic::Lit;
    return C.Mode==Mark?.43f+1.92f*Day:0.f;
}
