// Copyright (C) Bas Blokzijl - All rights reserved.

#include "UnloadStationTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "AIController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/RTSGameInstance/RTSGameInstance.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSUnloadStationTest, Log, All);

namespace UnloadStationTestPrivate
{
	const TCHAR* const ValidateSwitch = TEXT("UnloadStationValidate");
	const TCHAR* const AnchorSwitch = TEXT("UnloadStationAt=");
	const TCHAR* const CaptureSwitch = TEXT("UnloadStationCapture=");
	const TCHAR* const CaptureEverySwitch = TEXT("UnloadStationCaptureEvery=");
	const TCHAR* const FastUnloadKitSwitch = TEXT("UnloadStationFastUnloadKit");
	// UTE_FastUnloadKit's speed (owner's pick 2026-12-03).
	constexpr float FastUnloadKitMultiplier = 1.33f;
	// Full loads from docking, before the kit. Allow for frame steps and the harvester's status change.
	constexpr float NormalUnloadSeconds = 37.f;
	constexpr float RefineryUnloadSeconds = 18.5f;
	// Half of the 38.5 s measured before the depot ran at double speed.
	constexpr float MetalDepotUnloadSeconds = 19.25f;
	constexpr float MaxKitUnloadShareOfNormal = 0.85f;
	// The progress bar's estimate (GetExpectedUnloadSeconds) must stay within this share of the measured unload.
	constexpr float MaxExpectedUnloadError = 0.15f;
	constexpr float MoveDistanceCm = 1800.f;
	constexpr float MaxDockDriftCm = 30.f;
	// Harvesters are ordered home at the start of the phase and dock about 10 s later; the old 18 s reverse timeout
	// docked them after 24 s.
	constexpr float MaxDockSeconds = 16.f;
	// Rig geometry: how far (2D) the grab may hang from the pick point when it grabs and from the bin socket when it
	// releases. The HQ's bay L drops from the loop's outer leg (Y -335), about 1.05 m from the radixite socket but well
	// inside the 2.9 m wide bin (Y -426..-135, build_monorail.py).
	constexpr float MaxGrabOffPick2DCm = 80.f;
	constexpr float MaxReleaseOffBin2DCm = 120.f;
	// The faction menu's Red swatch: picked before the building spawns, so its station must wear it.
	const FLinearColor TestTeamColor(0.80f, 0.02f, 0.02f, 1.f);

	// Counts the station's meshes that carry the colour in custom primitive data 4-7 (never written reads as 0).
	int32 CountMeshesWithTeamColor(const AActor& Station, const FLinearColor& Expected, int32& OutMeshCount)
	{
		const float ExpectedValues[] = {Expected.R, Expected.G, Expected.B, Expected.A};
		TInlineComponentArray<UStaticMeshComponent*> Meshes(&Station);
		OutMeshCount = Meshes.Num();
		int32 MatchCount = 0;
		for (const UStaticMeshComponent* const Mesh : Meshes)
		{
			const TArray<float>& Data = Mesh->GetCustomPrimitiveData().Data;
			bool bMatches = true;
			for (int32 Offset = 0; Offset < UE_ARRAY_COUNT(ExpectedValues); ++Offset)
			{
				const int32 Index = FRTS_TeamColor::TeamColorPrimitiveDataIndex + Offset;
				bMatches &= FMath::IsNearlyEqual(Data.IsValidIndex(Index) ? Data[Index] : 0.f, ExpectedValues[Offset], 0.001f);
			}
			MatchCount += bMatches ? 1 : 0;
		}
		return MatchCount;
	}

	const TCHAR* const TruckSwitch = TEXT("UnloadStationTruck=");
	const TCHAR* const RefineryPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerEco/OpelBlitz_Ref/Ger_Refinery_Truck.Ger_Refinery_Truck_C");
	const TCHAR* const MetalDepotPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerEco/Opel_MetalVault/Ger_MetalVault_Truck.Ger_MetalVault_Truck_C");
	// A harvester that waits for a bay must wait near the station's waiting spot (the overflow point on single-bay
	// stations) and keep clear of the docked ones (hull centres).
	constexpr float MaxWaitSpotErrorCm = 550.f;
	constexpr float MinWaitClearanceCm = 450.f;
	// The HQ's third harvester starts this much further out than the first two, between them.
	constexpr float QueuedHarvesterExtraAheadCm = 1000.f;
	constexpr int32 MinQueuedHarvesterCargo = 60;
	// Single-bay runs: what the harvester with refused cargo carries; credited only at the second HQ, which stands
	// this far to the side of the tested truck (further from the harvesters than the tested truck).
	constexpr int32 RefusedHarvesterCargo = 100;
	constexpr float RerouteHQSideCm = 6500.f;
	const TCHAR* const HQPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");
	const TCHAR* const HarvesterPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Harvester/Ger_Harvester_PanzerIV.Ger_Harvester_PanzerIV_C");
	// -UnloadStationHarvester=PzI runs the test with the Panzer I harvester (the Intro mission's) instead.
	const TCHAR* const HarvesterSwitch = TEXT("UnloadStationHarvester=");
	const TCHAR* const PanzerIHarvesterPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer1/Ger_Harvester_Panzer1.Ger_Harvester_Panzer1_C");
	const FVector2D DefaultAnchor(16796.f, -15808.f);
	constexpr uint8 TestPlayer = 1;
	constexpr float StartDelaySeconds = 3.f;
	constexpr float StationTimeoutSeconds = 40.f;
	constexpr float HarvesterSetupSeconds = 3.f;
	constexpr float UnloadTimeoutSeconds = 200.f;
	constexpr float PackUpTimeoutSeconds = 120.f;
	// Harvesters start this far ahead of the HQ (building +X) and to either side.
	constexpr float HarvesterAheadCm = 2600.f;
	constexpr float HarvesterSideCm = 700.f;
	constexpr int32 RadixiteCargo = 450;
	constexpr int32 MetalCargo = 225;
	constexpr int32 PackUpCargo = 300;
	constexpr float MaxDockErrorCm = 120.f;
	constexpr float MaxDockYawErrorDeg = 12.f;
	constexpr int32 FramesToWriteLastCapture = 3;
	// Seconds into a single-bay unload's busy phase for extra frames (bars on the belt, bars landing in the bin).
	const TArray<float> MidUnloadCaptureSeconds = {6.f, 14.f, 24.f};
	const TArray<FB4HowitzerCameraView> Views = {
		{TEXT("bays"), FVector(2300.f, -1700.f, 1500.f), FVector(500.f, 0.f, 300.f), 50.f},
		{TEXT("bins"), FVector(600.f, -1500.f, 1100.f), FVector(-150.f, -260.f, 250.f), 50.f},
		{TEXT("top"), FVector(250.f, -60.f, 3000.f), FVector(250.f, -59.f, 0.f), 55.f}
	};
	const TArray<FB4HowitzerCameraView> RefineryViews = {
		{TEXT("crane"), FVector(1500.f, -1250.f, 1050.f), FVector(200.f, 0.f, 330.f), 50.f},
		{TEXT("side"), FVector(1250.f, 1550.f, 950.f), FVector(150.f, 150.f, 380.f), 50.f},
		{TEXT("top"), FVector(250.f, -100.f, 3000.f), FVector(250.f, -99.f, 0.f), 60.f}
	};
	// The test map's low sun lights the depot's -X side: the "sunlit" and "head" views look from there (apron and belt,
	// then the head pulley throwing bars into the bin).
	const TArray<FB4HowitzerCameraView> MetalDepotViews = {
		{TEXT("sunlit"), FVector(-1300.f, -750.f, 650.f), FVector(-22.f, -280.f, 250.f), 45.f},
		{TEXT("head"), FVector(-650.f, -260.f, 780.f), FVector(-70.f, -60.f, 300.f), 40.f},
		{TEXT("side"), FVector(1350.f, -300.f, 420.f), FVector(-20.f, -300.f, 250.f), 50.f},
		{TEXT("top"), FVector(-20.f, -450.f, 3000.f), FVector(-20.f, -449.f, 0.f), 60.f}
	};
}

bool UUnloadStationTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), UnloadStationTestPrivate::ValidateSwitch);
}

TStatId UUnloadStationTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UUnloadStationTestSubsystem, STATGROUP_Tickables);
}

void UUnloadStationTestSubsystem::Tick(const float DeltaTime)
{
	if (bM_IsExitPending)
	{
		TickExitPending();
		return;
	}
	const UWorld* World = GetWorld();
	if (M_Phase == EUnloadStationTestPhase::Inactive || not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	if (M_PhaseStartSeconds < 0.f)
	{
		M_PhaseStartSeconds = World->GetTimeSeconds();
		UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST started map=%s"), *World->GetName());
	}
	if (M_Phase == EUnloadStationTestPhase::BothBaysUnloading || M_Phase == EUnloadStationTestPhase::PackUpMidUnload)
	{
		TickCaptureSequence();
	}
	// Mission maps (e.g. Ger_IntroMission) pause the game for briefings and takeovers at any time.
	if (M_Phase != EUnloadStationTestPhase::WaitingForStart)
	{
		StartGameAndUnpause();
	}
	switch (M_Phase)
	{
	case EUnloadStationTestPhase::WaitingForStart:
		TickWaitingForStart();
		return;
	case EUnloadStationTestPhase::WaitingForStation:
		TickWaitingForStation();
		return;
	case EUnloadStationTestPhase::WaitingForHarvesters:
		TickWaitingForHarvesters();
		return;
	case EUnloadStationTestPhase::BothBaysUnloading:
		TickBothBaysUnloading();
		return;
	case EUnloadStationTestPhase::DivertToFreeBay:
		if (const AResourceUnloadStation* Station = M_Station.Get())
		{
			TickDivertToFreeBay(*Station);
		}
		return;
	case EUnloadStationTestPhase::RedockFromBay:
		if (const AResourceUnloadStation* Station = M_Station.Get())
		{
			TickRedockFromBay(*Station);
		}
		return;
	case EUnloadStationTestPhase::PackUpMidUnload:
		TickPackUpMidUnload();
		return;
	case EUnloadStationTestPhase::WaitingForPackUpResult:
		TickWaitingForPackUpResult();
		return;
	default:
		return;
	}
}

void UUnloadStationTestSubsystem::TickWaitingForStart()
{
	using namespace UnloadStationTestPrivate;
	StartGameAndUnpause();
	if (GetPhaseSeconds() < StartDelaySeconds)
	{
		return;
	}
	FString Truck;
	(void)FParse::Value(FCommandLine::Get(), TruckSwitch, Truck);
	M_StationKind = Truck.Equals(TEXT("Refinery"), ESearchCase::IgnoreCase)
		                ? EUnloadTestStation::Refinery
		                : Truck.Equals(TEXT("MetalDepot"), ESearchCase::IgnoreCase)
		                ? EUnloadTestStation::MetalDepot
		                : EUnloadTestStation::HQ;
	M_TrackedResource = M_StationKind == EUnloadTestStation::MetalDepot
		                    ? ERTSResourceType::Resource_Metal
		                    : ERTSResourceType::Resource_Radixite;
	M_RefusedResource = M_TrackedResource == ERTSResourceType::Resource_Metal
		                    ? ERTSResourceType::Resource_Radixite
		                    : ERTSResourceType::Resource_Metal;
	UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST truck=%s"),
	       M_StationKind == EUnloadTestStation::Refinery ? TEXT("Refinery")
	       : M_StationKind == EUnloadTestStation::MetalDepot ? TEXT("MetalDepot") : TEXT("HQ"));
	FString Capture;
	if (FParse::Value(FCommandLine::Get(), CaptureSwitch, Capture))
	{
		M_CaptureRig.Init(*GetWorld(), Capture);
	}
	(void)FParse::Value(FCommandLine::Get(), CaptureEverySwitch, M_CaptureEverySeconds);
	bM_UseFastUnloadKit = FParse::Param(FCommandLine::Get(), FastUnloadKitSwitch);
	if (bM_UseFastUnloadKit)
	{
		ResearchFastUnloadKit();
	}
	if (URTSGameInstance* const GameInstance = FRTS_Statics::GetRTSGameInstance(this))
	{
		GameInstance->SetPlayerTeamColor(TestTeamColor);
	}
	SpawnHQ();
	Check(M_HQ.IsValid(), TEXT("hq_spawned"));
	if (not M_HQ.IsValid())
	{
		Finish();
		return;
	}
	EnterPhase(EUnloadStationTestPhase::WaitingForStation);
}

void UUnloadStationTestSubsystem::SpawnHQ()
{
	using namespace UnloadStationTestPrivate;
	UWorld* World = GetWorld();
	FVector2D Anchor = DefaultAnchor;
	FString AnchorText;
	// Not stopping on separators: the value itself is "X,Y".
	if (FParse::Value(FCommandLine::Get(), AnchorSwitch, AnchorText, /*bShouldStopOnSeparator=*/false))
	{
		FString X, Y;
		if (AnchorText.Split(TEXT(","), &X, &Y))
		{
			Anchor = FVector2D(FCString::Atof(*X), FCString::Atof(*Y));
		}
	}
	const TCHAR* const TruckPath = M_StationKind == EUnloadTestStation::Refinery
		                               ? RefineryPath
		                               : M_StationKind == EUnloadTestStation::MetalDepot
		                               ? MetalDepotPath
		                               : HQPath;
	UClass* HQClass = LoadClass<ANomadicVehicle>(nullptr, TruckPath);
	FVector Ground;
	if (not IsValid(World) || not IsValid(HQClass)
		|| not GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(Anchor, 0.f), Ground))
	{
		return;
	}
	M_Anchor = Ground;
	M_HQ = SpawnUnpackedTruck(TruckPath, Ground);
	if (not GetIsSingleBay())
	{
		return;
	}
	FVector RerouteGround;
	if (GlobalAbilityHelpers::TryFindGroundLocation(this, Ground + FVector(0.f, RerouteHQSideCm, 0.f), RerouteGround))
	{
		M_RerouteHQ = SpawnUnpackedTruck(HQPath, RerouteGround);
	}
	Check(M_RerouteHQ.IsValid(), TEXT("reroute_hq_spawned"));
}

ANomadicVehicle* UUnloadStationTestSubsystem::SpawnUnpackedTruck(const TCHAR* TruckPath, const FVector& Location) const
{
	UWorld* World = GetWorld();
	UClass* TruckClass = LoadClass<ANomadicVehicle>(nullptr, TruckPath);
	if (not IsValid(World) || not IsValid(TruckClass))
	{
		return nullptr;
	}
	// On the ground: it starts converted to a building, so it never drops onto the terrain like a driving truck.
	const FTransform SpawnTransform(FRotator::ZeroRotator, Location);
	ANomadicVehicle* Truck = World->SpawnActorDeferred<ANomadicVehicle>(
		TruckClass, SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Truck))
	{
		return nullptr;
	}
	// Protected Blueprint setting; set through reflection like a level-placed, already unpacked HQ.
	if (const FBoolProperty* StartAsBuilding = FindFProperty<FBoolProperty>(
		ANomadicVehicle::StaticClass(), TEXT("bStartAsConvertedToBuilding")))
	{
		StartAsBuilding->SetPropertyValue_InContainer(Truck, true);
	}
	Truck->FinishSpawning(SpawnTransform);
	return Truck;
}

void UUnloadStationTestSubsystem::TickWaitingForStation()
{
	using namespace UnloadStationTestPrivate;
	StartGameAndUnpause();
	// Unattended runs never draw the truck, so its deploy montage never ends on its own.
	if (M_HQ.IsValid())
	{
		M_HQ->ShippingTest_ForceFinishConversionToBuilding();
	}
	if (M_RerouteHQ.IsValid())
	{
		M_RerouteHQ->ShippingTest_ForceFinishConversionToBuilding();
		M_RerouteStation = FindStation(M_RerouteHQ.Get());
	}
	const bool bRerouteStationReady = not M_RerouteHQ.IsValid()
		|| (M_RerouteStation.IsValid() && M_RerouteStation->GetBayCount() > 0);
	AResourceUnloadStation* Station = FindStation(M_HQ.Get());
	if (not IsValid(Station) || Station->GetBayCount() == 0 || not bRerouteStationReady)
	{
		if (GetPhaseSeconds() > StationTimeoutSeconds)
		{
			const int32 NomadStatus = M_HQ.IsValid() ? static_cast<int32>(M_HQ->GetNomadicStatus()) : -1;
			Check(false, TEXT("station_spawned"), FString::Printf(
				      TEXT("no AResourceUnloadStation on the unpacked HQ (station=%d nomad_status=%d)"),
				      IsValid(Station) ? 1 : 0, NomadStatus));
			Finish();
		}
		return;
	}
	M_Station = Station;
	Check(Station->GetBayCount() == (GetIsSingleBay() ? 1 : 2), TEXT("station_bay_count"),
	      FString::FromInt(Station->GetBayCount()));
	const UResourceDropOff* DropOff = M_HQ.IsValid() ? M_HQ->GetResourceDropOff() : nullptr;
	Check(IsValid(DropOff) && DropOff->GetUnloadStation() == Station, TEXT("dropoff_knows_station"));
	const bool bIsPlayerBuilding = FRTS_TeamColor::ResolveOwner(M_HQ.Get()) == 1;
	int32 MeshCount = 0;
	const int32 ColouredCount = CountMeshesWithTeamColor(
		*Station, bIsPlayerBuilding ? TestTeamColor : FLinearColor::Transparent, MeshCount);
	Check(bIsPlayerBuilding && MeshCount > 1 && ColouredCount == MeshCount, TEXT("station_wears_team_color"),
	      FString::Printf(TEXT("player_building=%d meshes=%d/%d"), bIsPlayerBuilding ? 1 : 0, ColouredCount, MeshCount));
	// Another player's building: the station must drop the colour, and wear it again when it comes back.
	if (const URTSComponent* const OwnerComponent = M_HQ->FindComponentByClass<URTSComponent>())
	{
		FRTS_TeamColor::RefreshTeamColorForOwningPlayer(Station, 2);
		const int32 ClearedCount = CountMeshesWithTeamColor(*Station, FLinearColor::Transparent, MeshCount);
		Check(ClearedCount == MeshCount, TEXT("station_clears_other_players_color"),
		      FString::Printf(TEXT("meshes=%d/%d"), ClearedCount, MeshCount));
		OwnerComponent->OnOwningPlayerChanged.Broadcast(1, 1);
		const int32 RestoredCount = CountMeshesWithTeamColor(*Station, TestTeamColor, MeshCount);
		Check(RestoredCount == MeshCount, TEXT("station_follows_owner_change"),
		      FString::Printf(TEXT("meshes=%d/%d"), RestoredCount, MeshCount));
	}
	if (IsValid(DropOff))
	{
		CheckCargoAcceptance(*Station, *DropOff);
	}
	EmptyStores();
	const FVector Forward = M_HQ->GetActorForwardVector();
	const FVector Right = M_HQ->GetActorRightVector();
	// -UnloadStationAhead=<cm> starts the harvesters further out, e.g. down a hill below the HQ.
	float AheadCm = HarvesterAheadCm;
	(void)FParse::Value(FCommandLine::Get(), TEXT("UnloadStationAhead="), AheadCm);
	const FVector Base = M_HQ->GetActorLocation() + Forward * AheadCm;
	TArray<FVector> SpawnLocations = {Base - Right * HarvesterSideCm, Base + Right * HarvesterSideCm};
	if (not GetIsSingleBay())
	{
		// The HQ has two bays: a third harvester has to queue.
		SpawnLocations.Add(Base + Forward * QueuedHarvesterExtraAheadCm);
	}
	for (const FVector& SpawnLocation : SpawnLocations)
	{
		FUnloadTestHarvester TestHarvester;
		TestHarvester.Actor = SpawnHarvester(SpawnLocation);
		TestHarvester.Harvester = TestHarvester.Actor.IsValid()
			                          ? TestHarvester.Actor->FindComponentByClass<UHarvester>()
			                          : nullptr;
		M_Harvesters.Add(TestHarvester);
	}
	if (GetIsSingleBay())
	{
		// Behind the other two, out of their way: it has no drop-off to drive to.
		M_RefusedHarvester.Actor = SpawnHarvester(Base + Forward * QueuedHarvesterExtraAheadCm);
		M_RefusedHarvester.Harvester = M_RefusedHarvester.Actor.IsValid()
			                               ? M_RefusedHarvester.Actor->FindComponentByClass<UHarvester>()
			                               : nullptr;
		Check(M_RefusedHarvester.Harvester.IsValid(), TEXT("refused_cargo_harvester_spawned"));
	}
	// Heights matter: a harvester coming up from below the station must still find the bay approach.
	Check(not M_Harvesters.ContainsByPredicate([](const FUnloadTestHarvester& Each) { return not Each.Harvester.IsValid(); }),
	      TEXT("harvesters_spawned"),
	      FString::Printf(TEXT("hq_z=%.0f harvester_z=%.0f,%.0f"), M_HQ->GetActorLocation().Z,
	                      M_Harvesters[0].Actor.IsValid() ? M_Harvesters[0].Actor->GetActorLocation().Z : 0.f,
	                      M_Harvesters[1].Actor.IsValid() ? M_Harvesters[1].Actor->GetActorLocation().Z : 0.f));
	EnterPhase(EUnloadStationTestPhase::WaitingForHarvesters);
}

AResourceUnloadStation* UUnloadStationTestSubsystem::FindStation(const ANomadicVehicle* Truck) const
{
	if (not IsValid(Truck))
	{
		return nullptr;
	}
	for (TActorIterator<AResourceUnloadStation> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && It->GetAttachParentActor() == Truck)
		{
			return *It;
		}
	}
	return nullptr;
}

AActor* UUnloadStationTestSubsystem::SpawnHarvester(const FVector& Location) const
{
	using namespace UnloadStationTestPrivate;
	UWorld* World = GetWorld();
	FString HarvesterKind;
	(void)FParse::Value(FCommandLine::Get(), HarvesterSwitch, HarvesterKind);
	const bool bUsePanzerI = HarvesterKind.Equals(TEXT("PzI"), ESearchCase::IgnoreCase);
	UClass* HarvesterClass = LoadClass<AActor>(nullptr, bUsePanzerI ? PanzerIHarvesterPath : HarvesterPath);
	FVector Ground;
	if (not IsValid(World) || not IsValid(HarvesterClass)
		|| not GlobalAbilityHelpers::TryFindGroundLocation(this, Location, Ground))
	{
		return nullptr;
	}
	// Facing the HQ, as a harvester coming back from the field would.
	const FTransform SpawnTransform(FRotator(0.f, M_HQ->GetActorRotation().Yaw + 180.f, 0.f),
	                                Ground + FVector(0.f, 0.f, 150.f));
	return FRTSUnitOwnerSpawning::SpawnUnitForPlayer(*World, HarvesterClass, SpawnTransform, TestPlayer);
}

void UUnloadStationTestSubsystem::TickWaitingForHarvesters()
{
	using namespace UnloadStationTestPrivate;
	if (GetPhaseSeconds() < HarvesterSetupSeconds)
	{
		return;
	}
	M_StoredRadixiteBefore = GetStored(ERTSResourceType::Resource_Radixite);
	M_StoredMetalBefore = GetStored(ERTSResourceType::Resource_Metal);
	M_LastStoredRadixite = GetStored(M_TrackedResource);
	if (GetIsSingleBay())
	{
		// Both carry the station's one resource; keep the pair within what the store can take.
		const UResourceDropOff* DropOff = M_HQ.IsValid() ? M_HQ->GetResourceDropOff() : nullptr;
		const int32 Room = IsValid(DropOff) ? DropOff->GetDropOffCapacity(M_TrackedResource) : 0;
		const int32 FullCargo = M_TrackedResource == ERTSResourceType::Resource_Metal ? MetalCargo : RadixiteCargo;
		M_SingleBayCargoEach = FMath::Min(FullCargo, Room / 2);
		Check(M_SingleBayCargoEach >= 60, TEXT("store_has_room"),
		      FString::Printf(TEXT("room=%d each=%d"), Room, M_SingleBayCargoEach));
		BlockRerouteHQForTrackedCargo();
		OrderReturnCargo(M_Harvesters[0], M_TrackedResource, M_SingleBayCargoEach);
		OrderReturnCargo(M_Harvesters[1], M_TrackedResource, M_SingleBayCargoEach);
		if (M_RefusedHarvester.Harvester.IsValid())
		{
			M_RerouteStoredBefore = GetRerouteStored();
			OrderReturnCargo(M_RefusedHarvester, M_RefusedResource, RefusedHarvesterCargo);
		}
		EnterPhase(EUnloadStationTestPhase::BothBaysUnloading);
		return;
	}
	const UResourceDropOff* DropOff = M_HQ.IsValid() ? M_HQ->GetResourceDropOff() : nullptr;
	const int32 RadixiteRoom = IsValid(DropOff) ? DropOff->GetDropOffCapacity(ERTSResourceType::Resource_Radixite) : 0;
	if (M_StationKind == EUnloadTestStation::Refinery)
	{
		// Radixite only: three loads must fit the refinery's store.
		M_FirstBayCargo = FMath::Min(RadixiteCargo, RadixiteRoom / 3);
		M_SecondBayResource = ERTSResourceType::Resource_Radixite;
		M_SecondBayCargo = M_FirstBayCargo;
		M_QueuedHarvesterCargo = FMath::Min(M_FirstBayCargo, RadixiteRoom - 2 * M_FirstBayCargo);
	}
	else
	{
		M_FirstBayCargo = RadixiteCargo;
		M_SecondBayResource = ERTSResourceType::Resource_Metal;
		M_SecondBayCargo = MetalCargo;
		M_QueuedHarvesterCargo = FMath::Min(RadixiteCargo, RadixiteRoom - RadixiteCargo);
	}
	Check(M_QueuedHarvesterCargo >= MinQueuedHarvesterCargo, TEXT("store_has_room_for_queued_harvester"),
	      FString::Printf(TEXT("room=%d queued_cargo=%d"), RadixiteRoom, M_QueuedHarvesterCargo));
	OrderReturnCargo(M_Harvesters[0], ERTSResourceType::Resource_Radixite, M_FirstBayCargo);
	OrderReturnCargo(M_Harvesters[1], M_SecondBayResource, M_SecondBayCargo);
	EnterPhase(EUnloadStationTestPhase::BothBaysUnloading);
}

void UUnloadStationTestSubsystem::OrderReturnCargo(FUnloadTestHarvester& TestHarvester,
                                                   const ERTSResourceType Resource, const int32 Amount)
{
	UHarvester* Harvester = TestHarvester.Harvester.Get();
	ICommands* Commands = Cast<ICommands>(TestHarvester.Actor.Get());
	if (not IsValid(Harvester) || Commands == nullptr)
	{
		Check(false, TEXT("harvester_ready_for_order"));
		return;
	}
	Harvester->MapTest_SetCargo(Resource, Amount);
	TestHarvester.Resource = Resource;
	TestHarvester.StartCargo = GetCargo(TestHarvester);
	TestHarvester.bWasDocked = false;
	TestHarvester.bFinished = false;
	TestHarvester.bReturnOrdered = true;
	Check(TestHarvester.StartCargo == Amount, TEXT("harvester_cargo_set"),
	      FString::Printf(TEXT("%s=%d"), *Global_GetResourceTypeAsString(Resource), TestHarvester.StartCargo));
	const ECommandQueueError Error = Commands->ReturnCargo(true);
	Check(Error == ECommandQueueError::NoError, TEXT("return_cargo_ordered"));
}

void UUnloadStationTestSubsystem::TrackHarvester(FUnloadTestHarvester& TestHarvester, AResourceUnloadStation& Station)
{
	const UHarvester* Harvester = TestHarvester.Harvester.Get();
	if (not IsValid(Harvester) || TestHarvester.bFinished)
	{
		return;
	}
	const EHarvesterAIAction Status = Harvester->MapTest_GetHarvestStatus();
	if (static_cast<uint8>(Status) != TestHarvester.LastLoggedStatus && TestHarvester.Actor.IsValid())
	{
		if (TestHarvester.LastLoggedStatus == static_cast<uint8>(EHarvesterAIAction::WaitForUnloadBay))
		{
			TestHarvester.WaitEndedPhaseSeconds = GetPhaseSeconds();
		}
		// The route into the bay, step by step: shows where a slow dock waits (approach, reverse, guided slide).
		int32 PreviewBay = INDEX_NONE;
		const AResourceUnloadStation* PreviewStation = Harvester->GetUnloadPreviewStation(PreviewBay);
		if (Status == EHarvesterAIAction::MoveToUnloadBayApproach || Status == EHarvesterAIAction::ReverseIntoUnloadBay)
		{
			Check(PreviewStation == &Station && Station.GetBayHarvester(PreviewBay) == Harvester,
			      TEXT("preview_targets_claimed_bay"));
		}
		if (Status == EHarvesterAIAction::CraneUnloading || Harvester->GetIsDrivingInToUnloadStation(Station))
		{
			Check(PreviewStation == nullptr && PreviewBay == INDEX_NONE, TEXT("no_preview_inbound_or_docked"));
		}
		TestHarvester.LastLoggedStatus = static_cast<uint8>(Status);
		const FVector Location = TestHarvester.Actor->GetActorLocation();
		UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST status harvester=%s status=%s at=(%.0f,%.0f) t=%.1f"),
		       *TestHarvester.Actor->GetName(), *GetStringHarvesterAIStatus(Status), Location.X, Location.Y,
		       GetPhaseSeconds());
	}
	// Queued only: the same status covers the drive in from afar, before the harvester may claim anything.
	if (Status == EHarvesterAIAction::WaitForUnloadBay && Harvester->MapTest_GetUnloadQueueSlot() != INDEX_NONE
		&& TestHarvester.Actor.IsValid())
	{
		TestHarvester.bSawWaitingForBay = true;
		TestHarvester.WaitLocation = TestHarvester.Actor->GetActorLocation();
		TestHarvester.bCargoKeptWhileWaiting &= GetCargo(TestHarvester) == TestHarvester.StartCargo;
		if (not TestHarvester.bQueueReorderChecked)
		{
			TestHarvester.bQueueReorderChecked = true;
			CheckReturnCargoKeepsQueuePlace(TestHarvester, Station);
		}
		// The dump spot matters where the harvester stands while it waits: at its slot (slot 0 is the single-bay
		// stations' drop-off point itself).
		constexpr float AtSlotCm = 500.f;
		const FVector SlotLocation = Station.GetWaitingLocation(Harvester->MapTest_GetUnloadQueueSlot());
		if (not TestHarvester.bQueueDumpSpotChecked
			&& FVector::Dist2D(TestHarvester.Actor->GetActorLocation(), SlotLocation) <= AtSlotCm)
		{
			TestHarvester.bQueueDumpSpotChecked = true;
			CheckQueueDumpPackSpot(TestHarvester, Station);
		}
	}
	if (Status == EHarvesterAIAction::CraneUnloading && not TestHarvester.bWasDocked)
	{
		TestHarvester.bWasDocked = true;
		for (int32 BayIndex = 0; BayIndex < Station.GetBayCount(); ++BayIndex)
		{
			if (Station.GetBayHarvester(BayIndex) != Harvester)
			{
				continue;
			}
			// Against the station's own dock transform: the cargo socket over the pick point on the cranes, the rear
			// bumper on it at the depot.
			FTransform Dock;
			if (not Station.GetDockTransform(BayIndex, *Harvester, Dock))
			{
				continue;
			}
			TestHarvester.DockErrorCm = FVector::Dist2D(Dock.GetLocation(), TestHarvester.Actor->GetActorLocation());
			TestHarvester.DockYawErrorDeg = FMath::Abs(FMath::FindDeltaAngleDegrees(
				TestHarvester.Actor->GetActorRotation().Yaw, Dock.Rotator().Yaw));
			TestHarvester.DockedLocation = TestHarvester.Actor->GetActorLocation();
			TestHarvester.DockedPhaseSeconds = GetPhaseSeconds();
			TestHarvester.DockedWorldSeconds = GetWorld()->GetTimeSeconds();
			TestHarvester.DockTimeFraction = Station.GetUnloadTimeFraction(*Harvester);
			UE_LOG(LogRTSUnloadStationTest, Display,
			       TEXT("RTS_UNLOAD_TEST docked harvester=%s bay=%d dock_error_cm=%.0f yaw_error=%.1f t=%.1f "
				       "time_fraction=%.3f"),
			       *TestHarvester.Actor->GetName(), BayIndex, TestHarvester.DockErrorCm,
			       TestHarvester.DockYawErrorDeg, GetPhaseSeconds(), TestHarvester.DockTimeFraction);
		}
		if (M_Phase == EUnloadStationTestPhase::BothBaysUnloading)
		{
			QueueMoveAfterUnload(TestHarvester);
		}
	}
	TrackDockDrift(TestHarvester, Status);
	if (Status == EHarvesterAIAction::CraneUnloading)
	{
		float Fill = 0.f;
		if (Harvester->MapTest_GetUnloadProgress(Fill))
		{
			TestHarvester.bSawProgressShown = true;
			TestHarvester.bProgressWentDown |= Fill + KINDA_SMALL_NUMBER < TestHarvester.LastProgressFill;
			TestHarvester.LastProgressFill = Fill;
			TestHarvester.MaxProgressFill = FMath::Max(TestHarvester.MaxProgressFill, Fill);
			const UHealthComponent* HealthComponent = TestHarvester.Actor.IsValid()
				                                          ? TestHarvester.Actor->FindComponentByClass<UHealthComponent>()
				                                          : nullptr;
			const ESlateVisibility BarVisibility = IsValid(HealthComponent)
				                                       ? HealthComponent->GetHealthBarVisibility()
				                                       : ESlateVisibility::Hidden;
			TestHarvester.bSawHealthBarHiddenWhileUnloading |= BarVisibility == ESlateVisibility::Hidden
				|| BarVisibility == ESlateVisibility::Collapsed;
		}
	}
	// Every harvester empties through a bay: the one that found the bays taken waits and docks later.
	if (TestHarvester.bWasDocked && GetCargo(TestHarvester) == 0
		&& Status != EHarvesterAIAction::CraneUnloading)
	{
		TestHarvester.bFinished = true;
		TestHarvester.FinishedWorldSeconds = GetWorld()->GetTimeSeconds();
		TestHarvester.FinishedLocation = TestHarvester.Actor.IsValid()
			                                 ? TestHarvester.Actor->GetActorLocation()
			                                 : FVector::ZeroVector;
		UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST unloaded harvester=%s t=%.1f status=%s"),
		       *TestHarvester.Actor->GetName(), GetPhaseSeconds(), *GetStringHarvesterAIStatus(Status));
		if (TestHarvester.bMoveQueued)
		{
			CheckQueuedMoveAndClearBay(TestHarvester);
		}
		float FillAfter = 0.f;
		TestHarvester.bProgressHiddenAfterUnload = not Harvester->MapTest_GetUnloadProgress(FillAfter);
	}
}

void UUnloadStationTestSubsystem::TickBothBaysUnloading()
{
	using namespace UnloadStationTestPrivate;
	AResourceUnloadStation* Station = M_Station.Get();
	if (not IsValid(Station))
	{
		Check(false, TEXT("station_alive_while_unloading"));
		Finish();
		return;
	}
	for (FUnloadTestHarvester& TestHarvester : M_Harvesters)
	{
		TrackHarvester(TestHarvester, *Station);
	}
	if (GetIsSingleBay())
	{
		TickSingleBayUnloadResults(*Station);
		return;
	}
	TickRigGeometry(*Station);
	TickOrderQueuedHarvester(*Station);
	bM_SawBothDocked |= Station->GetIsBayDocked(0) && Station->GetIsBayDocked(1);
	const bool bBothBusy = Station->GetTrolleyPhase(0) != EUnloadTrolleyPhase::Idle
		&& Station->GetTrolleyPhase(1) != EUnloadTrolleyPhase::Idle;
	bM_SawBothTrolleysBusy |= bBothBusy;
	if (bBothBusy && not bM_CapturedBusy && Station->GetTrolleyPhase(0) == EUnloadTrolleyPhase::MovingToBin)
	{
		bM_CapturedBusy = true;
		CaptureViews(TEXT("both_working"));
	}
	const int32 StoredRadixite = GetStored(ERTSResourceType::Resource_Radixite);
	if (StoredRadixite != M_LastStoredRadixite)
	{
		++M_RadixiteStoreChanges;
		M_LastStoredRadixite = StoredRadixite;
	}
	const bool bAllFinished = not M_Harvesters.ContainsByPredicate([](const FUnloadTestHarvester& Each)
	{
		return not Each.bFinished;
	});
	if (not bAllFinished && GetPhaseSeconds() < UnloadTimeoutSeconds)
	{
		return;
	}
	for (const FUnloadTestHarvester& TestHarvester : M_Harvesters)
	{
		const FString Name = TestHarvester.Actor.IsValid() ? TestHarvester.Actor->GetName() : TEXT("none");
		Check(TestHarvester.bWasDocked, TEXT("harvester_docked"), Name);
		Check(TestHarvester.bFinished, TEXT("harvester_unloaded"),
		      FString::Printf(TEXT("%s cargo_left=%d"), *Name, GetCargo(TestHarvester)));
		Check(TestHarvester.DockErrorCm >= 0.f && TestHarvester.DockErrorCm <= MaxDockErrorCm,
		      TEXT("dock_cargo_over_pick_point"), FString::Printf(TEXT("%s error_cm=%.0f"), *Name, TestHarvester.DockErrorCm));
		Check(TestHarvester.DockYawErrorDeg >= 0.f && TestHarvester.DockYawErrorDeg <= MaxDockYawErrorDeg,
		      TEXT("dock_faces_away_from_hq"), FString::Printf(TEXT("%s yaw_error=%.1f"), *Name, TestHarvester.DockYawErrorDeg));
	}
	Check(bM_SawBothDocked, TEXT("both_bays_docked_at_once"));
	Check(bM_SawBothTrolleysBusy, TEXT("both_trolleys_worked_at_once"));
	const int32 RadixiteGain = GetStored(ERTSResourceType::Resource_Radixite) - M_StoredRadixiteBefore;
	const int32 MetalGain = GetStored(ERTSResourceType::Resource_Metal) - M_StoredMetalBefore;
	const bool bSecondIsMetal = M_SecondBayResource == ERTSResourceType::Resource_Metal;
	const int32 ExpectedRadixite = M_FirstBayCargo + (bSecondIsMetal ? 0 : M_SecondBayCargo) + M_QueuedHarvesterCargo;
	Check(RadixiteGain == ExpectedRadixite, TEXT("radixite_credited_exactly"),
	      FString::Printf(TEXT("gain=%d expected=%d"), RadixiteGain, ExpectedRadixite));
	Check(MetalGain == (bSecondIsMetal ? M_SecondBayCargo : 0), TEXT("metal_credited_exactly"),
	      FString::Printf(TEXT("gain=%d"), MetalGain));
	Check(M_RadixiteStoreChanges >= 3, TEXT("radixite_arrived_in_chunks"),
	      FString::Printf(TEXT("store_changes=%d"), M_RadixiteStoreChanges));
	Check(not Station->GetBayHarvester(0) && not Station->GetBayHarvester(1), TEXT("bays_released"));
	CheckQueuedMoveResults();
	CheckUnloadProgressResults();
	CheckRigGeometryResults();
	CheckQueuedHarvesterResults(*Station, 1);
	CaptureViews(TEXT("after_unload"));

	// The queued harvester goes, so a trip of its own cannot count in the pack-up case.
	if (AActor* QueuedHarvester = M_Harvesters.IsValidIndex(2) ? M_Harvesters[2].Actor.Get() : nullptr)
	{
		QueuedHarvester->Destroy();
	}
	// Third trip, for the pack-up case: the radixite harvester goes again.
	EmptyStores();
	M_PackUpStoredBefore = GetStored(ERTSResourceType::Resource_Radixite);
	OrderReturnCargo(M_Harvesters[0], ERTSResourceType::Resource_Radixite, PackUpCargo);
	M_PackUpCargoBefore = GetCargo(M_Harvesters[0]);
	EnterPhase(EUnloadStationTestPhase::PackUpMidUnload);
}

void UUnloadStationTestSubsystem::TickSingleBayUnloadResults(AResourceUnloadStation& Station)
{
	using namespace UnloadStationTestPrivate;
	bM_SawCraneBusy |= Station.GetTrolleyPhase(0) != EUnloadTrolleyPhase::Idle;
	TickRefusedHarvester(Station);
	TickSingleBayCaptures(Station);
	TickRigGeometry(Station);
	const int32 StoredRadixite = GetStored(M_TrackedResource);
	if (StoredRadixite != M_LastStoredRadixite)
	{
		++M_RadixiteStoreChanges;
		M_LastStoredRadixite = StoredRadixite;
	}
	// The refused harvester unloads at the second HQ; wait until its cargo is gone too.
	const bool bRefusedDone = not M_RefusedHarvester.Harvester.IsValid() || GetCargo(M_RefusedHarvester) == 0;
	const bool bAllFinished = M_Harvesters[0].bFinished && M_Harvesters[1].bFinished && bRefusedDone;
	if (not bAllFinished && GetPhaseSeconds() < UnloadTimeoutSeconds)
	{
		return;
	}
	int32 DockedCount = 0;
	for (int32 Index = 0; Index < M_Harvesters.Num(); ++Index)
	{
		const FUnloadTestHarvester& TestHarvester = M_Harvesters[Index];
		const FString Name = TestHarvester.Actor.IsValid() ? TestHarvester.Actor->GetName() : TEXT("none");
		Check(TestHarvester.bFinished, TEXT("harvester_unloaded"),
		      FString::Printf(TEXT("%s cargo_left=%d docked=%d"), *Name, GetCargo(TestHarvester),
		                      TestHarvester.bWasDocked ? 1 : 0));
		if (not TestHarvester.bWasDocked)
		{
			continue;
		}
		++DockedCount;
		Check(TestHarvester.DockErrorCm >= 0.f && TestHarvester.DockErrorCm <= MaxDockErrorCm,
		      TEXT("dock_cargo_over_pick_point"),
		      FString::Printf(TEXT("%s error_cm=%.0f"), *Name, TestHarvester.DockErrorCm));
		Check(TestHarvester.DockYawErrorDeg >= 0.f && TestHarvester.DockYawErrorDeg <= MaxDockYawErrorDeg,
		      TEXT("dock_faces_bay_yaw"),
		      FString::Printf(TEXT("%s yaw_error=%.1f"), *Name, TestHarvester.DockYawErrorDeg));
	}
	Check(DockedCount == 2, TEXT("both_harvesters_docked"), FString::Printf(TEXT("docked=%d"), DockedCount));
	Check(bM_SawCraneBusy, TEXT("station_rig_worked"));
	FVector OverflowPoint = FVector::ZeroVector;
	Check(Station.GetOverflowDropOffLocation(OverflowPoint), TEXT("station_has_overflow_point"));
	CheckQueuedHarvesterResults(Station, 1);
	CheckRefusedHarvesterResults();
	const int32 StoredBefore = M_TrackedResource == ERTSResourceType::Resource_Metal
		                           ? M_StoredMetalBefore
		                           : M_StoredRadixiteBefore;
	const int32 Gain = GetStored(M_TrackedResource) - StoredBefore;
	Check(Gain == 2 * M_SingleBayCargoEach, TEXT("cargo_credited_exactly"),
	      FString::Printf(TEXT("%s gain=%d expected=%d"), *Global_GetResourceTypeAsString(M_TrackedResource), Gain,
	                      2 * M_SingleBayCargoEach));
	// Three (crane) or four (elevator) chunks per harvester.
	Check(M_RadixiteStoreChanges >= 6, TEXT("cargo_arrived_in_chunks"),
	      FString::Printf(TEXT("store_changes=%d"), M_RadixiteStoreChanges));
	Check(not Station.GetBayHarvester(0), TEXT("bay_released"));
	CheckQueuedMoveResults();
	CheckUnloadProgressResults();
	CheckRigGeometryResults();
	CaptureViews(TEXT("after_unload"));
	StartDivertTrip();
}

void UUnloadStationTestSubsystem::StartSingleBayPackUpTrip()
{
	// Second trip of one harvester, for the pack-up case. The other one goes, so its deliveries cannot count, and so
	// does the second HQ: the pack-up trip must find no other drop-off. The harvester that unloaded at the second HQ on
	// the divert trip goes: the other one still stands in the tested station's bay (going, it frees the bay).
	using namespace UnloadStationTestPrivate;
	M_PackUpHarvesterIndex = M_DivertDockedAtStation.IsValidIndex(0) && M_DivertDockedAtStation[0] ? 1 : 0;
	if (AActor* Other = M_Harvesters[1 - M_PackUpHarvesterIndex].Actor.Get())
	{
		Other->Destroy();
	}
	if (ANomadicVehicle* RerouteHQ = M_RerouteHQ.Get())
	{
		if (UResourceDropOff* RerouteDropOff = RerouteHQ->GetResourceDropOff())
		{
			RerouteDropOff->SetIsDropOffActive(false);
		}
		RerouteHQ->Destroy();
	}
	EmptyStores();
	M_PackUpStoredBefore = GetStored(M_TrackedResource);
	OrderReturnCargo(M_Harvesters[M_PackUpHarvesterIndex], M_TrackedResource,
	                 FMath::Min(PackUpCargo, M_SingleBayCargoEach));
	M_PackUpCargoBefore = GetCargo(M_Harvesters[M_PackUpHarvesterIndex]);
	EnterPhase(EUnloadStationTestPhase::PackUpMidUnload);
}

void UUnloadStationTestSubsystem::InterruptUnloadAndReturn(const AResourceUnloadStation& Station, const int32 Bay)
{
	const FUnloadTestHarvester& Truck = M_Harvesters[M_PackUpHarvesterIndex];
	ICommands* Commands = Cast<ICommands>(Truck.Actor.Get());
	const UHarvester* Harvester = Truck.Harvester.Get();
	if (Commands == nullptr || not IsValid(Harvester))
	{
		Check(false, TEXT("harvester_ready_to_interrupt"));
		Finish();
		return;
	}
	const int32 Cargo = GetCargo(Truck);
	const int32 Stored = GetStored(M_TrackedResource);
	const FVector Target = Truck.Actor->GetActorLocation()
		+ Truck.Actor->GetActorForwardVector().GetSafeNormal2D() * UnloadStationTestPrivate::MoveDistanceCm;
	const ECommandQueueError Error = Commands->MoveToLocation(Target, true, FRotator::ZeroRotator);
	Check(Error == ECommandQueueError::NoError && Commands->GetActiveCommandID() == EAbilityID::IdMove,
	      TEXT("move_interrupts_unload"));
	Check(Station.GetBayHarvester(Bay) == nullptr, TEXT("interrupt_releases_bay"));
	float Fill = 0.f;
	Check(not Harvester->MapTest_GetUnloadProgress(Fill), TEXT("interrupt_hides_progress"));
	Check(Cargo > 0 && GetCargo(Truck) == Cargo && GetStored(M_TrackedResource) == Stored,
	      TEXT("interrupt_preserves_remaining_cargo"));

	// Drive away before returning with the same cargo for the pack-up check.
	bM_InterruptedUnload = true;
	bM_HasPackUpBaseline = false;
	Check(Commands->ReturnCargo(false) == ECommandQueueError::NoError, TEXT("return_after_move_queued"));
}

void UUnloadStationTestSubsystem::TickPackUpMidUnload()
{
	using namespace UnloadStationTestPrivate;
	AResourceUnloadStation* Station = M_Station.Get();
	if (not IsValid(Station) || not M_HQ.IsValid())
	{
		Check(false, TEXT("station_alive_before_pack_up"));
		Finish();
		return;
	}
	const UHarvester* Harvester = M_Harvesters[M_PackUpHarvesterIndex].Harvester.Get();
	int32 Bay = INDEX_NONE;
	for (int32 BayIndex = 0; BayIndex < Station->GetBayCount(); ++BayIndex)
	{
		Bay = Station->GetBayHarvester(BayIndex) == Harvester ? BayIndex : Bay;
	}
	if (Bay != INDEX_NONE && Station->GetIsBayDocked(Bay) && not bM_HasPackUpBaseline)
	{
		bM_HasPackUpBaseline = true;
		M_PackUpCargoBefore = GetCargo(M_Harvesters[M_PackUpHarvesterIndex]);
		M_PackUpStoredBefore = GetStored(M_TrackedResource);
	}
	// Pack up while the second load hangs in the air, after one load has already landed.
	const bool bLoadInAir = Bay != INDEX_NONE && Station->GetTrolleyPhase(Bay) == EUnloadTrolleyPhase::MovingToBin;
	const bool bOneLanded = bM_HasPackUpBaseline
		&& GetStored(M_TrackedResource) > M_PackUpStoredBefore;
	if (bLoadInAir && bOneLanded)
	{
		if (not bM_InterruptedUnload)
		{
			InterruptUnloadAndReturn(*Station, Bay);
			return;
		}
		CaptureViews(TEXT("pack_up_moment"));
		ICommands* HQCommands = Cast<ICommands>(M_HQ.Get());
		const ECommandQueueError Error = HQCommands ? HQCommands->ConvertToVehicle(true) : ECommandQueueError::CommandDataInvalid;
		Check(Error == ECommandQueueError::NoError, TEXT("hq_pack_up_ordered"));
		bM_PackUpOrdered = true;
		EnterPhase(EUnloadStationTestPhase::WaitingForPackUpResult);
		return;
	}
	if (GetPhaseSeconds() > UnloadTimeoutSeconds)
	{
		Check(false, TEXT("pack_up_moment_reached"), FString::Printf(TEXT("bay=%d"), Bay));
		Finish();
	}
}

void UUnloadStationTestSubsystem::TickWaitingForPackUpResult()
{
	using namespace UnloadStationTestPrivate;
	if (M_Station.IsValid() && not M_Station->IsActorBeingDestroyed())
	{
		if (GetPhaseSeconds() > PackUpTimeoutSeconds)
		{
			Check(false, TEXT("station_removed_on_pack_up"));
			Finish();
		}
		return;
	}
	const UHarvester* Harvester = M_Harvesters[M_PackUpHarvesterIndex].Harvester.Get();
	const int32 CargoLeft = GetCargo(M_Harvesters[M_PackUpHarvesterIndex]);
	const int32 Credited = GetStored(M_TrackedResource) - M_PackUpStoredBefore;
	Check(true, TEXT("station_removed_on_pack_up"), FString::Printf(TEXT("t=%.1f"), GetPhaseSeconds()));
	Check(IsValid(Harvester) && Harvester->MapTest_GetHarvestStatus() != EHarvesterAIAction::CraneUnloading,
	      TEXT("harvester_left_crane_state"));
	Check(CargoLeft + Credited == M_PackUpCargoBefore, TEXT("pack_up_conserves_cargo"),
	      FString::Printf(TEXT("before=%d credited=%d on_board=%d"), M_PackUpCargoBefore, Credited, CargoLeft));
	Check(CargoLeft > 0, TEXT("pack_up_left_cargo_on_board"), FString::Printf(TEXT("on_board=%d"), CargoLeft));
	Finish();
}

void UUnloadStationTestSubsystem::EmptyStores() const
{
	UResourceDropOff* DropOff = M_HQ.IsValid() ? M_HQ->GetResourceDropOff() : nullptr;
	if (not IsValid(DropOff))
	{
		return;
	}
	for (const ERTSResourceType Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal})
	{
		const int32 Stored = DropOff->GetDropOffAmountStored(Resource);
		if (Stored > 0)
		{
			DropOff->RemoveResources(Resource, Stored);
		}
	}
}

int32 UUnloadStationTestSubsystem::GetStored(const ERTSResourceType Resource) const
{
	const UResourceDropOff* DropOff = M_HQ.IsValid() ? M_HQ->GetResourceDropOff() : nullptr;
	return IsValid(DropOff) ? DropOff->GetDropOffAmountStored(Resource) : 0;
}

int32 UUnloadStationTestSubsystem::GetCargo(const FUnloadTestHarvester& TestHarvester) const
{
	const UHarvester* Harvester = TestHarvester.Harvester.Get();
	if (not IsValid(Harvester))
	{
		return -1;
	}
	int32 Current = 0;
	ERTSResourceType Resource = ERTSResourceType::Resource_None;
	(void)Harvester->GetMaxCapacityForTargetResource(Current, Resource);
	return Resource == TestHarvester.Resource ? Current : 0;
}

void UUnloadStationTestSubsystem::StartGameAndUnpause() const
{
	ACPPController* Controller = GetController();
	UPlayerStartGameControl* StartGameControl = IsValid(Controller)
		                                            ? Controller->FindComponentByClass<UPlayerStartGameControl>()
		                                            : nullptr;
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (IsValid(Controller) && Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
		// Still paused: a mission takeover locked the pause (Ger_IntroMission); headless nobody closes it.
		if (Controller->GetIsGameOnPause())
		{
			Controller->PauseAndLockGame(false);
		}
	}
}

void UUnloadStationTestSubsystem::TickSingleBayCaptures(const AResourceUnloadStation& Station)
{
	using namespace UnloadStationTestPrivate;
	const EUnloadTrolleyPhase Phase = Station.GetTrolleyPhase(0);
	if (not bM_CapturedLowering && Phase == EUnloadTrolleyPhase::LoweringToPick)
	{
		bM_CapturedLowering = true;
		CaptureViews(TEXT("rig_lowering"));
	}
	if (not bM_CapturedBusy && Phase == EUnloadTrolleyPhase::MovingToBin)
	{
		bM_CapturedBusy = true;
		M_BusyStartWorldSeconds = GetWorld()->GetTimeSeconds();
		CaptureViews(TEXT("station_busy"));
	}
	if (M_BusyStartWorldSeconds < 0.f || M_MidCapturesTaken >= MidUnloadCaptureSeconds.Num())
	{
		return;
	}
	const float BusySeconds = GetWorld()->GetTimeSeconds() - M_BusyStartWorldSeconds;
	if (BusySeconds >= MidUnloadCaptureSeconds[M_MidCapturesTaken])
	{
		CaptureViews(FString::Printf(TEXT("mid_unload_%02.0fs"), MidUnloadCaptureSeconds[M_MidCapturesTaken]));
		++M_MidCapturesTaken;
	}
}

void UUnloadStationTestSubsystem::QueueMoveAfterUnload(FUnloadTestHarvester& TestHarvester)
{
	using namespace UnloadStationTestPrivate;
	ICommands* Commands = Cast<ICommands>(TestHarvester.Actor.Get());
	const UHarvester* Harvester = TestHarvester.Harvester.Get();
	if (TestHarvester.bMoveQueued || Commands == nullptr || not IsValid(Harvester))
	{
		return;
	}
	// Straight ahead: it reversed in, so its nose points away from the station.
	const FVector MoveTarget = TestHarvester.Actor->GetActorLocation()
		+ TestHarvester.Actor->GetActorForwardVector().GetSafeNormal2D() * MoveDistanceCm;
	const ECommandQueueError MoveError = Commands->MoveToLocation(MoveTarget, false, FRotator::ZeroRotator, false);
	TestHarvester.bMoveQueued = MoveError == ECommandQueueError::NoError;
	Check(TestHarvester.bMoveQueued, TEXT("queued_move_accepted"));
	Check(Harvester->MapTest_GetHarvestStatus() == EHarvesterAIAction::CraneUnloading,
	      TEXT("queued_move_kept_unloading"));
}

void UUnloadStationTestSubsystem::CheckQueuedMoveAndClearBay(const FUnloadTestHarvester& Truck)
{
	ICommands* Commands = Cast<ICommands>(Truck.Actor.Get());
	const UCommandData* Data = Commands ? Commands->GetIsValidCommandData() : nullptr;
	if (not IsValid(Data))
	{
		Check(false, TEXT("queued_move_command_data"));
		return;
	}
	// The harvest command may still be searching for a resource when the last load lands.
	const bool bMoving = Commands->GetActiveCommandID() == EAbilityID::IdMove;
	Check(bMoving || Data->GetHasQueuedMovementCommandAfterActive(), TEXT("queued_move_preserved"));
	if (bMoving)
	{
		return;
	}
	// Keep the test fleet near the station instead of letting it harvest another load.
	const FVector Target = Truck.Actor->GetActorLocation()
		+ Truck.Actor->GetActorForwardVector().GetSafeNormal2D() * UnloadStationTestPrivate::MoveDistanceCm;
	Check(Commands->MoveToLocation(Target, true, FRotator::ZeroRotator) == ECommandQueueError::NoError,
	      TEXT("clear_bay_after_unload"));
}

void UUnloadStationTestSubsystem::TrackDockDrift(FUnloadTestHarvester& TestHarvester,
                                                       const EHarvesterAIAction Status) const
{
	if (not TestHarvester.bMoveQueued || TestHarvester.bFinished || not TestHarvester.Actor.IsValid())
	{
		return;
	}
	if (Status != EHarvesterAIAction::CraneUnloading)
	{
		return;
	}
	const float Drift = FVector::Dist2D(TestHarvester.Actor->GetActorLocation(), TestHarvester.DockedLocation);
	TestHarvester.MaxDockDriftCm = FMath::Max(TestHarvester.MaxDockDriftCm, Drift);
}

void UUnloadStationTestSubsystem::CheckQueuedMoveResults()
{
	using namespace UnloadStationTestPrivate;
	for (const FUnloadTestHarvester& TestHarvester : M_Harvesters)
	{
		const FString Name = GetNameSafe(TestHarvester.Actor.Get());
		Check(TestHarvester.bMoveQueued, TEXT("move_queued"), Name);
		// A harvester that waited for a bay starts its route into it when the wait ends.
		const float DockSeconds = TestHarvester.DockedPhaseSeconds - TestHarvester.WaitEndedPhaseSeconds;
		Check(TestHarvester.DockedPhaseSeconds >= 0.f && DockSeconds <= MaxDockSeconds,
		      TEXT("docked_without_stall"), FString::Printf(TEXT("%s t=%.1f after_wait=%.1f"), *Name,
		                                                   TestHarvester.DockedPhaseSeconds, DockSeconds));
		Check(TestHarvester.MaxDockDriftCm <= MaxDockDriftCm, TEXT("queued_move_stayed_docked"),
		      FString::Printf(TEXT("%s drift_cm=%.0f"), *Name, TestHarvester.MaxDockDriftCm));
	}
}

void UUnloadStationTestSubsystem::ResearchFastUnloadKit()
{
	constexpr ETechnology KitTechnology = ETechnology::Tech_FieldKit_FastUnload;
	const ACPPController* Controller = GetController();
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	const bool bInControllerMap = IsValid(Controller) && Controller->GetTechnologyEffectsMap().Contains(KitTechnology);
	Check(bInControllerMap, TEXT("fast_unload_kit_in_controller_tech_map"));
	Check(IsValid(TechManager), TEXT("tech_manager"));
	if (not bInControllerMap || not IsValid(TechManager))
	{
		return;
	}
	TechManager->OnTechResearched(KitTechnology);
	UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST fast_unload_kit researched"));
}

void UUnloadStationTestSubsystem::CheckFastUnloadKitApplied()
{
	using namespace UnloadStationTestPrivate;
	UResourceDropOff* DropOff = M_HQ.IsValid() ? M_HQ->GetResourceDropOff() : nullptr;
	if (not IsValid(DropOff))
	{
		return;
	}
	const float ExpectedMultiplier = bM_UseFastUnloadKit ? FastUnloadKitMultiplier : 1.f;
	Check(FMath::IsNearlyEqual(DropOff->GetUnloadSpeedMultiplier(), ExpectedMultiplier), TEXT("unload_speed_multiplier"),
	      FString::Printf(TEXT("multiplier=%.3f expected=%.3f"), DropOff->GetUnloadSpeedMultiplier(), ExpectedMultiplier));
	UPlayerTechManager* TechManager = FRTS_Statics::GetPlayerTechManager(this);
	if (not bM_UseFastUnloadKit || not IsValid(TechManager))
	{
		return;
	}
	// The same path a redeployed or newly built truck takes: applying again must set, not multiply.
	TechManager->CheckTechsToApplyToNomadic(M_HQ.Get());
	Check(FMath::IsNearlyEqual(DropOff->GetUnloadSpeedMultiplier(), FastUnloadKitMultiplier),
	      TEXT("unload_speed_multiplier_does_not_stack"),
	      FString::Printf(TEXT("multiplier=%.3f"), DropOff->GetUnloadSpeedMultiplier()));
}

void UUnloadStationTestSubsystem::CheckUnloadTimeResults()
{
	using namespace UnloadStationTestPrivate;
	// After the unload: the kit's effect class loads asynchronously, so it may land after the station spawned.
	CheckFastUnloadKitApplied();
	const AResourceUnloadStation* Station = M_Station.Get();
	// Check against the balance target independently of the station's measured time.
	const float BaselineSeconds = M_StationKind == EUnloadTestStation::Refinery ? RefineryUnloadSeconds
		                              : M_StationKind == EUnloadTestStation::MetalDepot ? MetalDepotUnloadSeconds
		                              : NormalUnloadSeconds;
	const float FullUnloadSeconds = IsValid(Station) ? Station->GetExpectedUnloadSeconds() : 0.f;
	for (const FUnloadTestHarvester& TestHarvester : M_Harvesters)
	{
		if (not TestHarvester.bWasDocked || TestHarvester.FinishedWorldSeconds < 0.f)
		{
			continue;
		}
		const FString Name = TestHarvester.Actor.IsValid() ? TestHarvester.Actor->GetName() : TEXT("none");
		const float UnloadSeconds = TestHarvester.FinishedWorldSeconds - TestHarvester.DockedWorldSeconds;
		// A part-full harvester unloads in its fill's share of a full unload (the rig runs faster).
		const float TimeFraction = FMath::Max(TestHarvester.DockTimeFraction, KINDA_SMALL_NUMBER);
		const float ExpectedSeconds = FullUnloadSeconds * TimeFraction;
		UE_LOG(LogRTSUnloadStationTest, Display,
		       TEXT("RTS_UNLOAD_TEST unload_seconds harvester=%s seconds=%.1f expected=%.1f full=%.1f "
			       "time_fraction=%.3f kit=%d"), *Name, UnloadSeconds, ExpectedSeconds, FullUnloadSeconds,
		       TimeFraction, bM_UseFastUnloadKit ? 1 : 0);
		Check(FMath::Abs(UnloadSeconds - ExpectedSeconds) <= MaxExpectedUnloadError * UnloadSeconds,
		      TEXT("unload_estimate_matches"),
		      FString::Printf(TEXT("%s seconds=%.1f expected=%.1f fraction=%.3f"), *Name, UnloadSeconds,
		                      ExpectedSeconds, TimeFraction));
		const float FullCargoSeconds = UnloadSeconds / TimeFraction;
		if (M_StationKind == EUnloadTestStation::Refinery && not bM_UseFastUnloadKit)
		{
			Check(FMath::Abs(FullCargoSeconds - BaselineSeconds) <= MaxExpectedUnloadError * BaselineSeconds,
			      TEXT("refinery_unload_duration"), FString::Printf(TEXT("full_cargo_seconds=%.1f"), FullCargoSeconds));
		}
		if (M_StationKind == EUnloadTestStation::MetalDepot && not bM_UseFastUnloadKit)
		{
			Check(FMath::Abs(FullCargoSeconds - BaselineSeconds) <= MaxExpectedUnloadError * BaselineSeconds,
			      TEXT("metal_depot_unload_duration"), FString::Printf(TEXT("full_cargo_seconds=%.1f"), FullCargoSeconds));
		}
		if (bM_UseFastUnloadKit)
		{
			Check(FullCargoSeconds <= MaxKitUnloadShareOfNormal * BaselineSeconds, TEXT("fast_unload_kit_faster"),
			      FString::Printf(TEXT("%s seconds=%.1f full_cargo_seconds=%.1f"), *Name, UnloadSeconds,
			                      FullCargoSeconds));
		}
	}
}

void UUnloadStationTestSubsystem::CheckUnloadProgressResults()
{
	CheckUnloadTimeResults();
	for (const FUnloadTestHarvester& TestHarvester : M_Harvesters)
	{
		if (not TestHarvester.bWasDocked)
		{
			continue;
		}
		const FString Name = TestHarvester.Actor.IsValid() ? TestHarvester.Actor->GetName() : TEXT("none");
		Check(TestHarvester.bSawProgressShown, TEXT("unload_progress_shown"), Name);
		Check(not TestHarvester.bProgressWentDown, TEXT("unload_progress_never_drops"), Name);
		// Three loads land over ~37 s: two of three credited plus the time estimate reach well past half.
		Check(TestHarvester.MaxProgressFill >= 0.6f, TEXT("unload_progress_filled"),
		      FString::Printf(TEXT("%s max_fill=%.2f"), *Name, TestHarvester.MaxProgressFill));
		Check(TestHarvester.bProgressHiddenAfterUnload, TEXT("unload_progress_hidden_after"), Name);
		Check(not TestHarvester.bSawHealthBarHiddenWhileUnloading, TEXT("unload_health_bar_shown"), Name);
	}
}

void UUnloadStationTestSubsystem::TickRigGeometry(const AResourceUnloadStation& Station)
{
	if (M_StationKind == EUnloadTestStation::MetalDepot)
	{
		return;
	}
	M_LastRigPhases.SetNumZeroed(Station.GetBayCount());
	for (int32 BayIndex = 0; BayIndex < Station.GetBayCount(); ++BayIndex)
	{
		const EUnloadTrolleyPhase Phase = Station.GetTrolleyPhase(BayIndex);
		const bool bEntered = static_cast<uint8>(Phase) != M_LastRigPhases[BayIndex];
		M_LastRigPhases[BayIndex] = static_cast<uint8>(Phase);
		if (not bEntered || not Station.GetIsBayDocked(BayIndex))
		{
			continue;
		}
		const FVector Grab = Station.GetGrabWorldLocation(BayIndex);
		if (Phase == EUnloadTrolleyPhase::Grabbing)
		{
			const FVector Pick = Station.GetBayPickWorldLocation(BayIndex);
			const float Off2D = FVector::Dist2D(Grab, Pick);
			M_MaxGrabOffPick2DCm = FMath::Max(M_MaxGrabOffPick2DCm, Off2D);
			++M_GrabMoments;
			UE_LOG(LogRTSUnloadStationTest, Display,
			       TEXT("RTS_UNLOAD_TEST rig_grab bay=%d off_pick_2d_cm=%.0f grab_above_pick_cm=%.0f t=%.1f"),
			       BayIndex, Off2D, Grab.Z - Pick.Z, GetPhaseSeconds());
		}
		FVector Bin;
		if (Phase == EUnloadTrolleyPhase::Releasing && Station.GetBayBinWorldLocation(BayIndex, Bin))
		{
			const float Off2D = FVector::Dist2D(Grab, Bin);
			M_MaxReleaseOffBin2DCm = FMath::Max(M_MaxReleaseOffBin2DCm, Off2D);
			++M_ReleaseMoments;
			UE_LOG(LogRTSUnloadStationTest, Display,
			       TEXT("RTS_UNLOAD_TEST rig_release bay=%d off_bin_2d_cm=%.0f grab_above_bin_cm=%.0f t=%.1f"),
			       BayIndex, Off2D, Grab.Z - Bin.Z, GetPhaseSeconds());
		}
	}
}

void UUnloadStationTestSubsystem::CheckRigGeometryResults()
{
	using namespace UnloadStationTestPrivate;
	if (M_StationKind == EUnloadTestStation::MetalDepot)
	{
		return;
	}
	Check(M_GrabMoments > 0 && M_ReleaseMoments > 0, TEXT("rig_grabbed_and_released"),
	      FString::Printf(TEXT("grabs=%d releases=%d"), M_GrabMoments, M_ReleaseMoments));
	Check(M_MaxGrabOffPick2DCm <= MaxGrabOffPick2DCm, TEXT("rig_grabs_over_hopper"),
	      FString::Printf(TEXT("max_off_cm=%.0f"), M_MaxGrabOffPick2DCm));
	Check(M_MaxReleaseOffBin2DCm <= MaxReleaseOffBin2DCm, TEXT("rig_releases_over_bin"),
	      FString::Printf(TEXT("max_off_cm=%.0f"), M_MaxReleaseOffBin2DCm));
}

void UUnloadStationTestSubsystem::TickCaptureSequence()
{
	if (M_CaptureEverySeconds <= 0.f || not M_CaptureRig.GetIsEnabled() || not M_Station.IsValid() || not M_HQ.IsValid())
	{
		return;
	}
	bool bAnyBayDocked = false;
	for (int32 BayIndex = 0; BayIndex < M_Station->GetBayCount(); ++BayIndex)
	{
		bAnyBayDocked |= M_Station->GetIsBayDocked(BayIndex);
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (not bAnyBayDocked || Now - M_LastSequenceCaptureWorldSeconds < M_CaptureEverySeconds)
	{
		return;
	}
	M_LastSequenceCaptureWorldSeconds = Now;
	// The first two views: the rig and where the load lands.
	constexpr int32 SequenceViewCount = 2;
	CaptureViews(FString::Printf(TEXT("seq_%03d"), M_SequenceFrameIndex++), SequenceViewCount);
}

void UUnloadStationTestSubsystem::CaptureViews(const FString& Label, const int32 MaxViews) const
{
	if (not M_CaptureRig.GetIsEnabled() || not M_HQ.IsValid())
	{
		return;
	}
	const UStaticMeshComponent* BuildingMesh = M_HQ->MapTest_GetBuildingMeshComponent();
	if (not IsValid(BuildingMesh))
	{
		return;
	}
	FTransform Frame = BuildingMesh->GetComponentTransform();
	Frame.SetScale3D(FVector::OneVector);
	const TArray<FB4HowitzerCameraView>& Views = M_StationKind == EUnloadTestStation::Refinery
		                                             ? UnloadStationTestPrivate::RefineryViews
		                                             : M_StationKind == EUnloadTestStation::MetalDepot
		                                             ? UnloadStationTestPrivate::MetalDepotViews
		                                             : UnloadStationTestPrivate::Views;
	if (MaxViews <= 0 || MaxViews >= Views.Num())
	{
		M_CaptureRig.CaptureViews(*GetWorld(), Frame, Views, Label);
		return;
	}
	TArray<FB4HowitzerCameraView> FirstViews;
	for (int32 ViewIndex = 0; ViewIndex < MaxViews; ++ViewIndex)
	{
		FirstViews.Add(Views[ViewIndex]);
	}
	M_CaptureRig.CaptureViews(*GetWorld(), Frame, FirstViews, Label);
}

void UUnloadStationTestSubsystem::EnterPhase(const EUnloadStationTestPhase NewPhase)
{
	M_Phase = NewPhase;
	M_PhaseStartSeconds = IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() : 0.f;
}

float UUnloadStationTestSubsystem::GetPhaseSeconds() const
{
	return IsValid(GetWorld()) ? GetWorld()->GetTimeSeconds() - M_PhaseStartSeconds : 0.f;
}

void UUnloadStationTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	M_FailedCheckCount += bCondition ? 0 : 1;
	UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST check=%s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UUnloadStationTestSubsystem::Finish()
{
	M_Phase = EUnloadStationTestPhase::Inactive;
	UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST RESULT %s failed_checks=%d"),
	       M_FailedCheckCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedCheckCount);
	bM_IsExitPending = true;
	M_ExitFramesLeft = UnloadStationTestPrivate::FramesToWriteLastCapture;
}

void UUnloadStationTestSubsystem::TickExitPending()
{
	if (--M_ExitFramesLeft > 0)
	{
		return;
	}
	bM_IsExitPending = false;
	FPlatformMisc::RequestExit(false, TEXT("UnloadStationValidate"));
}

ACPPController* UUnloadStationTestSubsystem::GetController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

void UUnloadStationTestSubsystem::TickOrderQueuedHarvester(const AResourceUnloadStation& Station)
{
	constexpr int32 QueuedHarvesterIndex = 2;
	if (not M_Harvesters.IsValidIndex(QueuedHarvesterIndex) || M_Harvesters[QueuedHarvesterIndex].bReturnOrdered)
	{
		return;
	}
	if (Station.GetBayHarvester(0) == nullptr || Station.GetBayHarvester(1) == nullptr)
	{
		return;
	}
	UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST both bays taken; queued harvester ordered home t=%.1f"),
	       GetPhaseSeconds());
	OrderReturnCargo(M_Harvesters[QueuedHarvesterIndex], ERTSResourceType::Resource_Radixite, M_QueuedHarvesterCargo);
}

void UUnloadStationTestSubsystem::CheckQueuedHarvesterResults(const AResourceUnloadStation& Station,
                                                              const int32 ExpectedWaiters)
{
	using namespace UnloadStationTestPrivate;
	int32 Waiters = 0;
	const FVector WaitSpot = Station.GetWaitingLocation(0);
	for (const FUnloadTestHarvester& TestHarvester : M_Harvesters)
	{
		const FString Name = TestHarvester.Actor.IsValid() ? TestHarvester.Actor->GetName() : TEXT("none");
		const UHarvester* Harvester = TestHarvester.Harvester.Get();
		const int32 InstantDropOffs = IsValid(Harvester) ? Harvester->MapTest_GetInstantDropOffCount() : -1;
		Check(InstantDropOffs == 0, TEXT("no_instant_drop_off"), FString::Printf(TEXT("%s count=%d"), *Name,
		                                                                          InstantDropOffs));
		if (not TestHarvester.bSawWaitingForBay)
		{
			continue;
		}
		++Waiters;
		Check(TestHarvester.bCargoKeptWhileWaiting, TEXT("cargo_kept_while_waiting"), Name);
		Check(TestHarvester.bQueueDumpSpotChecked, TEXT("queue_dump_spot_measured_at_slot"), Name);
		Check(TestHarvester.bWasDocked, TEXT("waiting_harvester_docked_later"), Name);
		const float SpotError = FVector::Dist2D(TestHarvester.WaitLocation, WaitSpot);
		Check(SpotError <= MaxWaitSpotErrorCm, TEXT("waited_at_waiting_spot"),
		      FString::Printf(TEXT("%s error_cm=%.0f"), *Name, SpotError));
		float Clearance = TNumericLimits<float>::Max();
		for (const FUnloadTestHarvester& Other : M_Harvesters)
		{
			if (&Other == &TestHarvester || not Other.bWasDocked)
			{
				continue;
			}
			Clearance = FMath::Min(Clearance, FVector::Dist2D(TestHarvester.WaitLocation, Other.DockedLocation));
		}
		Check(Clearance >= MinWaitClearanceCm, TEXT("waited_clear_of_docked_harvesters"),
		      FString::Printf(TEXT("%s centre_distance_cm=%.0f"), *Name, Clearance));
		UE_LOG(LogRTSUnloadStationTest, Display,
		       TEXT("RTS_UNLOAD_TEST waited harvester=%s at=(%.0f,%.0f) spot_error_cm=%.0f clearance_cm=%.0f wait_end=%.1f"),
		       *Name, TestHarvester.WaitLocation.X, TestHarvester.WaitLocation.Y, SpotError, Clearance,
		       TestHarvester.WaitEndedPhaseSeconds);
	}
	Check(Waiters == ExpectedWaiters, TEXT("harvester_waited_for_bay"),
	      FString::Printf(TEXT("waiters=%d expected=%d"), Waiters, ExpectedWaiters));
	Check(Station.GetWaitingHarvesterCount() == 0, TEXT("wait_queue_empty"),
	      FString::Printf(TEXT("waiting=%d"), Station.GetWaitingHarvesterCount()));
}

void UUnloadStationTestSubsystem::CheckReturnCargoKeepsQueuePlace(FUnloadTestHarvester& TestHarvester,
                                                                  const AResourceUnloadStation& Station)
{
	const UHarvester* Harvester = TestHarvester.Harvester.Get();
	ICommands* Commands = Cast<ICommands>(TestHarvester.Actor.Get());
	if (not IsValid(Harvester) || Commands == nullptr)
	{
		Check(false, TEXT("queued_harvester_ready_for_reorder"));
		return;
	}
	const int32 SlotBefore = Harvester->MapTest_GetUnloadQueueSlot();
	const int32 WaitersBefore = Station.GetWaitingHarvesterCount();
	const TArray<FVector> PreviewBefore = Station.GetWaitingHarvesterLocations();
	int32 PreviewBay = INDEX_NONE;
	Check(Harvester->GetUnloadPreviewStation(PreviewBay) == &Station && PreviewBay == INDEX_NONE
	      && PreviewBefore.Num() == WaitersBefore
	      && PreviewBefore.Contains(TestHarvester.WaitLocation), TEXT("queue_preview_includes_waiter"));
	// The player clicks Return Cargo on a harvester that already waits for a bay.
	const ECommandQueueError Error = Commands->ReturnCargo(true);
	const bool bStillQueued = Harvester->MapTest_GetHarvestStatus() == EHarvesterAIAction::WaitForUnloadBay
		&& Harvester->GetIsQueuedAtUnloadStation(Station);
	const int32 SlotAfter = Harvester->MapTest_GetUnloadQueueSlot();
	const int32 WaitersAfter = Station.GetWaitingHarvesterCount();
	Check(Station.GetWaitingHarvesterLocations() == PreviewBefore, TEXT("return_cargo_preserves_preview_order"));
	UE_LOG(LogRTSUnloadStationTest, Display,
	       TEXT("RTS_UNLOAD_TEST return cargo while queued harvester=%s slot=%d->%d waiters=%d->%d queued=%d t=%.1f"),
	       *GetNameSafe(TestHarvester.Actor.Get()), SlotBefore, SlotAfter, WaitersBefore, WaitersAfter,
	       bStillQueued ? 1 : 0, GetPhaseSeconds());
	Check(Error == ECommandQueueError::NoError && bStillQueued && SlotAfter == SlotBefore
	      && WaitersAfter == WaitersBefore, TEXT("return_cargo_while_queued_keeps_place"),
	      FString::Printf(TEXT("error=%d slot=%d->%d waiters=%d->%d queued=%d"), static_cast<int32>(Error), SlotBefore,
	                      SlotAfter, WaitersBefore, WaitersAfter, bStillQueued ? 1 : 0));
}

void UUnloadStationTestSubsystem::CheckQueueDumpPackSpot(const FUnloadTestHarvester& TestHarvester,
                                                         const AResourceUnloadStation& Station)
{
	const UHarvester* Harvester = TestHarvester.Harvester.Get();
	if (not IsValid(Harvester))
	{
		Check(false, TEXT("queued_harvester_ready_for_dump_spot"));
		return;
	}
	// Where cargo dumped from this queue (harvest order for another resource) would go: beside the harvester, clear
	// of every waiting slot and bay approach. Measured, not dumped, so the harvester still docks for the other checks.
	constexpr float MinPackClearanceCm = 600.f;
	constexpr float MaxPackFromHarvesterCm = 1300.f;
	const FVector PackSpot = Harvester->MapTest_GetQueueDumpPackLocation(Station);
	float SlotClearance = TNumericLimits<float>::Max();
	for (int32 Slot = 0; Slot < 4; ++Slot)
	{
		SlotClearance = FMath::Min(SlotClearance, FVector::Dist2D(PackSpot, Station.GetWaitingLocation(Slot)));
	}
	float ApproachClearance = TNumericLimits<float>::Max();
	for (int32 BayIndex = 0; BayIndex < Station.GetBayCount(); ++BayIndex)
	{
		ApproachClearance = FMath::Min(ApproachClearance,
		                               FVector::Dist2D(PackSpot, Station.GetApproachLocation(BayIndex, *Harvester)));
	}
	const float FromHarvester = TestHarvester.Actor.IsValid()
		                            ? FVector::Dist2D(PackSpot, TestHarvester.Actor->GetActorLocation())
		                            : -1.f;
	const float FromStation = FVector::Dist2D(PackSpot, Station.GetActorLocation());
	const FString PackDetails = FString::Printf(
		TEXT("pack=(%.0f,%.0f) slot_clear_cm=%.0f approach_clear_cm=%.0f from_harvester_cm=%.0f from_station_cm=%.0f"),
		PackSpot.X, PackSpot.Y, SlotClearance, ApproachClearance, FromHarvester, FromStation);
	UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST queue dump spot %s"), *PackDetails);
	Check(SlotClearance >= MinPackClearanceCm && ApproachClearance >= MinPackClearanceCm,
	      TEXT("queue_dump_pack_clear_of_slots_and_approaches"), PackDetails);
	Check(FromHarvester >= 0.f && FromHarvester <= MaxPackFromHarvesterCm, TEXT("queue_dump_pack_beside_harvester"),
	      PackDetails);
}

void UUnloadStationTestSubsystem::CheckCargoAcceptance(const AResourceUnloadStation& Station,
                                                       const UResourceDropOff& DropOff)
{
	for (const ERTSResourceType Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal})
	{
		const bool bShouldAccept = M_StationKind == EUnloadTestStation::HQ || Resource == M_TrackedResource;
		const bool bStationRefuses = Station.GetRefusesHarvesterCargo(Resource);
		const bool bDropOffAccepts = DropOff.GetAcceptsHarvesterCargo(Resource);
		Check(bDropOffAccepts == bShouldAccept && bStationRefuses != bShouldAccept, TEXT("dropoff_cargo_acceptance"),
		      FString::Printf(TEXT("%s accepts=%d station_refuses=%d expected_accept=%d storage_room=%d"),
		                      *Global_GetResourceTypeAsString(Resource), bDropOffAccepts ? 1 : 0,
		                      bStationRefuses ? 1 : 0, bShouldAccept ? 1 : 0, DropOff.GetDropOffCapacity(Resource)));
	}
}

int32 UUnloadStationTestSubsystem::GetRerouteStored() const
{
	const UResourceDropOff* DropOff = M_RerouteHQ.IsValid() ? M_RerouteHQ->GetResourceDropOff() : nullptr;
	return IsValid(DropOff) ? DropOff->GetDropOffAmountStored(M_RefusedResource) : 0;
}

void UUnloadStationTestSubsystem::TickRefusedHarvester(const AResourceUnloadStation& Station)
{
	const UHarvester* Harvester = M_RefusedHarvester.Harvester.Get();
	if (not IsValid(Harvester))
	{
		return;
	}
	bM_RefusedHarvesterQueued |= Harvester->GetIsQueuedAtUnloadStation(Station);
	bM_RefusedHarvesterDocked |= Station.GetBayHarvester(0) == Harvester;
	const AResourceUnloadStation* RerouteStation = M_RerouteStation.Get();
	if (not IsValid(RerouteStation))
	{
		return;
	}
	for (int32 BayIndex = 0; BayIndex < RerouteStation->GetBayCount(); ++BayIndex)
	{
		bM_RefusedHarvesterDockedAtRerouteHQ |= RerouteStation->GetIsBayDocked(BayIndex)
			&& RerouteStation->GetBayHarvester(BayIndex) == Harvester;
	}
}

void UUnloadStationTestSubsystem::CheckRefusedHarvesterResults()
{
	const UHarvester* Harvester = M_RefusedHarvester.Harvester.Get();
	Check(IsValid(Harvester), TEXT("refused_cargo_harvester_alive"));
	if (not IsValid(Harvester))
	{
		return;
	}
	const FString Resource = Global_GetResourceTypeAsString(M_RefusedResource);
	Check(not bM_RefusedHarvesterQueued && not bM_RefusedHarvesterDocked, TEXT("refused_cargo_never_queued_or_docked"),
	      FString::Printf(TEXT("%s queued=%d docked=%d"), *Resource, bM_RefusedHarvesterQueued ? 1 : 0,
	                      bM_RefusedHarvesterDocked ? 1 : 0));
	Check(Harvester->MapTest_GetInstantDropOffCount() == 0, TEXT("refused_cargo_no_instant_drop_off"),
	      FString::Printf(TEXT("%s instant=%d"), *Resource, Harvester->MapTest_GetInstantDropOffCount()));
	const int32 Gain = GetRerouteStored() - M_RerouteStoredBefore;
	Check(bM_RefusedHarvesterDockedAtRerouteHQ, TEXT("refused_cargo_docked_at_other_hq"),
	      FString::Printf(TEXT("%s status=%s"), *Resource,
	                      *GetStringHarvesterAIStatus(Harvester->MapTest_GetHarvestStatus())));
	Check(GetCargo(M_RefusedHarvester) == 0 && Gain == M_RefusedHarvester.StartCargo,
	      TEXT("refused_cargo_credited_at_other_hq"),
	      FString::Printf(TEXT("%s cargo_left=%d gain=%d expected=%d"), *Resource, GetCargo(M_RefusedHarvester), Gain,
	                      M_RefusedHarvester.StartCargo));
	// It does not stay for the next trips; the second HQ stays for the divert trip (StartSingleBayPackUpTrip removes it).
	if (AActor* RefusedActor = M_RefusedHarvester.Actor.Get())
	{
		RefusedActor->Destroy();
	}
}

UResourceDropOff* UUnloadStationTestSubsystem::GetRerouteDropOff() const
{
	return M_RerouteHQ.IsValid() ? M_RerouteHQ->GetResourceDropOff() : nullptr;
}

void UUnloadStationTestSubsystem::BlockRerouteHQForTrackedCargo()
{
	UResourceDropOff* RerouteDropOff = GetRerouteDropOff();
	if (not IsValid(RerouteDropOff))
	{
		return;
	}
	M_RerouteTrackedFill = RerouteDropOff->GetDropOffCapacity(M_TrackedResource);
	if (M_RerouteTrackedFill > 0)
	{
		RerouteDropOff->AddResourcesNotHarvested(M_TrackedResource, M_RerouteTrackedFill);
	}
	Check(RerouteDropOff->GetDropOffCapacity(M_TrackedResource) == 0, TEXT("reroute_hq_blocked_for_queue_checks"),
	      FString::Printf(TEXT("fill=%d room_left=%d"), M_RerouteTrackedFill,
	                      RerouteDropOff->GetDropOffCapacity(M_TrackedResource)));
}

void UUnloadStationTestSubsystem::StartDivertTrip()
{
	UResourceDropOff* RerouteDropOff = GetRerouteDropOff();
	const UResourceDropOff* StationDropOff = M_HQ.IsValid() ? M_HQ->GetResourceDropOff() : nullptr;
	if (not IsValid(RerouteDropOff) || not IsValid(StationDropOff) || not M_RerouteStation.IsValid())
	{
		Check(false, TEXT("divert_trip_has_both_drop_offs"));
		StartSingleBayPackUpTrip();
		return;
	}
	// Room again at the second HQ: its free bay now competes with the tested station's queue.
	if (M_RerouteTrackedFill > 0)
	{
		RerouteDropOff->RemoveResources(M_TrackedResource, M_RerouteTrackedFill);
		M_RerouteTrackedFill = 0;
	}
	EmptyStores();
	M_DivertCargoEach = FMath::Min3(M_SingleBayCargoEach, StationDropOff->GetDropOffCapacity(M_TrackedResource),
	                                RerouteDropOff->GetDropOffCapacity(M_TrackedResource));
	M_DivertStationStoredBefore = GetStored(M_TrackedResource);
	M_DivertRerouteStoredBefore = RerouteDropOff->GetDropOffAmountStored(M_TrackedResource);
	M_DivertDockedAtStation.Init(false, M_Harvesters.Num());
	M_DivertDockedAtReroute.Init(false, M_Harvesters.Num());
	UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST divert trip: both harvesters home, cargo each=%d"),
	       M_DivertCargoEach);
	OrderReturnCargo(M_Harvesters[0], M_TrackedResource, M_DivertCargoEach);
	OrderReturnCargo(M_Harvesters[1], M_TrackedResource, M_DivertCargoEach);
	EnterPhase(EUnloadStationTestPhase::DivertToFreeBay);
}

void UUnloadStationTestSubsystem::TickDivertToFreeBay(const AResourceUnloadStation& Station)
{
	using namespace UnloadStationTestPrivate;
	const AResourceUnloadStation* RerouteStation = M_RerouteStation.Get();
	bool bAllUnloaded = true;
	for (int32 Index = 0; Index < M_Harvesters.Num() && Index < M_DivertDockedAtStation.Num(); ++Index)
	{
		const UHarvester* Harvester = M_Harvesters[Index].Harvester.Get();
		bAllUnloaded &= GetCargo(M_Harvesters[Index]) == 0;
		M_DivertDockedAtStation[Index] = M_DivertDockedAtStation[Index]
			|| (Station.GetIsBayDocked(0) && Station.GetBayHarvester(0) == Harvester);
		for (int32 BayIndex = 0; IsValid(RerouteStation) && BayIndex < RerouteStation->GetBayCount(); ++BayIndex)
		{
			M_DivertDockedAtReroute[Index] = M_DivertDockedAtReroute[Index]
				|| (RerouteStation->GetIsBayDocked(BayIndex) && RerouteStation->GetBayHarvester(BayIndex) == Harvester);
		}
	}
	if (not bAllUnloaded && GetPhaseSeconds() < UnloadTimeoutSeconds)
	{
		return;
	}
	CheckDivertResults(Station);
	StartRedockTrip();
}

void UUnloadStationTestSubsystem::StartRedockTrip()
{
	// The harvester that unloaded at the tested station; it already pulls out for its field.
	M_RedockHarvesterIndex = M_DivertDockedAtStation.IndexOfByKey(true);
	if (not M_Harvesters.IsValidIndex(M_RedockHarvesterIndex))
	{
		Check(false, TEXT("redock_harvester_in_bay"));
		StartSingleBayPackUpTrip();
		return;
	}
	EmptyStores();
	const UResourceDropOff* StationDropOff = M_HQ.IsValid() ? M_HQ->GetResourceDropOff() : nullptr;
	const int32 Cargo = IsValid(StationDropOff)
		                    ? FMath::Min(M_DivertCargoEach, StationDropOff->GetDropOffCapacity(M_TrackedResource))
		                    : M_DivertCargoEach;
	bM_RedockDocked = false;
	M_RedockLastStatus = MAX_uint8;
	M_RedockLastLogSeconds = -1.f;
	const AActor* Actor = M_Harvesters[M_RedockHarvesterIndex].Actor.Get();
	const FVector At = IsValid(Actor) ? Actor->GetActorLocation() : FVector::ZeroVector;
	UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST redock: %s sent home again right after unloading at=(%.0f,%.0f)"),
	       *GetNameSafe(Actor), At.X, At.Y);
	OrderReturnCargo(M_Harvesters[M_RedockHarvesterIndex], M_TrackedResource, Cargo);
	EnterPhase(EUnloadStationTestPhase::RedockFromBay);
}

void UUnloadStationTestSubsystem::TickRedockFromBay(const AResourceUnloadStation& Station)
{
	// Pulling out, lining up and reversing in again takes about 10 s; the unload after it about as long as the cargo.
	constexpr float RedockTimeoutSeconds = 90.f;
	const UHarvester* Harvester = M_Harvesters[M_RedockHarvesterIndex].Harvester.Get();
	if (not IsValid(Harvester))
	{
		Check(false, TEXT("redock_harvester_alive"));
		StartSingleBayPackUpTrip();
		return;
	}
	LogRedockProgress(*Harvester);
	bM_RedockDocked |= Station.GetIsBayDocked(0) && Station.GetBayHarvester(0) == Harvester;
	const bool bUnloaded = GetCargo(M_Harvesters[M_RedockHarvesterIndex]) == 0;
	if (not (bM_RedockDocked && bUnloaded) && GetPhaseSeconds() < RedockTimeoutSeconds)
	{
		return;
	}
	Check(bM_RedockDocked && bUnloaded, TEXT("redock_from_bay_after_unload"),
	      FString::Printf(TEXT("docked=%d cargo_left=%d status=%s t=%.1f"), bM_RedockDocked ? 1 : 0,
	                      GetCargo(M_Harvesters[M_RedockHarvesterIndex]),
	                      *GetStringHarvesterAIStatus(Harvester->MapTest_GetHarvestStatus()), GetPhaseSeconds()));
	StartSingleBayPackUpTrip();
}

void UUnloadStationTestSubsystem::LogRedockProgress(const UHarvester& Harvester)
{
	constexpr float LogEverySeconds = 3.f;
	const AActor* Actor = Harvester.GetOwner();
	const uint8 Status = static_cast<uint8>(Harvester.MapTest_GetHarvestStatus());
	const bool bStatusChanged = Status != M_RedockLastStatus;
	if (not IsValid(Actor) || (not bStatusChanged && GetPhaseSeconds() - M_RedockLastLogSeconds < LogEverySeconds))
	{
		return;
	}
	M_RedockLastStatus = Status;
	M_RedockLastLogSeconds = GetPhaseSeconds();
	const APawn* Pawn = Cast<APawn>(Actor);
	const AAIController* Controller = IsValid(Pawn) ? Cast<AAIController>(Pawn->GetController()) : nullptr;
	const int32 MoveStatus = IsValid(Controller) ? static_cast<int32>(Controller->GetMoveStatus()) : -1;
	const FVector At = Actor->GetActorLocation();
	UE_LOG(LogRTSUnloadStationTest, Display,
	       TEXT("RTS_UNLOAD_TEST redock status=%s at=(%.0f,%.0f) yaw=%.0f speed=%.0f move_status=%d t=%.1f"),
	       *GetStringHarvesterAIStatus(Harvester.MapTest_GetHarvestStatus()), At.X, At.Y, Actor->GetActorRotation().Yaw,
	       Actor->GetVelocity().Size(), MoveStatus, GetPhaseSeconds());
}

void UUnloadStationTestSubsystem::CheckDivertResults(const AResourceUnloadStation& Station)
{
	int32 AtStation = 0;
	int32 AtReroute = 0;
	int32 InstantDropOffs = 0;
	for (int32 Index = 0; Index < M_DivertDockedAtStation.Num(); ++Index)
	{
		AtStation += M_DivertDockedAtStation[Index] ? 1 : 0;
		AtReroute += M_DivertDockedAtReroute[Index] ? 1 : 0;
		const UHarvester* Harvester = M_Harvesters[Index].Harvester.Get();
		InstantDropOffs += IsValid(Harvester) ? Harvester->MapTest_GetInstantDropOffCount() : 0;
	}
	const FString Docks = FString::Printf(TEXT("at_station=%d at_second_hq=%d t=%.1f"), AtStation, AtReroute,
	                                      GetPhaseSeconds());
	UE_LOG(LogRTSUnloadStationTest, Display, TEXT("RTS_UNLOAD_TEST divert result %s"), *Docks);
	Check(AtStation == 1 && AtReroute == 1, TEXT("divert_one_harvester_took_the_free_bay_elsewhere"), Docks);
	Check(InstantDropOffs == 0, TEXT("divert_no_instant_drop_off"), FString::FromInt(InstantDropOffs));
	Check(Station.GetWaitingHarvesterCount() == 0, TEXT("divert_wait_queue_empty"));
	const int32 StationGain = GetStored(M_TrackedResource) - M_DivertStationStoredBefore;
	const UResourceDropOff* RerouteDropOff = GetRerouteDropOff();
	const int32 RerouteGain = IsValid(RerouteDropOff)
		                          ? RerouteDropOff->GetDropOffAmountStored(M_TrackedResource) - M_DivertRerouteStoredBefore
		                          : -1;
	Check(StationGain == M_DivertCargoEach && RerouteGain == M_DivertCargoEach, TEXT("divert_cargo_credited_at_both"),
	      FString::Printf(TEXT("station_gain=%d second_hq_gain=%d expected_each=%d"), StationGain, RerouteGain,
	                      M_DivertCargoEach));
}

#else

bool UUnloadStationTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UUnloadStationTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UUnloadStationTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UUnloadStationTestSubsystem, STATGROUP_Tickables);
}

#endif
