// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlayerTestSubsystem.h"

#if RTS_WITH_MAP_TESTS
// The weapon headers are not self-contained: these engine types must come first.
#include "AI/Navigation/NavigationTypes.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailConstructionComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBuildings.h"
#include "RTS_Survival/Buildings/ShieldRail/Works/ShieldRailWorksComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/Works/ShieldRailWorksWreck.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace ShieldRailPlayerWorks
{
	enum EPhase : int32 { Wait, Rest, Train, Arrive, Stop, Lose, Done };

	struct FJob
	{
		EBuildingExpansionType Building;
		FTrainingOption Unit;
	};

	/** One of each building and way out: a gun with its crew, a vehicle and a squad. None of them needs another building. */
	const TArray<FJob>& GetJobs()
	{
		static const TArray<FJob> Jobs = {
			{EBuildingExpansionType::BTX_RusRailGunWorks,
			 FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_120mm_Mortar))},
			{EBuildingExpansionType::BTX_RusRailGunWorks,
			 FTrainingOption(EAllUnitType::UNType_Tank, static_cast<uint8>(ETankSubtype::Tank_BM13))},
			{EBuildingExpansionType::BTX_RusRailGuardsHouse,
			 FTrainingOption(EAllUnitType::UNType_Squad, static_cast<uint8>(ESquadSubtype::Squad_Rus_ArmoredMosin))}
		};
		return Jobs;
	}
}

void UShieldRailPlayerTestSubsystem::BuildWorks()
{
	AShieldRailBase* Base = FindBase();
	for (const EBuildingExpansionType Type :
	     {EBuildingExpansionType::BTX_RusRailGunWorks, EBuildingExpansionType::BTX_RusRailGuardsHouse})
	{
		const FShieldRailBuildingPlan Plan = FindBuildingPlan(*Base, *ShieldRailBuildings::Find(Type));
		ABuildingExpansion* Building = UShieldRailConstructionComponent::FindOrAdd(*Base)->StartBuilding(Plan);
		if (not IsValid(Building))
		{
			Finish(false, TEXT("no place or class for ") + Global_GetBxpTypeEnumAsString(Type));
			return;
		}
		M_WorksBuildings.Add(Type, Building);
	}
	EnterStep(EStep::WatchWorks);
}

TArray<const AActor*> UShieldRailPlayerTestSubsystem::GetUnits() const
{
	const UGameUnitManager* Units = FRTS_Statics::GetGameUnitManager(this);
	TArray<const AActor*> All;
	for (const ASquadUnit* Soldier : Units->GetSquadUnitsOfPlayer(RTSPlayers::HumanPlayer))
	{
		All.Add(Soldier);
	}
	for (const ATankMaster* Tank : Units->GetTanksOfPlayerView(RTSPlayers::HumanPlayer))
	{
		All.Add(Tank);
	}
	return All;
}

bool UShieldRailPlayerTestSubsystem::GetHasNewUnit() const
{
	return GetUnits().ContainsByPredicate([this](const AActor* Unit)
	{
		return IsValid(Unit) && not M_WorksOldUnits.Contains(Unit);
	});
}

void UShieldRailPlayerTestSubsystem::WatchWorks()
{
	using namespace ShieldRailPlayerWorks;
	const TArray<FJob>& Jobs = GetJobs();
	if (not Jobs.IsValidIndex(M_WorksJob))
	{
		Finish(true, TEXT("both buildings trained, their machines ran only then, and they left wrecks"));
		return;
	}
	const FJob& Job = Jobs[M_WorksJob];
	ABuildingExpansion* Building = M_WorksBuildings.FindRef(Job.Building).Get();
	if (M_WorksPhase == Done)
	{
		// Only once the dead building is gone, so that a picture of its wreck comes before the next building.
		if (not IsValid(Building) && CheckWorksWreck())
		{
			++M_WorksJob;
			M_WorksPhase = Wait;
		}
		return;
	}
	const UShieldRailWorksComponent* Works =
		IsValid(Building) ? Building->FindComponentByClass<UShieldRailWorksComponent>() : nullptr;
	UTrainerComponent* Trainer = IsValid(Building) ? Building->GetTrainerComponent() : nullptr;
	if (not IsValid(Works))
	{
		Finish(false, Global_GetBxpTypeEnumAsString(Job.Building) + TEXT(" is gone, or has no works"));
		return;
	}
	if (not IsValid(Trainer))
	{
		// It gets its trainer once it is built; the time limit of the step catches one that never does.
		return;
	}
	const float Phase = Works->GetWorkPhase();
	const bool bMoved = not FMath::IsNearlyEqual(Phase, M_WorksLastPhase, 0.0001f);
	M_WorksLastPhase = Phase;
	UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER works=%s job=%d phase=%d working=%d loop=%.3f heard=%d units=%d"),
	       *Building->GetName(), M_WorksJob, M_WorksPhase, Works->GetIsWorking() ? 1 : 0, Phase, Works->GetIsHeard() ? 1 : 0,
	       GetUnits().Num());
	StepWorks(Job.Unit, *Building, *Trainer, Works->GetIsWorking(), bMoved);
}

void UShieldRailPlayerTestSubsystem::StepWorks(
	const FTrainingOption& Unit, ABuildingExpansion& Building, UTrainerComponent& Trainer, const bool bIsWorking, const bool bMoved)
{
	using namespace ShieldRailPlayerWorks;
	bool bIsLocked = false;
	switch (M_WorksPhase)
	{
	case Wait:
		M_WorksPhase += Building.GetIsStanding() && Trainer.GetIsAbleToTrain() ? 1 : 0;
		return;
	case Rest:
	case Stop:
		// The unit has only just come out: the machines get one look to stop.
		if (M_WorksPhase == Stop && bIsWorking && Trainer.GetIsQueueEmpty() && M_WorksTries++ < 2)
		{
			return;
		}
		if (bIsWorking || (bMoved && M_WorksTries++ > 2))
		{
			Finish(false, TEXT("the machines run while nothing is trained"));
			return;
		}
		if (not bMoved)
		{
			M_WorksTries = 0;
			++M_WorksPhase;
		}
		return;
	case Train:
		FillStorage();
		M_WorksOldUnits.Reset();
		for (const AActor* Old : GetUnits())
		{
			M_WorksOldUnits.Add(Old);
		}
		if (not GetMenu()->MapTest_ClickTrainingOption(&Trainer, Unit, bIsLocked))
		{
			Finish(false, FString::Printf(TEXT("cannot train %s, locked=%d"), *Unit.GetTrainingName(), bIsLocked ? 1 : 0));
			return;
		}
		++M_WorksPhase;
		return;
	case Arrive:
		bM_WereMachinesSeen |= bIsWorking && bMoved;
		if (GetHasNewUnit() && Trainer.GetIsQueueEmpty())
		{
			if (not bM_WereMachinesSeen)
			{
				Finish(false, TEXT("the machines did not run while ") + Unit.GetTrainingName() + TEXT(" was trained"));
				return;
			}
			bM_WereMachinesSeen = false;
			++M_WorksPhase;
		}
		return;
	default:
		LoseWorks(Building);
	}
}

void UShieldRailPlayerTestSubsystem::LoseWorks(ABuildingExpansion& Building)
{
	const TArray<ShieldRailPlayerWorks::FJob>& Jobs = ShieldRailPlayerWorks::GetJobs();
	const bool bHasNext = Jobs.IsValidIndex(M_WorksJob + 1) && Jobs[M_WorksJob + 1].Building == Jobs[M_WorksJob].Building;
	if (bHasNext)
	{
		++M_WorksJob;
		M_WorksPhase = ShieldRailPlayerWorks::Wait;
		return;
	}
	M_WorksPlace = Building.GetActorLocation();
	Building.TriggerDestroyActor(ERTSDeathType::Kinetic);
	M_WorksPhase = ShieldRailPlayerWorks::Done;
}

bool UShieldRailPlayerTestSubsystem::CheckWorksWreck()
{
	constexpr double SamePlace = 500.0;
	for (TActorIterator<AShieldRailWorksWreck> Wreck(GetWorld()); Wreck; ++Wreck)
	{
		if (FVector::Dist2D(Wreck->GetActorLocation(), M_WorksPlace) < SamePlace)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_SHIELD_RAIL_PLAYER wreck %s"), *Wreck->GetName());
			return true;
		}
	}
	Finish(false, TEXT("a dead building left no wreck"));
	return false;
}

bool UShieldRailPlayerTestSubsystem::GetIsWorksSceneReady(const FString& Name) const
{
	using namespace ShieldRailPlayerWorks;
	const ABuildingExpansion* Building = FindWorksOfPicture(Name);
	if (Name.EndsWith(TEXT("_wreck")))
	{
		return M_WorksPhase == Done && not IsValid(Building);
	}
	if (Name.EndsWith(TEXT("_rockets")))
	{
		return M_WorksPhase == Stop && GetJobs()[M_WorksJob].Unit.UnitType == EAllUnitType::UNType_Tank;
	}
	const UShieldRailWorksComponent* Works =
		IsValid(Building) ? Building->FindComponentByClass<UShieldRailWorksComponent>() : nullptr;
	// Taking pictures takes time: the check of the machines has to come first.
	return IsValid(Works) && Works->GetIsWorking() && bM_WereMachinesSeen;
}

ABuildingExpansion* UShieldRailPlayerTestSubsystem::FindWorksOfPicture(const FString& Name) const
{
	return M_WorksBuildings.FindRef(Name.Contains(TEXT("gun"))
		                                ? EBuildingExpansionType::BTX_RusRailGunWorks
		                                : EBuildingExpansionType::BTX_RusRailGuardsHouse).Get();
}

void UShieldRailPlayerTestSubsystem::StageWorksPicture(const FString& Name) const
{
	constexpr float NearZoom = 4200.f;
	ABuildingExpansion* Building = FindWorksOfPicture(Name);
	if (not IsValid(Building))
	{
		LookAt(M_WorksPlace, NearZoom);
		return;
	}
	if (Name.EndsWith(TEXT("_rockets")))
	{
		constexpr float VehicleZoom = 2200.f;
		const UGameUnitManager* Units = FRTS_Statics::GetGameUnitManager(this);
		LookAt(Units->GetTanksOfPlayerView(RTSPlayers::HumanPlayer).Last()->GetActorLocation(), VehicleZoom);
		return;
	}
	if (Name.EndsWith(TEXT("_menu")))
	{
		GetPlayer()->SelectSingleUnitFromUI(Building);
	}
	LookAt(Building->GetActorLocation(), NearZoom);
}
#endif
