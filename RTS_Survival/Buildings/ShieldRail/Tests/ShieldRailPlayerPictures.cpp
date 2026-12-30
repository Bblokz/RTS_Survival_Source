// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlayerTestSubsystem.h"

#if RTS_WITH_MAP_TESTS
// The enemy controller headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailBaseControls.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlacementComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTrafficComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "UnrealClient.h"

namespace ShieldRailPlayerPictures
{
	// Real seconds the scene stands before the picture, and after it so that the file is of this scene.
	constexpr double SettleTime = 6.0;
	constexpr double AfterTime = 1.5;
	constexpr float MenuZoom = 7000.f;
	constexpr float StoresZoom = 4500.f;
	constexpr float PlaceZoom = 10000.f;
	constexpr float BaseZoom = 16000.f;
	constexpr int32 DirectionCount = 24;
	// Near enough to the HQ to be in its sight, so that the drawn track is not lost in unexplored ground.
	constexpr double TrackPictureReach = 6200.0;
	constexpr double LeastPictureTrack = 1500.0;

	FString GetFolder()
	{
		FString Folder;
		FParse::Value(FCommandLine::Get(), TEXT("ShieldRailPlayerShots="), Folder);
		return Folder;
	}
}

const TArray<UShieldRailPlayerTestSubsystem::FPicture>& UShieldRailPlayerTestSubsystem::GetPictures()
{
	static const TArray<FPicture> Pictures = {
		{EStep::BuyBarracks, TEXT("1_menu")},
		{EStep::BuyPlate, TEXT("2_barracks")},
		{EStep::BuyPlate, TEXT("3_snap")},
		{EStep::BuyPlate, TEXT("4_island")},
		{EStep::BuyPlate, TEXT("4_blocked")},
		{EStep::LayTrack, TEXT("5_track")},
		{EStep::BuyPassing, TEXT("5_bay")},
		{EStep::PassCars, TEXT("5_stores")},
		{EStep::PassCars, TEXT("5_waiting")},
		{EStep::RepairTrack, TEXT("6_cut")},
		{EStep::SellPlate, TEXT("7_base")},
		{EStep::BuyBays, TEXT("7_bay_menu")},
		{EStep::CheckHatch, TEXT("8_hatch")},
		{EStep::ServeUnits, TEXT("8_bays")},
		{EStep::ServeUnits, TEXT("8_repair_bay")},
		{EStep::ServeUnits, TEXT("8_med_bay")},
		{EStep::CheckLostHQ, TEXT("9_lost_hq")},
		{EStep::WatchWorks, TEXT("10_gun_works")},
		{EStep::WatchWorks, TEXT("10_gun_works_menu")},
		{EStep::WatchWorks, TEXT("10_gun_works_rockets")},
		{EStep::WatchWorks, TEXT("10_gun_works_wreck")},
		{EStep::WatchWorks, TEXT("10_guards_house")},
		{EStep::WatchWorks, TEXT("10_guards_house_menu")},
		{EStep::WatchWorks, TEXT("10_guards_house_wreck")},
		{EStep::WatchSupply, TEXT("11_supply_arrives")},
		{EStep::WatchSupply, TEXT("11_supply_unloads")},
		{EStep::WatchSupply, TEXT("11_supply_menu")},
		{EStep::WatchSupply, TEXT("11_supply_line")},
		{EStep::WatchSupply, TEXT("11_supply_wreck")}
	};
	return Pictures;
}

bool UShieldRailPlayerTestSubsystem::TryHoldForPicture()
{
	using namespace ShieldRailPlayerPictures;
	static const FString Folder = GetFolder();
	const TArray<FPicture>& Pictures = GetPictures();
	// Of something that did not happen.
	const bool bAreBaysOver = M_Step == EStep::LoseHQ || M_Step == EStep::CheckLostHQ;
	while (Pictures.IsValidIndex(M_Picture) && (Pictures[M_Picture].Step < M_Step ||
		(bAreBaysOver && Pictures[M_Picture].Step >= EStep::BuyBays)))
	{
		++M_Picture;
	}
	if (Folder.IsEmpty() || not Pictures.IsValidIndex(M_Picture) || Pictures[M_Picture].Step != M_Step)
	{
		return false;
	}
	const double Now = FPlatformTime::Seconds();
	if (M_PictureStagedAt == 0.0)
	{
		if (M_Step == EStep::RepairTrack && FindBase()->GetState().GetCuts().IsEmpty())
		{
			return false;
		}
		if (FString(Pictures[M_Picture].Name) == TEXT("5_waiting") && FindWaitingCar() == nullptr)
		{
			return false;
		}
		if (M_Step == EStep::ServeUnits && not GetIsBaySceneReady(Pictures[M_Picture].Name))
		{
			return false;
		}
		if (M_Step == EStep::WatchWorks && not GetIsWorksSceneReady(Pictures[M_Picture].Name))
		{
			return false;
		}
		if (M_Step == EStep::WatchSupply && not GetIsSupplySceneReady(Pictures[M_Picture].Name))
		{
			return false;
		}
		M_PictureStagedAt = Now;
		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 1.f);
		StagePicture(Pictures[M_Picture].Name);
		return true;
	}
	if (not bM_IsPictureTaken && Now - M_PictureStagedAt > SettleTime)
	{
		bM_IsPictureTaken = true;
		const FString Path = FPaths::Combine(Folder, FString(Pictures[M_Picture].Name) + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(Path, true, false);
		UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER picture %s"), *Path);
	}
	if (Now - M_PictureStagedAt > SettleTime + AfterTime)
	{
		EndPicture();
	}
	return true;
}

void UShieldRailPlayerTestSubsystem::EndPicture()
{
	++M_Picture;
	M_PictureStagedAt = 0.0;
	bM_IsPictureTaken = false;
	GetPlayer()->GetShieldRailPlacement()->MapTest_SetCursorOverride({});
	GetPlayer()->StopShieldRailPlacement();
	GetPlayer()->FindComponentByClass<UShieldRailBaseControls>()->MapTest_SetCursorOverride({});
	UGameplayStatics::SetGlobalTimeDilation(GetWorld(), GetTestSpeed());
}

void UShieldRailPlayerTestSubsystem::StagePicture(const FString& Name)
{
	using namespace ShieldRailPlayerPictures;
	if (Name == TEXT("9_lost_hq"))
	{
		const FShieldRailPlatform* Lost = FindBase()->GetState().FindHQ();
		LookAt(FVector(Lost->Region.Centre, Lost->TopHeight), PlaceZoom);
		return;
	}
	const FVector HQ = FindHeadquarters()->GetActorLocation();
	const TArray<FShieldRailTenant>& Tenants = FindBase()->GetTenants();
	AActor* Barracks = Tenants.IsEmpty() ? nullptr : Tenants[0].Building.Get();
	const FVector Site = IsValid(Barracks) ? Barracks->GetActorLocation() : HQ;
	FillStorage();
	if (Name.StartsWith(TEXT("11_")))
	{
		StageSupplyPicture(Name);
		return;
	}
	if (Name.StartsWith(TEXT("10_")))
	{
		StageWorksPicture(Name);
		return;
	}
	if (Name.StartsWith(TEXT("8_")))
	{
		StageBayPicture(Name);
		return;
	}
	if (Name == TEXT("2_barracks") && IsValid(Barracks))
	{
		GetPlayer()->SelectSingleUnitFromUI(Barracks);
		LookAt(Site, MenuZoom);
		return;
	}
	if (Name == TEXT("6_cut"))
	{
		const FVector Cut = FindBase()->GetState().GetSectionLocation(M_Cut);
		GetPlayer()->FindComponentByClass<UShieldRailBaseControls>()->MapTest_SetCursorOverride(Cut);
		LookAt(Cut, MenuZoom);
		return;
	}
	if (Name == TEXT("5_waiting"))
	{
		LookAt(FindWaitingCar()->GetActorLocation(), MenuZoom);
		return;
	}
	if (Name == TEXT("5_stores"))
	{
		LookAt(HQ, StoresZoom);
		return;
	}
	GetPlayer()->SelectSingleUnitFromUI(FindHeadquarters());
	if (Name == TEXT("5_bay"))
	{
		StagePassing();
		return;
	}
	if (Name == TEXT("3_snap") || Name == TEXT("4_island"))
	{
		FVector Spot = Site;
		const bool bIsIsland = Name == TEXT("4_island");
		if (not FindPlateSpot(*StagePlacement(EBuildingExpansionType::BTX_RusFactory, Spot), bIsIsland, Spot))
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS_SHIELD_RAIL_PLAYER no spot for picture %s"), *Name);
		}
		LookAt(FMath::Lerp(Spot, HQ, 0.3), PlaceZoom);
		return;
	}
	if (Name == TEXT("4_blocked"))
	{
		// Over the edge of the barracks, but not near enough to a free side to snap.
		const FVector Spot = Site + FVector(900.0, 900.0, 0.0);
		StagePlacement(EBuildingExpansionType::BTX_RusFactory, Spot);
		LookAt(Spot, PlaceZoom);
		return;
	}
	if (Name == TEXT("5_track"))
	{
		FVector Spot = HQ;
		if (not FindTrackSpot(*StagePlacement(EBuildingExpansionType::BTX_RusRailTrack, Spot), Spot))
		{
			UE_LOG(LogTemp, Warning, TEXT("RTS_SHIELD_RAIL_PLAYER no spot for picture %s"), *Name);
		}
		LookAt(FMath::Lerp(Spot, HQ, 0.4), PlaceZoom);
		return;
	}
	LookAt(Name == TEXT("7_base") ? FMath::Lerp(HQ, Site, 0.4) : HQ, Name == TEXT("7_base") ? BaseZoom : MenuZoom);
}

AShieldRailCar* UShieldRailPlayerTestSubsystem::FindWaitingCar() const
{
	const FShieldRailDriver* Waiter = FindBase()->GetTraffic()->GetDrivers().FindByPredicate(
		[](const FShieldRailDriver& Driver) { return Driver.bIsWaiting && not Driver.Car->GetIsDriving(); });
	return Waiter == nullptr ? nullptr : Waiter->Car.Get();
}

void UShieldRailPlayerTestSubsystem::StagePassing() const
{
	UShieldRailPlacementComponent& Placement =
		*StagePlacement(EBuildingExpansionType::BTX_RusRailPassingBay, FindHeadquarters()->GetActorLocation());
	for (const FShieldRailStretch& Stretch : FindBase()->GetState().GetNetwork().GetStretches())
	{
		const FVector Spot = Stretch.Curve.GetLocation(Stretch.Curve.GetLength() * 0.5);
		if (Placement.MapTest_GetFitsAt(Spot))
		{
			LookAt(Spot, ShieldRailPlayerPictures::MenuZoom);
			return;
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("RTS_SHIELD_RAIL_PLAYER no spot for the picture of the bay"));
}

UShieldRailPlacementComponent* UShieldRailPlayerTestSubsystem::StagePlacement(
	const EBuildingExpansionType Type, const FVector& Spot) const
{
	bool bIsLocked = false;
	const FTrainingOption Option(EAllUnitType::UNType_BuildingExpansion, static_cast<uint8>(Type));
	(void)GetMenu()->MapTest_ClickTrainingOption(FindHeadquarters()->GetTrainerComponent(), Option, bIsLocked);
	UShieldRailPlacementComponent* Placement = GetPlayer()->GetShieldRailPlacement();
	Placement->MapTest_SetCursorOverride(Spot);
	return Placement;
}

bool UShieldRailPlayerTestSubsystem::FindPlateSpot(
	UShieldRailPlacementComponent& Placement, const bool bIsIsland, FVector& OutSpot) const
{
	const FVector HQ = FindHeadquarters()->GetActorLocation();
	for (const double Distance : {4000.0, 5000.0, 6000.0, 7000.0, 8500.0, 10000.0})
	{
		for (int32 Direction = 0; Direction < ShieldRailPlayerPictures::DirectionCount; ++Direction)
		{
			const FRotator Turn(0.0, 360.0 / ShieldRailPlayerPictures::DirectionCount * Direction, 0.0);
			OutSpot = HQ + Turn.RotateVector(FVector(Distance, 0.0, 0.0));
			if (Placement.MapTest_GetFitsAt(OutSpot) && Placement.MapTest_GetIsIsland() == bIsIsland)
			{
				return true;
			}
		}
	}
	return false;
}

bool UShieldRailPlayerTestSubsystem::FindTrackSpot(UShieldRailPlacementComponent& Placement, FVector& OutSpot) const
{
	const FVector HQ = FindHeadquarters()->GetActorLocation();
	for (int32 Direction = 0; Direction < ShieldRailPlayerPictures::DirectionCount; ++Direction)
	{
		const FRotator Turn(0.0, 360.0 / ShieldRailPlayerPictures::DirectionCount * Direction, 0.0);
		OutSpot = HQ + Turn.RotateVector(FVector(ShieldRailPlayerPictures::TrackPictureReach, 0.0, 0.0));
		const FVector From = FindOnTrack(OutSpot);
		Placement.MapTest_SetCursorOverride(From);
		(void)Placement.OnPrimaryClick(From);
		const bool bFits = Placement.MapTest_GetFitsAt(OutSpot);
		const FShieldRailTrackPlan& Plan = Placement.MapTest_GetTrackPlan();
		if (bFits && Plan.StartJoin.GetIsJoined() && Plan.Curve.GetLength() >= ShieldRailPlayerPictures::LeastPictureTrack)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER picture track length=%.0f"), Plan.Curve.GetLength());
			return true;
		}
		while (Placement.TryTakeBackPoint())
		{
		}
	}
	return false;
}

void UShieldRailPlayerTestSubsystem::LookAt(const FVector& Location, const float Zoom) const
{
	GetPlayer()->SetCameraMovementDisabled(false);
	// Goes back to the normal zoom, so the zoom comes after it.
	GetPlayer()->FocusCameraOnLocation(Location);
	if (UPlayerCameraController* Camera = GetPlayer()->GetValidPlayerCameraController())
	{
		// The real mouse may rest at the window edge, which would scroll the scene away.
		Camera->SetIsEdgeScrollSuppressed(true);
		Camera->SetCustomCameraZoomLevel(Zoom);
	}
}
#endif
