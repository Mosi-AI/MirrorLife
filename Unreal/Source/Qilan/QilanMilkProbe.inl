#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "QilanMilkGate.h"

namespace QMilkProbe
{
    static TAutoConsoleVariable<int32> Enabled(TEXT("qilan.MilkTrace"),0,
        TEXT("ColdMilk probe. 0 off, 1 stable block, 2 also track steady pose errors."),ECVF_Default);
    static int32 Level()
    {
        static const int32 StartValue=[](){
            const FString Env=FPlatformMisc::GetEnvironmentVariable(TEXT("QILAN_MILK_TRACE"));
            if(Env==TEXT("2"))return 2;
            if(Env==TEXT("1") || FParse::Param(FCommandLine::Get(),TEXT("QilanMilkTrace")))return 1;
            return 0;
        }();
        return FMath::Max(StartValue,FMath::Clamp(Enabled.GetValueOnGameThread(),0,2));
    }
    struct FEvent
    {
        const TCHAR* Stage=TEXT("none");
        UPrimitiveComponent* Other=nullptr;
        FVector Obstacle=FVector::ZeroVector,Half=FVector::ZeroVector,Normal=FVector::ZeroVector;
        FVector From=FVector::ZeroVector,Delta=FVector::ZeroVector;
        double Pad=0.,At=1.;
        int32 Pass=0,Cell=-1,Face=-1;
        bool Box=false;
    };
    struct FProbe
    {
        bool Pre=false;
        FEvent Current,First,Last,Turn;
        void Enter(const FVector& Origin,const FVector& Shift,double Pad)
        {
            ++Current.Pass;
            Current.From=Origin;Current.Delta=Shift;Current.Pad=Pad;
        }
        void Record(const TCHAR* Stage,const QClear::Hit& H,UPrimitiveComponent* Other,
                    const QClear::OBB* Box=nullptr,int32 Cell=-1,int32 Face=-1)
        {
            FEvent Hit=Current;
            Hit.Stage=Stage;Hit.At=H.t;Hit.Normal={H.normal.x,H.normal.y,H.normal.z};
            Hit.Other=Other;Hit.Cell=Cell;Hit.Face=Face;
            if(Box){
                Hit.Box=true;
                Hit.Obstacle={Box->c.x,Box->c.y,Box->c.z};
                Hit.Half={Box->half.x,Box->half.y,Box->half.z};
            }
            Last=Hit;
            if(!First.Pass || Hit.Pass==First.Pass)First=Hit;
        }
        void Spin(const TCHAR* Stage,int32 I,int32 Total,UPrimitiveComponent* Other,
                  const QClear::OBB* Box=nullptr)
        {
            Turn.Stage=Stage;Turn.At=double(I)/Total;
            Turn.Pass=I;Turn.Other=Other;
            if(Box){
                Turn.Box=true;
                Turn.Obstacle={Box->c.x,Box->c.y,Box->c.z};
                Turn.Half={Box->half.x,Box->half.y,Box->half.z};
            }
        }
    };
    inline bool Report(UBoxComponent* Body,bool Blocked,double ErrorRad,double LimitedRad)
    {
        static FGate Gate;
        return Gate.Sample(Body,GFrameCounter,Trigger(Level(),Blocked,ErrorRad,LimitedRad),Body->GetPhysicsLinearVelocity().Size(),
                           Body->GetPhysicsAngularVelocityInDegrees().Size());
    }
}
