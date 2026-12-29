// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailHarvestCartTestSubsystem.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelArm.h"
#include "RTS_Survival/Buildings/ShieldRail/HarvestCart/ShieldRailWheelReach.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlacementComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailWheelReachDecal.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "UnrealClient.h"

namespace ShieldRailWheelReachPart
{
	constexpr int32 DirectionCount = 24;
	// In sight of the HQ, so that the picture is not of black ground.
	constexpr double TrackReach = 6500.0;
	constexpr double LeastTrack = 2400.0;
	constexpr float Zoom = 5200.f;
	constexpr double SettleSeconds = 8.0;
	constexpr double AfterSeconds = 2.0;

	bool GetHas(const TArray<FVector>& Points, const FVector& Point, const double Tolerance)
	{
		return Points.ContainsByPredicate([&Point, Tolerance](const FVector& Other)
		{
			return FVector::Dist2D(Other, Point) < Tolerance;
		});
	}
}

bool UShieldRailHarvestCartTestSubsystem::GetIsReachPart()
{
	return FParse::Param(FCommandLine::Get(), TEXT("WheelReachPart"));
}

UShieldRailPlacementComponent* UShieldRailHarvestCartTestSubsystem::StartTrackPlacement() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerResourceManager* Resources = Controller->GetPlayerResourceManager();
	for (const ERTSResourceType Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal})
	{
		Resources->AddResource(Resource, Resources->GetResourceStorage(Resource) - Resources->GetResourceAmount(Resource));
	}
	Controller->StartShieldRailPlacement(M_Headquarters->GetTrainerComponent(), EBuildingExpansionType::BTX_RusRailTrack, {});
	UShieldRailPlacementComponent* Placement = Controller->GetShieldRailPlacement();
	return IsValid(Placement) && Placement->GetIsPlacing() ? Placement : nullptr;
}

bool UShieldRailHarvestCartTestSubsystem::FindTrackToPreview(UShieldRailPlacementComponent& Placement)
{
	using namespace ShieldRailWheelReachPart;
	const FVector HQ = M_Headquarters->GetActorLocation();
	for (int32 Direction = 0; Direction < DirectionCount; ++Direction)
	{
		M_TrackEnd = HQ + FRotator(0.0, 360.0 / DirectionCount * Direction, 0.0).RotateVector(FVector(TrackReach, 0.0, 0.0));
		FVector Start = M_TrackEnd;
		double SmallestGap = UE_DOUBLE_BIG_NUMBER;
		for (const FShieldRailStretch& Stretch : GetBase()->GetState().GetNetwork().GetStretches())
		{
			double Gap = 0.0;
			const double Distance = Stretch.Curve.GetNearestDistance(FVector2D(M_TrackEnd), Gap);
			if (Gap < SmallestGap)
			{
				SmallestGap = Gap;
				Start = FVector(Stretch.Curve.GetPoint(Distance), M_TrackEnd.Z);
			}
		}
		Placement.MapTest_SetCursorOverride(Start);
		(void)Placement.OnPrimaryClick(Start);
		const bool bFits = Placement.MapTest_GetFitsAt(M_TrackEnd);
		const FShieldRailTrackPlan& Plan = Placement.MapTest_GetTrackPlan();
		if (bFits && Plan.StartJoin.GetIsJoined() && Plan.Curve.GetLength() >= LeastTrack)
		{
			return true;
		}
		while (Placement.TryTakeBackPoint())
		{
		}
	}
	return false;
}

void UShieldRailHarvestCartTestSubsystem::PreviewReach()
{
	using namespace ShieldRailWheelReachPart;
	UShieldRailPlacementComponent* Placement = StartTrackPlacement();
	if (Placement == nullptr)
	{
		return;
	}
	const AShieldRailWheelReachDecal* Reach = Placement->MapTest_GetReach();
	Check(IsValid(Reach), TEXT("placing track has a preview of the reach"));
	if (not IsValid(Reach))
	{
		Finish();
		return;
	}
	(void)Placement->MapTest_GetFitsAt(M_Headquarters->GetActorLocation());
	const int32 OldCount = Reach->GetView().Places.Num();
	Check(OldCount > 0, FString::Printf(TEXT("before the first click it shows the track that is there, %d places"), OldCount));
	Check(FindTrackToPreview(*Placement), TEXT("there is a place for new track"));
	const TArray<FTransform> Places = Reach->GetView().Places;
	const FShieldRailCurve Track = Placement->MapTest_GetTrackPlan().Curve;
	const bool bIsOnNewTrack = not Places.IsEmpty() && not Places.ContainsByPredicate([&Track](const FTransform& Place)
	{
		return Track.GetGapTo(FVector2D(Place.GetLocation())) > 5.0;
	});
	Check(bIsOnNewTrack, TEXT("then it shows the new track only"));
	if (not bIsOnNewTrack)
	{
		Finish();
		return;
	}
	const ACPPResourceMaster* Near = LayOreAt(Places[0].TransformPositionNoScale(FVector(0.0, 720.0, 0.0)));
	FVector OutOfReach = FVector::ZeroVector;
	for (const double Across : {1500.0, -1500.0, 2200.0, -2200.0, 3000.0, -3000.0})
	{
		const FVector Point = Places[0].TransformPositionNoScale(FVector(0.0, Across, 0.0));
		const bool bIsOut = not Places.ContainsByPredicate([&Point](const FTransform& Place)
		{
			return ShieldRailWheelReach::GetDistance(Place, FVector2D(Point)) < 200.0;
		});
		OutOfReach = bIsOut && OutOfReach.IsZero() ? Point : OutOfReach;
	}
	const ACPPResourceMaster* Far = LayOreAt(OutOfReach);
	if (not IsValid(Near) || not IsValid(Far) || OutOfReach.IsZero())
	{
		Check(false, TEXT("there is ore to preview"));
		Finish();
		return;
	}
	M_NearOre = Near->GetActorLocation();
	Check(Placement->MapTest_GetFitsAt(M_TrackEnd), TEXT("the track still fits with ore beside it"));
	// It may go round the ore a little now.
	const TArray<FTransform>& Shown = Reach->GetView().Places;
	M_OrePlace = Shown.IsEmpty() ? FVector::ZeroVector : Shown[0].GetLocation();
	Check(GetHas(Reach->GetView().Ore, M_NearOre, 10.0), TEXT("ore beside the new track is marked"));
	Check(not GetHas(Reach->GetView().Ore, Far->GetActorLocation(), 10.0), TEXT("ore that is too far away is not"));
	if (UPlayerCameraController* Camera = FRTS_Statics::GetRTSController(GetWorld())->GetValidPlayerCameraController())
	{
		FRTS_Statics::GetRTSController(GetWorld())->SetCameraMovementDisabled(false);
		FRTS_Statics::GetRTSController(GetWorld())->FocusCameraOnLocation(M_OrePlace);
		Camera->SetIsEdgeScrollSuppressed(true);
		Camera->SetCustomCameraZoomLevel(Zoom);
	}
	EnterStep(EStep::ShowReach);
}

ACPPResourceMaster* UShieldRailHarvestCartTestSubsystem::LayOreAt(const FVector& Place) const
{
	UClass* Crystal = LoadClass<ACPPResourceMaster>(nullptr, TEXT("/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/"
		"Resource_Radixite_Crystal.Resource_Radixite_Crystal_C"));
	FVector Ground = Place;
	(void)GlobalAbilityHelpers::TryFindGroundLocation(this, Place, Ground);
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return IsValid(Crystal) ? GetWorld()->SpawnActor<ACPPResourceMaster>(Crystal, FTransform(Ground), Parameters) : nullptr;
}

void UShieldRailHarvestCartTestSubsystem::ShowReach()
{
	using namespace ShieldRailWheelReachPart;
	FString Path;
	const bool bWantsPicture = FParse::Value(FCommandLine::Get(), TEXT("WheelReachShot="), Path);
	if (bWantsPicture && GetStepSeconds() < SettleSeconds)
	{
		return;
	}
	if (bWantsPicture && not bM_HasOrdered)
	{
		bM_HasOrdered = true;
		constexpr bool bShowUI = true;
		constexpr bool bAddSuffix = false;
		FScreenshotRequest::RequestScreenshot(Path, bShowUI, bAddSuffix);
		return;
	}
	if (bWantsPicture && GetStepSeconds() < SettleSeconds + AfterSeconds)
	{
		return;
	}
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UShieldRailPlacementComponent* Placement = Controller->GetShieldRailPlacement();
	Check(Placement->GetIsPlacing() && IsValid(Placement->MapTest_GetReach()) &&
	      not Placement->MapTest_GetReach()->GetView().Places.IsEmpty(), TEXT("the reach stays while the mouse rests"));
	const int32 TrackCount = GetBase()->GetState().GetNetwork().GetTracks().Num();
	(void)Placement->OnPrimaryClick(M_TrackEnd);
	(void)Placement->OnPrimaryClick(M_TrackEnd);
	const bool bIsBought = GetBase()->GetState().GetNetwork().GetTracks().Num() > TrackCount;
	Placement->MapTest_SetCursorOverride({});
	Controller->StopShieldRailPlacement();
	Check(bIsBought, TEXT("the track is bought"));
	Check(Placement->MapTest_GetReach() == nullptr, TEXT("the reach goes away with the preview"));
	EnterStep(EStep::CheckReach);
}

void UShieldRailHarvestCartTestSubsystem::CheckReach()
{
	const bool bIsBuilding = GetBase()->GetState().GetNetwork().GetTracks().ContainsByPredicate(
		[](const FShieldRailTrack& Track) { return not Track.bIsBuilt; });
	if (bIsBuilding)
	{
		return;
	}
	const TArray<FTransform> Places = GetBase()->GetTraffic()->GetCartPlaces();
	Check(Places.ContainsByPredicate([this](const FTransform& Place)
	{
		return FVector::Dist2D(Place.GetLocation(), M_OrePlace) < 10.0;
	}), TEXT("a cart can stop where the preview showed it"));
	Check(ShieldRailWheelRules::FindBestPlace(Places, {{M_NearOre, 500}}, 1, FVector::ZeroVector) != INDEX_NONE,
	      TEXT("and it digs the ore that was marked"));
	Finish();
}
#endif
