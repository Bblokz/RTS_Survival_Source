#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckWheelToss.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckRolls.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckPartFlightComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogWreckWheelToss, Log, All);

const FName FWreckWheelToss::WheelComponentTag = TEXT("WreckWheel");

namespace WreckWheelTossConstants
{
	// How many wheels one death throws; never every wheel, so the wreck keeps standing on some.
	constexpr int32 MinThrownWheels = 2;
	constexpr int32 MaxThrownWheels = 4;
	// Every thrown wheel leaves outward from its own side of the hull, upward, and drifts a little along the hull.
	constexpr float MinSideSpeed = 350.f;
	constexpr float MaxSideSpeed = 650.f;
	constexpr float MinUpSpeed = 450.f;
	constexpr float MaxUpSpeed = 750.f;
	constexpr float MaxAlongSpeed = 150.f;
	// The killing shot carries the wheels on with this speed along its travel direction.
	constexpr float KillShotCarrySpeed = 250.f;
	// Spin around the axle plus a small random tumble, in degrees per second.
	constexpr float MinAxleSpinDegrees = 360.f;
	constexpr float MaxAxleSpinDegrees = 900.f;
	constexpr float MinTumbleDegrees = 60.f;
	constexpr float MaxTumbleDegrees = 200.f;
	// A truck that lost wheels on one side rests this much lower there (wheel radius minus the hub stub radius).
	constexpr float HubDropCm = 30.f;
	// The full drop only when the thrown wheels sit this far off the wheel set's centre; a balanced loss barely tilts.
	constexpr float FullDropImbalanceCm = 120.f;
	constexpr float MinImbalanceCm = 25.f;
	constexpr float MaxSagDegrees = 8.f;
	constexpr float MinLeverCm = 1.f;
}

namespace WreckWheelTossHelpers
{
	FVector GetAverage(const TArray<FVector>& Points)
	{
		if (Points.IsEmpty())
		{
			return FVector::ZeroVector;
		}
		FVector Sum = FVector::ZeroVector;
		for (const FVector& Point : Points)
		{
			Sum += Point;
		}
		return Sum / Points.Num();
	}
}

void FWreckWheelToss::StartOnWreck(AActor* Wreck, const FVector& KillShotDirection)
{
	if (not IsValid(Wreck))
	{
		return;
	}
	const TArray<UStaticMeshComponent*> Wheels = FindWheelParts(*Wreck);
	if (Wheels.Num() <= WreckWheelTossConstants::MinThrownWheels)
	{
		return;
	}
	UStaticMeshComponent* Hull = Cast<UStaticMeshComponent>(Wheels[0]->GetAttachParent());
	if (not IsValid(Hull))
	{
		UE_LOG(LogWreckWheelToss, Warning, TEXT("RTS_WWT wreck=%s wheel %s is not attached to a static mesh hull"),
		       *Wreck->GetName(), *Wheels[0]->GetName());
		return;
	}
	const FTransform HullTransform = Hull->GetComponentTransform();
	TArray<FVector> AllWheelsLocal;
	for (const UStaticMeshComponent* Wheel : Wheels)
	{
		AllWheelsLocal.Add(HullTransform.InverseTransformPosition(Wheel->GetComponentLocation()));
	}
	const TArray<UStaticMeshComponent*> ThrownWheels = PickWheelsToThrow(Wheels);
	TArray<FVector> ThrownWheelsLocal;
	for (UStaticMeshComponent* Wheel : ThrownWheels)
	{
		ThrownWheelsLocal.Add(HullTransform.InverseTransformPosition(Wheel->GetComponentLocation()));
		ThrowWheel(*Wreck, *Wheel, *Hull, KillShotDirection);
	}
	if (not FRTSNetRole::GetIsConnectedClient(*Wreck) || Hull != Wreck->GetRootComponent())
	{
		SagHullTowardThrownWheels(*Hull, AllWheelsLocal, ThrownWheelsLocal);
	}
	UE_LOG(LogWreckWheelToss, Log, TEXT("RTS_WWT wreck=%s wheels=%d thrown=%d kill_shot=%s"), *Wreck->GetName(),
	       Wheels.Num(), ThrownWheels.Num(), *KillShotDirection.ToCompactString());
}

TArray<UStaticMeshComponent*> FWreckWheelToss::FindWheelParts(const AActor& Wreck)
{
	TArray<UStaticMeshComponent*> Wheels;
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(&Wreck);
	for (UStaticMeshComponent* MeshComponent : MeshComponents)
	{
		if (not IsValid(MeshComponent) || not MeshComponent->ComponentHasTag(WheelComponentTag))
		{
			continue;
		}
		// A wheel without simple collision cannot fly; it simply stays on the wreck.
		if (UWreckPartFlightComponent::GetCanSimulatePart(*MeshComponent))
		{
			Wheels.Add(MeshComponent);
		}
	}
	return Wheels;
}

TArray<UStaticMeshComponent*> FWreckWheelToss::PickWheelsToThrow(const TArray<UStaticMeshComponent*>& Wheels)
{
	using namespace WreckWheelTossConstants;
	TArray<UStaticMeshComponent*> Shuffled = Wheels;
	for (int32 Index = Shuffled.Num() - 1; Index > 0; --Index)
	{
		Shuffled.Swap(Index, WreckRolls::RandRange(0, Index));
	}
	const int32 MostThrowable = FMath::Min(MaxThrownWheels, Wheels.Num() - 1);
	const int32 ThrowCount = WreckRolls::RandRange(FMath::Min(MinThrownWheels, MostThrowable), MostThrowable);
	Shuffled.SetNum(ThrowCount);
	return Shuffled;
}

void FWreckWheelToss::ThrowWheel(AActor& Wreck, UStaticMeshComponent& Wheel, const UStaticMeshComponent& Hull,
                                 const FVector& KillShotDirection)
{
	using namespace WreckWheelTossConstants;
	UWreckPartFlightComponent* FlightComponent = UWreckPartFlightComponent::AddToWreck(&Wreck);
	if (not IsValid(FlightComponent))
	{
		return;
	}
	FWreckPartFlightSettings FlightSettings;
	// A wheel hitting the ground makes no explosion.
	FlightSettings.bPlayLandingImpact = false;
	FlightComponent->SetupPart(&Wheel, FlightSettings);

	const FVector WheelLocal = Hull.GetComponentTransform().InverseTransformPosition(Wheel.GetComponentLocation());
	const float SideSign = WheelLocal.Y >= 0.f ? 1.f : -1.f;
	const FVector Outward = Hull.GetRightVector() * SideSign;
	const FVector KillShotFlat = FVector(KillShotDirection.X, KillShotDirection.Y, 0.f).GetSafeNormal();
	const FVector LaunchVelocity = Outward * WreckRolls::FRandRange(MinSideSpeed, MaxSideSpeed)
		+ FVector::UpVector * WreckRolls::FRandRange(MinUpSpeed, MaxUpSpeed)
		+ Hull.GetForwardVector() * WreckRolls::FRandRange(-MaxAlongSpeed, MaxAlongSpeed)
		+ KillShotFlat * KillShotCarrySpeed;
	const float SpinSign = WreckRolls::Coin() ? 1.f : -1.f;
	const FVector AngularVelocityDegrees = Wheel.GetRightVector() * (SpinSign * WreckRolls::FRandRange(
			MinAxleSpinDegrees, MaxAxleSpinDegrees))
		+ WreckRolls::VRand() * WreckRolls::FRandRange(MinTumbleDegrees, MaxTumbleDegrees);
	FlightComponent->Launch(LaunchVelocity, AngularVelocityDegrees);
}

void FWreckWheelToss::SagHullTowardThrownWheels(UStaticMeshComponent& Hull, const TArray<FVector>& AllWheelsLocal,
                                                const TArray<FVector>& ThrownWheelsLocal)
{
	using namespace WreckWheelTossConstants;
	if (Hull.Mobility != EComponentMobility::Movable || ThrownWheelsLocal.IsEmpty())
	{
		return;
	}
	const FVector AllCentre = WreckWheelTossHelpers::GetAverage(AllWheelsLocal);
	const FVector ThrownCentre = WreckWheelTossHelpers::GetAverage(ThrownWheelsLocal);
	const FVector Offset(ThrownCentre.X - AllCentre.X, ThrownCentre.Y - AllCentre.Y, 0.f);
	const float Imbalance = Offset.Size();
	if (Imbalance < MinImbalanceCm)
	{
		return;
	}
	const FVector SagDirection = Offset / Imbalance;
	// The hull pivots on the wheels farthest from the thrown ones.
	float FarProjection = 0.f;
	for (const FVector& WheelLocal : AllWheelsLocal)
	{
		FarProjection = FMath::Min(FarProjection, FVector::DotProduct(WheelLocal - AllCentre, SagDirection));
	}
	const float Lever = FVector::DotProduct(ThrownCentre - AllCentre, SagDirection) - FarProjection;
	if (Lever < MinLeverCm)
	{
		return;
	}
	const float DropCm = HubDropCm * FMath::Clamp(Imbalance / FullDropImbalanceCm, 0.f, 1.f);
	const float SagDegrees = FMath::Min(FMath::RadiansToDegrees(FMath::Atan(DropCm / Lever)), MaxSagDegrees);
	const FTransform HullTransform = Hull.GetComponentTransform();
	const FVector PivotWorld = HullTransform.TransformPosition(AllCentre + SagDirection * FarProjection);
	// A positive turn about Up x SagDirection lowers the SagDirection side.
	const FVector AxisWorld = HullTransform.TransformVectorNoScale(
		FVector::CrossProduct(FVector::UpVector, SagDirection)).GetSafeNormal();
	const FQuat SagRotation(AxisWorld, FMath::DegreesToRadians(SagDegrees));
	const FVector NewLocation = PivotWorld + SagRotation.RotateVector(HullTransform.GetLocation() - PivotWorld);
	Hull.SetWorldLocationAndRotation(NewLocation, SagRotation * HullTransform.GetRotation());
}
