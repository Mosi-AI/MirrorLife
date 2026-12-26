#include "QilanPawn.h"
#include "QilanFanMotion.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

bool AQilanPawn::InstallWorkFans(UInstancedStaticMeshComponent* Instances,
    const TArray<FTransform>& Mounts, const TSharedPtr<FJsonObject>& Wheel)
{
    if (!Instances || !Wheel.IsValid() || Mounts.IsEmpty() ||
        Instances->GetInstanceCount() != Mounts.Num()) return false;

    const TArray<TSharedPtr<FJsonValue>>* Axis = nullptr;
    const TArray<TSharedPtr<FJsonValue>>* Drives = nullptr;
    double BladeCount = 0.0;
    if (!Wheel->TryGetArrayField(TEXT("axis"), Axis) || !Axis || Axis->Num() != 3 ||
        !Wheel->TryGetArrayField(TEXT("drive"), Drives) || !Drives || Drives->Num() != Mounts.Num() ||
        !Wheel->TryGetNumberField(TEXT("blades"), BladeCount) ||
        !(BladeCount == 7.0 || BladeCount == 9.0)) return false;

    FWorkRotorBank Bank;
    Bank.Instances = Instances;
    Bank.Blades = static_cast<int32>(BladeCount);
    Bank.Axis = FVector((*Axis)[0]->AsNumber(), (*Axis)[1]->AsNumber(), (*Axis)[2]->AsNumber());
    if (Bank.Axis.ContainsNaN() || !FMath::IsNearlyEqual(Bank.Axis.SizeSquared(), 1.0, 0.00001))
        return false;
    Bank.Mounts = Mounts;
    Bank.Poses = Mounts;
    Bank.Angles.Reserve(Mounts.Num());
    Bank.Speeds.Reserve(Mounts.Num());
    for (int32 Index = 0; Index < Mounts.Num(); ++Index)
    {
        const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
        if (!(*Drives)[Index]->TryGetArray(Pair) || !Pair || Pair->Num() != 2)
            return false;
        const double Angle = (*Pair)[0]->AsNumber();
        const double Rpm = (*Pair)[1]->AsNumber();
        if (!FMath::IsFinite(Angle) || !FMath::IsFinite(Rpm) ||
            FMath::Abs(Rpm) > 4200.0 || FMath::Abs(Rpm) < 1.0) return false;
        Bank.Angles.Add(Angle);
        Bank.Speeds.Add(Rpm);
        Bank.Poses[Index].SetRotation(Mounts[Index].GetRotation() * FQuat(Bank.Axis, Angle));
    }

    // Each spinning part lives wholly inside a fixed grille and case. Skip
    // moving fine shadow casters to avoid invalidating the room's VSM pages.
    Instances->SetCastShadow(false);
    Instances->SetAffectDistanceFieldLighting(false);
    Instances->SetAffectDynamicIndirectLighting(false);
    // The component is registered later in the room loader. Copy the
    // initial pose on the first nearby tick, even when already powered off.
    Bank.bDirty = true;
    WorkRotorBanks.Add(MoveTemp(Bank));
    return true;
}

void AQilanPawn::TickWorkFans(float DeltaSeconds)
{
    if (WorkRotorBanks.IsEmpty()) return;
    const auto Step = QilanFanMotion::Ramp(WorkRotorSpeed, UtilityOn(0), DeltaSeconds);
    WorkRotorSpeed = Step.Speed;
    const FVector Eye = GetActorLocation();
    for (auto& Bank : WorkRotorBanks)
    {
        UInstancedStaticMeshComponent* Instances = Bank.Instances.Get();
        if (!Instances) continue;
        const bool VisibleRange = FVector::DistSquared(Eye, Bank.Mounts[0].GetLocation()) <= 580.0 * 580.0;
        if (Step.Mean > 0.0 && Step.Seconds > 0.0)
        {
            for (int32 Index = 0; Index < Bank.Angles.Num(); ++Index)
            {
                Bank.Angles[Index] = QilanFanMotion::Present(Bank.Angles[Index], Bank.Speeds[Index],
                    Bank.Blades, Step, static_cast<double>(StreamFPS));
            }
            Bank.bDirty = true;
        }
        if (!VisibleRange || !Bank.bDirty) continue;

        // Reapply the absolute phase to the original local placement on each
        // update. The spindle axis is local, even on the reversed rear fan.
        for (int32 Index = 0; Index < Bank.Angles.Num(); ++Index)
        {
            const FQuat PhaseTurn(Bank.Axis, Bank.Angles[Index]);
            Bank.Poses[Index].SetRotation(Bank.Mounts[Index].GetRotation() * PhaseTurn);
        }
        if (Instances->BatchUpdateInstancesTransforms(0, Bank.Poses, false, true, true))
            Bank.bDirty = false;
    }
}

