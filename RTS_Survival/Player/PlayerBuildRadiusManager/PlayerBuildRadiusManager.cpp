// PlayerBuildRadiusManager.cpp

#include "PlayerBuildRadiusManager.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"

#include "BuildRadiusPlacementRules/BuildRadiusPlacementRules.h"

#include "DrawDebugHelpers.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/BuildRadiusComp/BuildRadiusComp.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PlayerBuildRadiusManagerPrivate
{
	// Catches radii enabled, disabled, resized or destroyed while the player is placing a building.
	constexpr float ZoneRefreshIntervalSeconds = 0.25f;
	// Smaller moves than this do not redraw the zone.
	constexpr float CircleChangeToleranceCm = 1.f;
	constexpr float DebugDrawSeconds = 5.f;
	constexpr int32 DebugCircleSegments = 64;
	constexpr float DebugLineThickness = 8.f;
}

UPlayerBuildRadiusManager::UPlayerBuildRadiusManager()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPlayerBuildRadiusManager::BeginPlay()
{
	Super::BeginPlay();
}

void UPlayerBuildRadiusManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopZoneRefreshTimer();
	if (IsValid(M_ZoneDecal))
	{
		M_ZoneDecal->Destroy();
	}
	M_ZoneDecal = nullptr;
	Super::EndPlay(EndPlayReason);
}

void UPlayerBuildRadiusManager::EnsureRadiiAreValid()
{
	TArray<UBuildRadiusComp*> ValidRadii;
	for (UBuildRadiusComp* RadiusComp : M_BuildRadii)
	{
		if (IsValid(RadiusComp) && IsValid(RadiusComp->GetOwner()))
		{
			ValidRadii.Add(RadiusComp);
			continue;
		}
		const AActor* Owner = IsValid(RadiusComp) ? RadiusComp->GetOwner() : nullptr;
		const FString OwnerName = IsValid(Owner) ? Owner->GetName() : TEXT("INVALID");
		RTSFunctionLibrary::ReportError(
			"A BuildRadiusComponent is invalid in UPlayerBuildRadiusManager::EnsureRadiiAreValid,"
			"\n failed to deregister component?"
			"\n see UPlayerBuildRadiusManager::UnregisterBuildRadiusComponent"
			"\n Owner: " + OwnerName);
	}
	M_BuildRadii = ValidRadii;
}

void UPlayerBuildRadiusManager::ShowBuildRadius(const bool bShow, const EBuildRadiusZoneStyle ZoneStyle)
{
	EnsureRadiiAreValid();
	bM_IsZoneShown = bShow;
	M_ZoneStyle = ZoneStyle;
	if (not bShow)
	{
		StopZoneRefreshTimer();
		M_ShownZoneCircles.Reset();
		if (IsValid(M_ZoneDecal))
		{
			M_ZoneDecal->HideZone();
		}
		return;
	}
	// Push even when nothing changed: the decal may have been hidden since the last push.
	M_ShownZoneCircles.Reset();
	RefreshZone();
	StartZoneRefreshTimer();
}

TArray<UBuildRadiusComp*> UPlayerBuildRadiusManager::GetBuildRadiiForConstruction()
{
	EnsureRadiiAreValid();
	return GetEnabledRadii();
}

void UPlayerBuildRadiusManager::RegisterBuildRadiusComponent(UBuildRadiusComp* RadiusComp)
{
	if (not IsValid(RadiusComp) || M_BuildRadii.Contains(RadiusComp))
	{
		return;
	}
	M_BuildRadii.Add(RadiusComp);
	if (bM_IsZoneShown)
	{
		RefreshZone();
	}
}

void UPlayerBuildRadiusManager::UnregisterBuildRadiusComponent(UBuildRadiusComp* RadiusComp)
{
	if (not RadiusComp)
	{
		return;
	}
	if (not M_BuildRadii.Contains(RadiusComp))
	{
		RTSFunctionLibrary::ReportError(
			"Attempted to remove RadiusComp from M_BuildRadii in UPlayerBuildRadiusManager::UnregisterBuildRadiusComponent,"
			"\n But this component was not found in the array!!");
		return;
	}
	M_BuildRadii.Remove(RadiusComp);
	if (bM_IsZoneShown)
	{
		RefreshZone();
	}
}

TArray<UBuildRadiusComp*> UPlayerBuildRadiusManager::GetEnabledRadii() const
{
	if (const auto* View = FRTSOwnerView::Guest(this))
	{
		return View->Zones(this);
	}
	TArray<UBuildRadiusComp*> EnabledRadii;
	for (UBuildRadiusComp* RadiusComp : M_BuildRadii)
	{
		if (IsValid(RadiusComp) && IsValid(RadiusComp->GetOwner()) && RadiusComp->GetIsEnabled())
		{
			EnabledRadii.Add(RadiusComp);
		}
	}
	return EnabledRadii;
}

bool UPlayerBuildRadiusManager::IsRadiusCompletelyCovered(const UBuildRadiusComp* ValidRadiusComp,
                                                          const TArray<UBuildRadiusComp*>& EnabledRadii,
                                                          const float RadiusMultiplier)
{
	const FVector2D Center(ValidRadiusComp->GetOwner()->GetActorLocation());
	const float Radius = ValidRadiusComp->GetRadius() * RadiusMultiplier;
	for (const UBuildRadiusComp* OtherRadiusComp : EnabledRadii)
	{
		if (OtherRadiusComp == ValidRadiusComp)
		{
			continue;
		}
		const FVector2D OtherCenter(OtherRadiusComp->GetOwner()->GetActorLocation());
		const float OtherRadius = OtherRadiusComp->GetRadius() * RadiusMultiplier;
		const float CenterDistance = FVector2D::Distance(Center, OtherCenter);
		// Two identical circles cover each other; only the later one is dropped so one of them stays.
		const bool bIsIdentical = CenterDistance <= KINDA_SMALL_NUMBER && FMath::IsNearlyEqual(Radius, OtherRadius);
		if (bIsIdentical)
		{
			if (EnabledRadii.IndexOfByKey(OtherRadiusComp) < EnabledRadii.IndexOfByKey(ValidRadiusComp))
			{
				return true;
			}
			continue;
		}
		if (CenterDistance + Radius <= OtherRadius)
		{
			return true;
		}
	}
	return false;
}

TArray<FBuildRadiusZoneCircle> UPlayerBuildRadiusManager::CollectZoneCircles() const
{
	const TArray<UBuildRadiusComp*> EnabledRadii = GetEnabledRadii();
	const float RadiusMultiplier = GetZoneRadiusMultiplier();
	TArray<FBuildRadiusZoneCircle> Circles;
	for (const UBuildRadiusComp* RadiusComp : EnabledRadii)
	{
		if (RadiusComp->GetRadius() <= 0.f || IsRadiusCompletelyCovered(RadiusComp, EnabledRadii, RadiusMultiplier))
		{
			continue;
		}
		const FVector OwnerLocation = RadiusComp->GetOwner()->GetActorLocation();
		FBuildRadiusZoneCircle Circle;
		Circle.Center = FVector2D(OwnerLocation);
		Circle.Radius = RadiusComp->GetRadius() * RadiusMultiplier;
		Circle.GroundHeight = OwnerLocation.Z;
		Circles.Add(Circle);
	}
	// Largest first, so if the material cap is ever hit the circles that cover the most ground are kept.
	Circles.Sort([](const FBuildRadiusZoneCircle& Left, const FBuildRadiusZoneCircle& Right)
	{
		return Left.Radius > Right.Radius;
	});
	return Circles;
}

float UPlayerBuildRadiusManager::GetZoneRadiusMultiplier() const
{
	// The same scale the trench and wire placement check with, so the border matches what they accept.
	constexpr float UnitRadius = 1.f;
	return M_ZoneStyle == EBuildRadiusZoneStyle::Barrier
		       ? FBuildRadiusPlacementRules::GetBarrierRadius(UnitRadius)
		       : UnitRadius;
}

void UPlayerBuildRadiusManager::RefreshZone()
{
	if (not bM_IsZoneShown)
	{
		return;
	}
	const TArray<FBuildRadiusZoneCircle> Circles = CollectZoneCircles();
	if (not GetHaveZoneCirclesChanged(Circles))
	{
		return;
	}
	ABuildRadiusZoneDecal* ZoneDecal = GetOrSpawnZoneDecal();
	if (not IsValid(ZoneDecal))
	{
		return;
	}
	M_ShownZoneCircles = Circles;
	ZoneDecal->ShowZone(Circles, M_ZoneStyle);
	if constexpr (DeveloperSettings::Debugging::GBuildRadius_Compile_DebugSymbols)
	{
		DebugDrawZoneCircles(Circles);
	}
}

bool UPlayerBuildRadiusManager::GetHaveZoneCirclesChanged(const TArray<FBuildRadiusZoneCircle>& NewCircles) const
{
	// Going from some circles to none is a change too: the push hides the decal.
	if (NewCircles.Num() != M_ShownZoneCircles.Num())
	{
		return true;
	}
	using namespace PlayerBuildRadiusManagerPrivate;
	for (int32 CircleIndex = 0; CircleIndex < NewCircles.Num(); ++CircleIndex)
	{
		const FBuildRadiusZoneCircle& NewCircle = NewCircles[CircleIndex];
		const FBuildRadiusZoneCircle& ShownCircle = M_ShownZoneCircles[CircleIndex];
		const bool bHasMoved = not NewCircle.Center.Equals(ShownCircle.Center, CircleChangeToleranceCm);
		const bool bHasResized = not FMath::IsNearlyEqual(NewCircle.Radius, ShownCircle.Radius,
		                                                  CircleChangeToleranceCm);
		if (bHasMoved || bHasResized)
		{
			return true;
		}
	}
	return false;
}

void UPlayerBuildRadiusManager::StartZoneRefreshTimer()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	TWeakObjectPtr<UPlayerBuildRadiusManager> WeakThis(this);
	FTimerDelegate RefreshDelegate;
	RefreshDelegate.BindLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->EnsureRadiiAreValid();
		WeakThis->RefreshZone();
	});
	World->GetTimerManager().SetTimer(M_ZoneRefreshTimer, RefreshDelegate,
	                                  PlayerBuildRadiusManagerPrivate::ZoneRefreshIntervalSeconds, true);
}

void UPlayerBuildRadiusManager::StopZoneRefreshTimer()
{
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	World->GetTimerManager().ClearTimer(M_ZoneRefreshTimer);
}

ABuildRadiusZoneDecal* UPlayerBuildRadiusManager::GetOrSpawnZoneDecal()
{
	if (IsValid(M_ZoneDecal))
	{
		return M_ZoneDecal;
	}
	UWorld* World = GetWorld();
	if (not World)
	{
		return nullptr;
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParameters.Owner = GetOwner();
	M_ZoneDecal = World->SpawnActor<ABuildRadiusZoneDecal>(ABuildRadiusZoneDecal::StaticClass(), FTransform::Identity,
	                                                       SpawnParameters);
	if (not GetIsValidZoneDecal())
	{
		return nullptr;
	}
	return M_ZoneDecal;
}

bool UPlayerBuildRadiusManager::GetIsValidZoneDecal() const
{
	if (IsValid(M_ZoneDecal))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_ZoneDecal", "GetIsValidZoneDecal", this);
	return false;
}

void UPlayerBuildRadiusManager::DebugDrawZoneCircles(const TArray<FBuildRadiusZoneCircle>& Circles) const
{
	const UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	using namespace PlayerBuildRadiusManagerPrivate;
	for (int32 CircleIndex = 0; CircleIndex < Circles.Num(); ++CircleIndex)
	{
		const FBuildRadiusZoneCircle& Circle = Circles[CircleIndex];
		const FVector Center(Circle.Center, Circle.GroundHeight);
		DrawDebugCircle(World, Center, Circle.Radius, DebugCircleSegments, FColor::Cyan, false, DebugDrawSeconds, 0,
		                DebugLineThickness, FVector::YAxisVector, FVector::XAxisVector, false);
		DrawDebugString(World, Center, FString::Printf(TEXT("Zone circle %d"), CircleIndex), nullptr,
		                FColor::White, DebugDrawSeconds);
	}
}
