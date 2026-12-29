// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailHarvestCartTestSubsystem.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailCraneYardComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/DropOff/ShieldRailStock.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityHelpers.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailWheelIncome, Log, All);

namespace ShieldRailWheelIncomePart
{
	constexpr ERTSResourceType Radixite = ERTSResourceType::Resource_Radixite;
	const TCHAR* const HarvesterPath =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Harvester/Rus_Harvester_T34Breaker.Rus_Harvester_T34Breaker_C");
	constexpr uint8 Player = 1;
	// The first load only starts the clock: the way from the HQ is no part of a round trip.
	constexpr int32 LoadsToMeasure = 4;
	constexpr double LongestMeasure = 1100.0;
	// Deliveries closer together belong to one load.
	constexpr double OneLoadSeconds = 25.0;
}

FString UShieldRailHarvestCartTestSubsystem::GetIncomePart()
{
	FString Part;
	FParse::Value(FCommandLine::Get(), TEXT("WheelIncomePart="), Part);
	return Part;
}

void UShieldRailHarvestCartTestSubsystem::SendHarvester()
{
	using namespace ShieldRailWheelIncomePart;
	UClass* Class = LoadClass<AActor>(nullptr, HarvesterPath);
	const FVector Home = M_Headquarters->GetActorLocation();
	const FVector Way = (M_OrePlace - Home).GetSafeNormal2D();
	FVector Ground;
	if (IsValid(Class) && GlobalAbilityHelpers::TryFindGroundLocation(this, Home + Way * 2600.0, Ground))
	{
		M_Harvester = FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			*GetWorld(), Class, FTransform(FRotator::ZeroRotator, Ground + FVector(0.0, 0.0, 150.0)), Player);
	}
	ICommands* Commands = Cast<ICommands>(M_Harvester.Get());
	Check(Commands != nullptr && M_Ore.IsValid()
	      && Commands->HarvestResource(M_Ore.Get(), true) == ECommandQueueError::NoError,
	      TEXT("a T-34 harvester goes to the ore"));
}

void UShieldRailHarvestCartTestSubsystem::MeasureIncome()
{
	using namespace ShieldRailWheelIncomePart;
	if (FParse::Param(FCommandLine::Get(), TEXT("WheelIncomeNoYard")) && IsValid(M_Yard->GetStock()))
	{
		// As if there were no crane yard: everything goes to the HQ.
		M_Yard->GetStock()->SetRoom(Radixite, 0);
	}
	const ACPPController* Controller = FRTS_Statics::GetRTSController(GetWorld());
	UPlayerResourceManager* Resources = Controller->GetPlayerResourceManager();
	const int32 Stored = Resources->GetResourceAmount(Radixite);
	const double Now = GetWorld()->GetTimeSeconds();
	if (not bM_HasOrdered)
	{
		bM_HasOrdered = true;
		UE_LOG(LogShieldRailWheelIncome, Display,
		       TEXT("RTS_SHIELD_RAIL_HARVEST_CART income of %s: ore %.0f m from the HQ, %.0f m from the crane yard"),
		       *GetIncomePart(), FVector::Dist2D(M_OrePlace, M_Headquarters->GetActorLocation()) / 100.0,
		       FVector::Dist2D(M_OrePlace, M_Yard->GetOwner()->GetActorLocation()) / 100.0);
		Resources->PayForCosts({{Radixite, Stored}});
		if (GetIncomePart() == TEXT("harvester"))
		{
			SendHarvester();
		}
		return;
	}
	if (const UHarvester* Harvester = M_Harvester.IsValid() ? M_Harvester->FindComponentByClass<UHarvester>() : nullptr;
		IsValid(Harvester) && Harvester->MapTest_GetHarvestStatus() != M_HarvesterStatus)
	{
		M_HarvesterStatus = Harvester->MapTest_GetHarvestStatus();
		UE_LOG(LogShieldRailWheelIncome, Display, TEXT("RTS_SHIELD_RAIL_HARVEST_CART %.1f harvester %s cargo=%d watchdog=%d"),
		       GetStepSeconds(), *GetStringHarvesterAIStatus(static_cast<EHarvesterAIAction>(M_HarvesterStatus)),
		       Harvester->MapTest_GetCargo(Radixite), Harvester->MapTest_GetWatchdogFinishCount());
	}
	if (Stored > 0)
	{
		// Spent at once, as by a busy player, so that a full store never holds anybody up.
		Resources->PayForCosts({{Radixite, Stored}});
		if (M_LoadTimes.IsEmpty() || Now - M_LastDelivery > OneLoadSeconds)
		{
			M_LoadTimes.Add(Now);
			M_LoadAmounts.Add(0);
		}
		M_LastDelivery = Now;
		M_LoadAmounts.Last() += Stored;
	}
	if (M_LoadTimes.Num() <= LoadsToMeasure && GetStepSeconds() < LongestMeasure)
	{
		return;
	}
	const int32 Trips = M_LoadTimes.Num() - 1;
	int32 Amount = 0;
	for (int32 Index = 0; Index < Trips; ++Index)
	{
		Amount += M_LoadAmounts[Index];
		UE_LOG(LogShieldRailWheelIncome, Display, TEXT("RTS_SHIELD_RAIL_HARVEST_CART load %d: %d, next one after %.1f s"),
		       Index, M_LoadAmounts[Index], M_LoadTimes[Index + 1] - M_LoadTimes[Index]);
	}
	Check(Trips >= 2, TEXT("it brings load after load"));
	if (Trips >= 1)
	{
		UE_LOG(LogShieldRailWheelIncome, Display, TEXT("RTS_SHIELD_RAIL_HARVEST_CART INCOME %s %.0f per minute, %.1f s per load"),
		       *GetIncomePart(), Amount * 60.0 / (M_LoadTimes.Last() - M_LoadTimes[0]),
		       (M_LoadTimes.Last() - M_LoadTimes[0]) / Trips);
	}
	Finish();
}
#endif
