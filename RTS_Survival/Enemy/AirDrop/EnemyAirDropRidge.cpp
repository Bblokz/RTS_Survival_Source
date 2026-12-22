// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyAirDrop.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/GameUI/InfoTakeover/InfoTakeoverSubsystem.h"
#include "RTS_Survival/GameUI/InfoTakeover/VehicleInfoTakeoverContent.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconTypes.h"
#include "RTS_Survival/GameUI/MiniMap/RouteHighlights/RTSMiniMapRouteHighlightSubsystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/RTSTargetAcquisition/RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Variants/UnitVariantPresentationLibrary.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"

namespace OreRidge
{
	// One placed drop per world. Convoy IDs start at zero and INDEX_NONE denotes a timed line.
	constexpr int32 RouteId = -2;
	constexpr double ArrivalRadius = 650.;

	void RemoveIcon(const AEnemyAirDrop& Drop, const FName Icon)
	{
		if (not Icon.IsNone())
		{
			URTSBlueprintFunctionLibrary::BP_RemoveCustomMiniMapIcon(&Drop, Icon);
		}
	}

	double RouteDistance(const TArray<FVector>& Route, const FVector& Position)
	{
		double NearestSquared = TNumericLimits<double>::Max();
		double Distance = 0.;
		double Along = 0.;
		for (int32 Index = 1; Index < Route.Num(); ++Index)
		{
			const FVector Start(Route[Index - 1].X, Route[Index - 1].Y, 0.);
			const FVector End(Route[Index].X, Route[Index].Y, 0.);
			const FVector Closest = FMath::ClosestPointOnSegment(Position, Start, End);
			const double Squared = FVector::DistSquared2D(Position, Closest);
			if (Squared < NearestSquared)
			{
				NearestSquared = Squared;
				Along = Distance + FVector::Dist2D(Start, Closest);
			}
			Distance += FVector::Dist2D(Start, End);
		}
		return Along;
	}

	void OrderRemainingLegs(ATankMaster& Tank, FKV3Landing& Landing, const TArray<FVector>& Route, const double Now)
	{
		ICommands* const Commands = Cast<ICommands>(&Tank);
		if (Commands == nullptr or Now < Landing.NextOrderTime
			or (Landing.bOrdered and (not Commands->GetIsUnitIdle() or Commands->GetIsUnitInCombat())))
		{
			return;
		}

		constexpr double RetrySeconds = 3.;
		Landing.NextOrderTime = Now + RetrySeconds;
		Tank.SetAggroStance(ERTSAggroBehaviour::Stance_Aggressive);
		double Along = 0.;
		bool bFirst = true;
		for (int32 Index = 1; Index < Route.Num(); ++Index)
		{
			Along += FVector::Dist2D(Route[Index - 1], Route[Index]);
			if (Along <= Landing.Progress + ArrivalRadius)
			{
				continue;
			}
			// Project again at runtime because the HQ and player defences can now occupy the authored points.
			bool bProjected = false;
			constexpr float ProjectionScale = 4.f;
			const FVector Target = RTSFunctionLibrary::GetLocationProjected(
				&Tank, Route[Index], true, bProjected, ProjectionScale);
			const FVector Destination = bProjected ? Target : Route[Index];
			if (bFirst and FVector::Dist2D(Tank.GetActorLocation(), Destination) <= ArrivalRadius)
			{
				continue;
			}
			const FRotator Facing = (Route[Index] - Route[Index - 1]).Rotation();
			const ECommandQueueError Error = Commands->AttackMoveToLocation(Destination, bFirst, Facing);
			if (Error != ECommandQueueError::NoError)
			{
				UE_LOG(LogTemp, Warning, TEXT("KV-3 %s refused leg %d (error %d)"), *Tank.GetName(), Index,
				       static_cast<int32>(Error));
				return;
			}
			Landing.bOrdered = true;
			bFirst = false;
		}
	}
}

void AEnemyAirDrop::OrderRidgeAssault(AActor* Unit, const FVector Headquarters)
{
	ATankMaster* const Tank = Cast<ATankMaster>(Unit);
	constexpr int32 WaypointCount = 3;
	if (not IsValid(Tank) or RidgeWaypoints.Num() != WaypointCount or not GetWorld())
	{
		RTSFunctionLibrary::ReportError(TEXT("Ore ridge assault requires a landed tank and three approach points."));
		return;
	}
	if (M_RidgeTanks.ContainsByPredicate([Tank](const FKV3Landing& Landing)
	{
		return Landing.Tank.Get() == Tank;
	}))
	{
		return;
	}
	if (M_RidgeTanks.IsEmpty())
	{
		BeginRidgeRoute(Headquarters);
		CaptureRidgeCard(*Tank);
	}
	M_RidgeTanks.AddDefaulted_GetRef().Tank = Tank;
}

void AEnemyAirDrop::BeginRidgeRoute(const FVector& Headquarters)
{
	using namespace RTSMiniMapRouteHighlightConstants;
	M_RidgeRoute = RidgeWaypoints;
	M_RidgeRoute.Insert(GetActorLocation(), 0);
	M_RidgeRoute.Add(Headquarters);
	if (URTSMiniMapRouteHighlightSubsystem* Highlights = GetWorld()->GetSubsystem<URTSMiniMapRouteHighlightSubsystem>())
	{
		Highlights->AddRouteHighlight(M_RidgeRoute, DefaultDrawSeconds, DefaultHoldSeconds, FLinearColor::Red,
		                              DefaultThickness, DefaultEraseSeconds, OreRidge::RouteId);
	}
	// Let aircraft detachment and physics settle before the first order.
	constexpr float UpdateSeconds = 0.25f;
	GetWorldTimerManager().SetTimer(M_RidgeTimer, this, &AEnemyAirDrop::UpdateRidgeAssault, UpdateSeconds, true);
}

void AEnemyAirDrop::UpdateRidgeAssault()
{
	double FrontDistance = 0.;
	for (int32 Index = M_RidgeTanks.Num() - 1; Index >= 0; --Index)
	{
		FKV3Landing& Landing = M_RidgeTanks[Index];
		ATankMaster* const Tank = Landing.Tank.Get();
		if (not IsValid(Tank) or not RTSFunctionLibrary::RTSIsValid(Tank))
		{
			OreRidge::RemoveIcon(*this, Landing.Icon);
			M_RidgeTanks.RemoveAtSwap(Index);
			continue;
		}
		const FVector Position = Tank->GetActorLocation();
		Landing.Progress = FMath::Max(Landing.Progress, OreRidge::RouteDistance(M_RidgeRoute, Position));
		FrontDistance = FMath::Max(FrontDistance, Landing.Progress);
		if (Landing.Icon.IsNone())
		{
			Landing.Icon = URTSBlueprintFunctionLibrary::BP_AddCustomMiniMapIconAttachedToActor(
				this, FName(*FString::Printf(TEXT("RidgeKV3_%u"), Tank->GetUniqueID())), EMinimapIconType::KV3,
				Position, Tank, FRotator::ZeroRotator, false, FMinimapIconTextPayload());
		}
		OreRidge::OrderRemainingLegs(*Tank, Landing, M_RidgeRoute, GetWorld()->GetTimeSeconds());
	}
	if (M_RidgeTanks.IsEmpty())
	{
		ClearRidgeAssault();
		return;
	}
	if (URTSMiniMapRouteHighlightSubsystem* Highlights = GetWorld()->GetSubsystem<URTSMiniMapRouteHighlightSubsystem>())
	{
		Highlights->UpdateConvoyFront(OreRidge::RouteId, FrontDistance);
	}
}

void AEnemyAirDrop::ClearRidgeAssault()
{
	if (M_RidgeRoute.IsEmpty() or not GetWorld())
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(M_RidgeTimer);
	for (const FKV3Landing& Landing : M_RidgeTanks)
	{
		OreRidge::RemoveIcon(*this, Landing.Icon);
	}
	URTSMiniMapRouteHighlightSubsystem::RemoveConvoyHighlight(GetWorld(), OreRidge::RouteId);
	M_RidgeTanks.Reset();
	M_RidgeRoute.Reset();
}

void AEnemyAirDrop::CaptureRidgeCard(const ATankMaster& Tank)
{
	FVehicleInfoTakeoverEntry Entry;
	Entry.DisplayName = NSLOCTEXT("OreMountains", "KV3Name", "KV-3 heavy breakthrough tank");
	Entry.Description = NSLOCTEXT("OreMountains", "KV3Advice",
		"The KV-3 carries a 107 mm gun behind very thick frontal armour. Cover the ridge with anti-tank guns. "
		"While it faces your guns, flank it and fire into the sides or rear.");
	M_RidgeCard = VehicleInfoTakeoverContent::BuildContent(Tank, Entry,
		UUnitVariantPresentationLibrary::LoadTrainingOptionsTable());
	bM_RidgeCardPending = true;
}

void AEnemyAirDrop::FinishRidgeTour(const int32 ID, const bool bWasShown)
{
	constexpr int32 LandingTourId = 2;
	if (ID != LandingTourId or not bM_RidgeCardPending)
	{
		return;
	}
	bM_RidgeCardPending = false;
	if (bWasShown and GetWorld())
	{
		if (UInfoTakeoverSubsystem* Takeovers = GetWorld()->GetSubsystem<UInfoTakeoverSubsystem>())
		{
			Takeovers->QueueVehicleSnapshot(M_RidgeCard);
		}
	}
	M_RidgeCard = FVehicleInfoTakeoverContent();
}
