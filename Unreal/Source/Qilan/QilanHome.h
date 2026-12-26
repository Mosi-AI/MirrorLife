#pragma once
#include "CoreMinimal.h"
#include "QilanServiceDrive.h"
#include "QilanAirflow.h"

class AQilanPawn;
class UBoxComponent;
class UPrimitiveComponent;
class FJsonObject;

class FQilanHome
{
    struct FPart{
        TWeakObjectPtr<UPrimitiveComponent> Mesh;
        FTransform Home;
        int32 Target=0,Kind=0;
    };
    TArray<FPart> Parts;
    TWeakObjectPtr<UPrimitiveComponent> DockPads,DockPins[2];
    TArray<TWeakObjectPtr<UBoxComponent>> Chassis;
    AQilanPawn& Owner;
    QService::Drive Drive;
    void StartPatrol();
    double NextPatrol=2.5;
    bool AutoClean=true;
    QVent::Network Airflow;
    double Humidity=43.,Temperature=24.8,Dust=6.,Elapsed=0.,AirAngle=0.,Heater=0.,Oskar=0.,AirCycle=0.;
    int32 Level=23,Focus=-1,LastDigits=-1;
    bool bUpdate=true;
    static constexpr uint32 BaseLights=0xe7;
    uint32 Active=BaseLights;
    bool Clear(double X,double Y,double Dx,double Dy)const;
    void Move();
    void Digits();
public:
    explicit FQilanHome(AQilanPawn& Pawn):Owner(Pawn){}
    void Add(UPrimitiveComponent* Object,const TSharedPtr<FJsonObject>& Data);
    void Setup();
    double CleanerSpeed()const{
        return Drive.Running && !Drive.Pause && !Drive.Sensor?Drive.Velocity:0.;
    }
    FTransform CleanerBody()const{
        const double X=Drive.X;
        // Floor tangent at the front caster and the two driving wheels.
        // Cap the ledge contribution at the radius of the relevant wheel.
        auto Roll=[](double Past,double Rise,double Radius){
            const double D=FMath::Clamp(-Past,0.,Radius);
            return FMath::Max(0.,Rise-Radius+FMath::Sqrt(FMath::Max(0.,Radius*Radius-D*D)));
        };
        const double Rib=2643.4+1.6*FMath::Clamp(FMath::FloorToDouble((X-2643.4)/1.6+.5),0.,17.);
        const double Main=FMath::Max(Roll(X-2639.26,.297,3.575),
            FMath::Max(Roll(X-2640.47,.3333,3.575),Roll(.065-FMath::Abs(X-Rib),.408,3.575)));
        const double Front=Roll(X-2651.76,.297,1.);
        const double Angle=FMath::Atan2(Front-Main+.225,12.5);
        return FTransform(FRotator(FMath::RadiansToDegrees(Angle),Drive.Angle+90.,0.),
                          FVector(X,Drive.Y,Main-.445*FMath::Cos(Angle)));
    }
    void Reset();
    void Tick(double Dt);
    void Press(int32 Id);
    void ResumePatrol();
    bool Powered(int32 Id)const;
    bool On(int32 Id)const;
    const QVent::Network& Ventilation()const{return Airflow;}
    double RoomTemperature()const{return Temperature;}
    double RoomRH()const{return Humidity;}
    bool Input(const FString& Op);
    int32 Select(const FVector& Eye,const FVector& Ray,double& Distance)const;
    float Emission(const FString& Name,float Day)const;
    FString Status()const;
    FString Hint(int32 Id)const;
};
