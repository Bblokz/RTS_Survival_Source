// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisEnemyController.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

#include "CoopParisCrownKeeper.h"
#include "CoopParisSovietUnits.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisMap.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSMatchSlots.h"
#include "RTS_Survival/Skirmish/SkirmishMatchSubsystem.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace CoopParisEnemyControllerPrivate
{
	constexpr double AnchorLiftCm = 50.0;
	constexpr float RetreatStepSeconds = 1.f;
	// The headquarters must be missing this many seconds in a row.
	constexpr int32 ChecksUntilLost = 2;
	// ASkirmishEnemyController loads this one by path.
	const TCHAR* const HeadquartersClass = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ/Rus_HQ_Truck.Rus_HQ_Truck_C");

	FCoopParisEnemyPlaces MakePlaces(const FCoopParisMap& Map)
	{
		FCoopParisEnemyPlaces Places;
		for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
		{
			Places.Crowns[Index] = Map.GetCrownLocation(CoopParis::CrownAt(Index));
			Places.Nests[Index] = Map.GetNest(CoopParis::CrownAt(Index));
		}
		Places.Base = Map.SovietBase;
		Places.Retreat = Map.Retreat;
		const UCoopParisData* const Data = UCoopParisData::Load();
		Places.NestReachCm = IsValid(Data) ? Data->Growth.NestReachCm : FCoopParisGrowthNumbers().NestReachCm;
		return Places;
	}
}

ACoopParisEnemyController::ACoopParisEnemyController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UCoopParisCrownKeeper>(TEXT("SkirmishSupplyCapture")))
{
	M_CrownKeeper = Cast<UCoopParisCrownKeeper>(GetDefaultSubobjectByName(TEXT("SkirmishSupplyCapture")));
}

// ------------------------------------------------------------------------------------------------------------ Join

ACoopParisEnemyController* ACoopParisEnemyController::Join(UWorld& World, const FCoopParisMap& Map,
	const FCoopParisLevel& Level, const ESkirmishPersonality Personality)
{
	const USkirmishMatchSubsystem* const Match = World.GetSubsystem<USkirmishMatchSubsystem>();
	if (FRTSNetRole::GetIsConnectedClient(&World))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: only the host runs the Soviets."));
		return nullptr;
	}
	if (not IsValid(Match) || not Match->GetIsSkirmishMatchRunning())
	{
		// The base class gives a side its headquarters only after the start positions were shared.
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: share the start positions before the Soviets join."));
		return nullptr;
	}
	const FTransform Transform(FRotator(0.0, Map.SovietBaseRotation.Yaw, 0.0),
	                           Map.SovietBase + FVector(0.0, 0.0, CoopParisEnemyControllerPrivate::AnchorLiftCm));
	ACoopParisEnemyController* const Controller = World.SpawnActorDeferred<ACoopParisEnemyController>(
		StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (not IsValid(Controller))
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: could not make the controller of the Soviets."));
		return nullptr;
	}
	Controller->M_Level = Level;
	Controller->M_Places = CoopParisEnemyControllerPrivate::MakePlaces(Map);
	Controller->M_Numbers = UCoopParisData::Load()->Soviets;
	Controller->M_Pace = FCoopParisEnemyPlan::MakePace(Controller->M_Numbers, Level, FCoopParisEnemyView());
	Controller->M_EnemyAIMissionSettings.MaxAliveBuildingTrainedUnits = Controller->M_Pace.ArmyLimit;
	constexpr bool bIsStrikeDivision = false;
	Controller->ConfigureSkirmishPlayer(FRTSMatchSlots::Soviet, bIsStrikeDivision, Personality,
	                                    ESkirmishBuildFocus::Normal, EEnemyDirector::DirectorOfHarvest);
	Controller->FinishSpawning(Transform);
	if (FRTS_Statics::GetEnemyControllerForPlayer(&World, FRTSMatchSlots::Soviet) != Controller)
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Paris: another controller already plays the Soviets."));
		Controller->Destroy();
		return nullptr;
	}
	Controller->StartMatch(Map);
	return Controller;
}

void ACoopParisEnemyController::StartMatch(const FCoopParisMap& Map)
{
	const float FirstRaid = M_Numbers.FirstRaidSeconds * M_Level.SovietPauses;
	M_FirstAttackAt = GetWorld()->GetTimeSeconds() + FirstRaid;
	M_BaseYard.Start(*this);
	M_Raids.Start(*this, {Map.Starts[0].GetLocation(), Map.Starts[1].GetLocation()}, FirstRaid, M_Numbers.NorthRaidDelaySeconds);
	if (GetIsValidCrownKeeper())
	{
		M_CrownKeeper->StartKeeping(Map, M_Places, M_Pace);
	}
}

void ACoopParisEnemyController::AddClasses(TArray<FString>& Paths)
{
	Paths.AddUnique(CoopParisEnemyControllerPrivate::HeadquartersClass);
}

void ACoopParisEnemyController::ApplyDifficultyBonus(const FSkirmishDifficultyBonus& Bonus)
{
	Super::ApplyDifficultyBonus(Bonus);
	UEnemyStrategicAIComponent* const Strategy = GetEnemyStrategicAIComponent();
	if (not IsValid(Strategy))
	{
		// The base class reported it.
		return;
	}
	// The difficulty has just set its own multipliers.
	Strategy->SetIncomeMultipliers(Strategy->GetHarvestIncomeMultiplier() * M_Level.SovietIncome,
	                               Strategy->GetPassiveIncomeMultiplier() * M_Level.SovietIncome);
}

// --------------------------------------------------------------------------------------------------------- Observe

void ACoopParisEnemyController::Observe(const FCoopParisEnemyView& View)
{
	if (M_Retreat.GetHasBegun())
	{
		return;
	}
	M_Pace = FCoopParisEnemyPlan::MakePace(M_Numbers, M_Level, View);
	ObserveHeadquarters();
	M_BaseYard.Step(*this);
	// The limit counts every fighter, not only trained ones; else units that were called in pile up. Zero would mean no limit.
	SetArmyLimit(GetFreePlaces() > 0 ? M_Pace.ArmyLimit : 1);
	M_Raids.Step(*this, M_Pace, M_Places);
	if (not GetIsValidCrownKeeper())
	{
		return;
	}
	M_CrownKeeper->Step(View, M_Pace);
	M_GrowthWalkout.Step(*this, *M_CrownKeeper, View.Nests, M_Places);
}

void ACoopParisEnemyController::ObserveHeadquarters()
{
	if (IsValid(CoopParisSovietUnits::FindHeadquarters(*this, GetControlledPlayer())))
	{
		bM_HasSeenHeadquarters = true;
		M_ChecksWithoutHeadquarters = 0;
		return;
	}
	M_ChecksWithoutHeadquarters += bM_HasSeenHeadquarters ? 1 : 0;
	bM_HasLostHeadquarters |= M_ChecksWithoutHeadquarters >= CoopParisEnemyControllerPrivate::ChecksUntilLost;
}

bool ACoopParisEnemyController::GetHasLostHeadquarters() const
{
	return bM_HasLostHeadquarters;
}

int32 ACoopParisEnemyController::GetFreePlaces() const
{
	if (bM_HasLostHeadquarters || M_Retreat.GetHasBegun())
	{
		return 0;
	}
	return FMath::Max(M_Pace.ArmyLimit - CoopParisSovietUnits::CountFighters(*this), 0);
}

void ACoopParisEnemyController::SetArmyLimit(const int32 MostUnits)
{
	M_EnemyAIMissionSettings.MaxAliveBuildingTrainedUnits = MostUnits;
	if (UEnemyStrategicAIComponent* const Strategy = GetEnemyStrategicAIComponent())
	{
		Strategy->GetEditableStrategicAIBlackboard().StrategicAIMissionSettings.MaxAliveBuildingTrainedUnits = MostUnits;
	}
}

bool ACoopParisEnemyController::TrySendRaidInstead(const ECoopParisCrown Spared)
{
	return M_Raids.TrySendExtra(*this, M_Pace, M_Places, Spared);
}

void ACoopParisEnemyController::OnRaiderCalledIn(const int32 Bank, AActor& Unit)
{
	M_Raids.AddUnit(*this, Bank, Unit);
}

bool ACoopParisEnemyController::GetMayAttack() const
{
	return not M_Retreat.GetHasBegun() && GetWorld()->GetTimeSeconds() >= M_FirstAttackAt;
}

void ACoopParisEnemyController::FilterEnemyGlobalAbilityOptions(const TArray<UGlobalAbility*>& AvailableAbilities,
	TArray<TTuple<UGlobalAbility*, FVector>>& InOutOptions) const
{
	if (M_Retreat.GetHasBegun())
	{
		InOutOptions.Reset();
		return;
	}
	Super::FilterEnemyGlobalAbilityOptions(AvailableAbilities, InOutOptions);
}

// --------------------------------------------------------------------------------------------------------- Retreat

void ACoopParisEnemyController::BeginRetreat()
{
	if (M_Retreat.GetHasBegun())
	{
		return;
	}
	if (GetIsValidCrownKeeper())
	{
		M_CrownKeeper->Dismiss();
	}
	M_Raids.Dismiss();
	M_BaseYard.Dismiss();
	M_EnemyAIMissionSettings.bAllowUnitTraining = false;
	M_EnemyAIMissionSettings.bAllowBuilding = false;
	// A refinery trains harvesters up to this number.
	M_EnemyAIMissionSettings.MaxHarvestersPerRefinery = 0;
	GetWorldTimerManager().ClearAllTimersForObject(this);
	M_Retreat.Begin(*this, M_Places.Retreat);
	// A timer of its own: nobody promises to observe the match until the last unit is gone.
	constexpr bool bRepeats = true;
	GetWorldTimerManager().SetTimer(M_RetreatTimer, this, &ACoopParisEnemyController::StepRetreat,
	                                CoopParisEnemyControllerPrivate::RetreatStepSeconds, bRepeats);
}

void ACoopParisEnemyController::StepRetreat()
{
	M_Retreat.Step(*this);
}

bool ACoopParisEnemyController::GetIsValidCrownKeeper() const
{
	if (IsValid(M_CrownKeeper))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_CrownKeeper", "GetIsValidCrownKeeper", this);
	return false;
}
