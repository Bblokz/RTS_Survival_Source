// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailStorageTestSubsystem.h"

#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailPlayerStart.h"
#include "RTS_Survival/Buildings/ShieldRail/Storage/ShieldRailStorageLayout.h"
#include "RTS_Survival/Buildings/ShieldRail/Storage/ShieldRailStorageStation.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailStorageTest, Log, All);

namespace ShieldRailStorageTest
{
	const FVector2D Site(16796.0, -15808.0);
	const TCHAR* const HarvesterPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Harvester/Rus_Harvester_T34Breaker.Rus_Harvester_T34Breaker_C");
	constexpr uint8 Player = 1;
	constexpr double StartSeconds = 3.0;
	constexpr double StationSeconds = 60.0;
	constexpr double SettleSeconds = 3.0;
	constexpr double UnloadSeconds = 240.0;
	constexpr int32 PartsAmount = 100;
}
#endif

bool UShieldRailStorageTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if RTS_WITH_MAP_TESTS
	const UWorld* World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), TEXT("ShieldRailStorageValidate"));
#else
	return false;
#endif
}

TStatId UShieldRailStorageTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UShieldRailStorageTestSubsystem, STATGROUP_Tickables);
}

void UShieldRailStorageTestSubsystem::Tick(float DeltaSeconds)
{
#if RTS_WITH_MAP_TESTS
	using namespace ShieldRailStorageTest;
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay() || M_Step == EStep::Done)
	{
		return;
	}
	if (M_StepStart < 0.0)
	{
		M_StepStart = World->GetTimeSeconds();
	}
	StartGame();
	switch (M_Step)
	{
	case EStep::Start:
		if (GetStepSeconds() >= StartSeconds)
		{
			SpawnHeadquarters();
		}
		return;
	case EStep::WaitForStation:
		FindStation();
		return;
	case EStep::SettleHarvesters:
		if (GetStepSeconds() >= SettleSeconds)
		{
			OrderHarvesters();
		}
		return;
	case EStep::Unload:
		WatchHarvesters();
		return;
	default:
		return;
	}
#endif
}

#if RTS_WITH_MAP_TESTS
double UShieldRailStorageTestSubsystem::GetStepSeconds() const
{
	return GetWorld()->GetTimeSeconds() - M_StepStart;
}

void UShieldRailStorageTestSubsystem::EnterStep(const EStep Step)
{
	M_Step = Step;
	M_StepStart = GetWorld()->GetTimeSeconds();
}

void UShieldRailStorageTestSubsystem::Check(const bool bIsRight, const FString& What)
{
	M_FaultCount += bIsRight ? 0 : 1;
	UE_LOG(LogShieldRailStorageTest, Display, TEXT("RTS_SHIELD_RAIL_STORAGE %s %s"), bIsRight ? TEXT("ok") : TEXT("FAULT"),
	       *What);
}

void UShieldRailStorageTestSubsystem::StartGame() const
{
	ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	if (not IsValid(Controller))
	{
		return;
	}
	if (UPlayerStartGameControl* Start = Controller->FindComponentByClass<UPlayerStartGameControl>();
		IsValid(Start) && Start->GetIsWaitingForPlayerToStart())
	{
		Start->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
}

void UShieldRailStorageTestSubsystem::SpawnHeadquarters()
{
	using namespace ShieldRailStorageTest;
	FVector Ground;
	const bool bHasGround = GlobalAbilityHelpers::TryFindGroundLocation(this, FVector(Site, 0.0), Ground);
	ANomadicVehicle* Headquarters = bHasGround
		                                ? ShieldRailPlayerStart::SpawnHeadquarters(*GetWorld(), Ground)
		                                : nullptr;
	Check(IsValid(Headquarters), TEXT("the HQ truck is there"));
	if (not IsValid(Headquarters))
	{
		Finish();
		return;
	}
	M_Headquarters = Headquarters;
	Headquarters->CreateBuildingAtLocation(Ground, FRotator::ZeroRotator, true);
	EnterStep(EStep::WaitForStation);
}

void UShieldRailStorageTestSubsystem::FindStation()
{
	ANomadicVehicle* Headquarters = M_Headquarters.Get();
	if (IsValid(Headquarters))
	{
		// Nothing is drawn, so its animations never end by themselves.
		Headquarters->ShippingTest_ForceFinishConversionToBuilding();
	}
	for (TActorIterator<AShieldRailStorageStation> Station(GetWorld()); Station; ++Station)
	{
		if (Station->GetAttachParentActor() == Headquarters)
		{
			M_Station = *Station;
		}
	}
	const UResourceDropOff* DropOff = GetDropOff();
	if (M_Station.IsValid() && IsValid(DropOff))
	{
		Check(DropOff->GetUnloadStation() == M_Station.Get(), TEXT("the cranes fill the storage of the HQ"));
		Check(M_Station->GetBayCount() == 2, TEXT("two bays"));
		SpawnHarvesters();
		EnterStep(EStep::SettleHarvesters);
		return;
	}
	if (GetStepSeconds() > ShieldRailStorageTest::StationSeconds)
	{
		Check(false, TEXT("the HQ stands with its stores"));
		Finish();
	}
}

void UShieldRailStorageTestSubsystem::SpawnHarvesters()
{
	using namespace ShieldRailStorageTest;
	const FTransform Frame = M_Station->GetActorTransform();
	UClass* Class = LoadClass<AActor>(nullptr, HarvesterPath);
	// Two for the bays, and one that has to wait.
	const FVector Starts[] = {FVector(4800.0, 1200.0, 0.0), FVector(4800.0, 2400.0, 0.0), FVector(6000.0, 0.0, 0.0)};
	const int32 Amounts[] = {300, 200, 200};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Starts); ++Index)
	{
		FLoad& Load = M_Loads.AddDefaulted_GetRef();
		Load.Resource = Index == 1 ? ERTSResourceType::Resource_Metal : ERTSResourceType::Resource_Radixite;
		Load.Amount = Amounts[Index];
		FVector Ground;
		if (IsValid(Class) && GlobalAbilityHelpers::TryFindGroundLocation(this, Frame.TransformPosition(Starts[Index]), Ground))
		{
			Load.Actor = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
				*GetWorld(), Class, FTransform(FRotator(0.0, 180.0, 0.0), Ground + FVector(0.0, 0.0, 150.0)), Player);
		}
		Load.Harvester = Load.Actor.IsValid() ? Load.Actor->FindComponentByClass<UHarvester>() : nullptr;
		Check(Load.Harvester.IsValid(), TEXT("a harvester is there"));
	}
}

void UShieldRailStorageTestSubsystem::OrderHarvesters()
{
	UResourceDropOff* DropOff = GetDropOff();
	if (not IsValid(DropOff))
	{
		Check(false, TEXT("the HQ still has its storage"));
		Finish();
		return;
	}
	for (const ShieldRailStorageLayout::FStore& Store : ShieldRailStorageLayout::GetStores())
	{
		const int32 Stored = DropOff->GetDropOffAmountStored(Store.Resource);
		if (Stored > 0)
		{
			DropOff->RemoveResources(Store.Resource, Stored);
		}
	}
	for (const FLoad& Load : M_Loads)
	{
		ICommands* Commands = Cast<ICommands>(Load.Actor.Get());
		if (Commands == nullptr || not Load.Harvester.IsValid())
		{
			continue;
		}
		Load.Harvester->MapTest_SetCargo(Load.Resource, Load.Amount);
		Check(Commands->ReturnCargo(true) == ECommandQueueError::NoError, TEXT("a harvester goes home"));
	}
	DropOff->AddResourcesNotHarvested(ERTSResourceType::Resource_VehicleParts, ShieldRailStorageTest::PartsAmount);
	EnterStep(EStep::Unload);
}

void UShieldRailStorageTestSubsystem::WatchHarvesters()
{
	int32 EmptyCount = 0;
	for (FLoad& Load : M_Loads)
	{
		const UHarvester* Harvester = Load.Harvester.Get();
		if (not IsValid(Harvester) || not M_Station.IsValid())
		{
			continue;
		}
		EmptyCount += Harvester->MapTest_GetCargo(Load.Resource) == 0 ? 1 : 0;
		if (Load.bHasDocked || Harvester->MapTest_GetHarvestStatus() != EHarvesterAIAction::CraneUnloading)
		{
			continue;
		}
		Load.bHasDocked = true;
		const FVector Place = M_Station->GetActorTransform().InverseTransformPosition(Load.Actor->GetActorLocation());
		UE_LOG(LogShieldRailStorageTest, Display, TEXT("RTS_SHIELD_RAIL_STORAGE docked at x=%.0f y=%.0f after %.1f s"),
		       Place.X, Place.Y, GetStepSeconds());
	}
	if (EmptyCount < M_Loads.Num() && GetStepSeconds() < ShieldRailStorageTest::UnloadSeconds)
	{
		return;
	}
	CheckStorage();
	Finish();
}

void UShieldRailStorageTestSubsystem::CheckStorage()
{
	const UResourceDropOff* DropOff = GetDropOff();
	if (not IsValid(DropOff) || not M_Station.IsValid())
	{
		Check(false, TEXT("the HQ still stands"));
		return;
	}
	TMap<ERTSResourceType, int32> Expected = {
		{ERTSResourceType::Resource_VehicleParts, ShieldRailStorageTest::PartsAmount}
	};
	for (const FLoad& Load : M_Loads)
	{
		Expected.FindOrAdd(Load.Resource) += Load.Amount;
		Check(Load.bHasDocked, TEXT("a harvester was unloaded by a crane"));
	}
	for (const TPair<ERTSResourceType, int32>& Resource : Expected)
	{
		const int32 Stored = DropOff->GetDropOffAmountStored(Resource.Key);
		Check(Stored == Resource.Value, FString::Printf(TEXT("%s stored %d of %d"),
		                                                *Global_GetResourceTypeAsString(Resource.Key), Stored, Resource.Value));
		Check(M_Station->GetShownFill(Resource.Key) > 0.f, TEXT("its pile shows"));
	}
}

UResourceDropOff* UShieldRailStorageTestSubsystem::GetDropOff() const
{
	const ANomadicVehicle* Headquarters = M_Headquarters.Get();
	return IsValid(Headquarters) ? Headquarters->GetResourceDropOff() : nullptr;
}

void UShieldRailStorageTestSubsystem::Finish()
{
	EnterStep(EStep::Done);
	UE_LOG(LogShieldRailStorageTest, Display, TEXT("RTS_SHIELD_RAIL_STORAGE RESULT %s faults=%d"),
	       M_FaultCount == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FaultCount);
	FPlatformMisc::RequestExit(false, TEXT("ShieldRailStorageValidate"));
}
#endif
