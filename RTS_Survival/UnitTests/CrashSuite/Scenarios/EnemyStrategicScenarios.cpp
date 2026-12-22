// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "EngineUtils.h"
#include "RTS_Survival/Buildings/FieldTrench/Modifications/RTSTrenchModification.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Enemy/DugInContactWarning/DugInContactWarningSubsystem.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyBaseTrenchComponent/EnemyBaseTrenchComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyDirectControlComponent/EnemyDirectControlComponent.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyFieldConstructionComponent/EnemyFieldConstructionComponent.h"
#include "RTS_Survival/Enemy/EnemyUnitAbilityAI/EnemyUnitAbilityAIComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"
#include "RTS_Survival/Enemy/StrategicAI/Requests/StrategicAIRequests.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/DigInComponent/DigInComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

namespace RTSCrashSuite::EnemyControl::Strategic
{
	const TCHAR* const TankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const DugInTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/SU85/Rus_Vehicle_Su85.Rus_Vehicle_Su85_C");
	const TCHAR* const SquadPath = TEXT("/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const HazmatPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_HazmatEngineers.Rus_Squad_HazmatEngineers_C");
	const TCHAR* const PlayerSquadPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");

	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr float UnitSpacing = 450.f;
	constexpr float LoadTimeoutSeconds = 15.f;
	constexpr float SettleSeconds = 1.f;
	// One direct control tick is 3 s.
	constexpr float DirectControlSeconds = 3.5f;
	constexpr float FastConstructionInterval = 0.5f;
	constexpr float DefaultConstructionInterval = 20.f;
	constexpr float ConstructionTimeoutSeconds = 10.f;
	constexpr float AfterConstructionSeconds = 3.f;
	constexpr float ConstructionDistance = 900.f;
	constexpr int32 AdditionalLocationCount = 3;
	constexpr float EnemyDistance = 3500.f;
	constexpr float TrenchLength = 1500.f;
	constexpr float TrenchBuildRadius = 2500.f;
	constexpr float TrenchSiteStep = 1500.f;
	constexpr int32 TrenchSiteRings = 3;
	constexpr float SlowDigSecondsPerMetre = 1.f;
	constexpr float FastDigSecondsPerMetre = 0.02f;
	constexpr float DigTimeoutSeconds = 10.f;
	constexpr float TrenchThinkSeconds = 3.f;
	// Within a squad's grenade reach (throw range times the walk multiplier).
	constexpr float AbilityTargetDistance = 500.f;
	constexpr float AbilityTimeoutSeconds = 15.f;
	constexpr float AbilityAfterSeconds = 4.f;
	constexpr int32 IronmanDifficultyPercentage = 100;
	constexpr float DigInDelaySeconds = 3.f;
	constexpr float DigInTimeoutSeconds = 60.f;
	constexpr int32 RetreatRequestID = 1;
	constexpr float TwoSpacings = 2.f * UnitSpacing;
	constexpr float WarningSeconds = 4.f;

	struct FState
	{
		TArray<TWeakObjectPtr<AActor>> Units;
		TWeakObjectPtr<AActor> First;
		TWeakObjectPtr<AActor> Second;
		TWeakObjectPtr<AActor> Third;
		TWeakObjectPtr<ARTSFieldTrench> Trench;
		TWeakObjectPtr<AActor> AbilityUser;
		FDelegateHandle AbilityHandle;
		FRTSGameDifficulty SavedDifficulty;
		FEnemyBaseTrenchSettings SavedTrenchSettings;
		FResultAlliedTanksToRetreat RetreatResult;

		TArray<AActor*> GetAlive() const
		{
			TArray<AActor*> Alive;
			for (const TWeakObjectPtr<AActor>& Unit : Units)
			{
				if (Unit.IsValid())
				{
					Alive.Add(Unit.Get());
				}
			}
			return Alive;
		}

		TArray<ASquadController*> GetSquads() const
		{
			TArray<ASquadController*> Squads;
			for (AActor* Unit : GetAlive())
			{
				if (ASquadController* Squad = Cast<ASquadController>(Unit))
				{
					Squads.Add(Squad);
				}
			}
			return Squads;
		}
	};

	bool GetAreAllSquadsLoaded(const FState& State)
	{
		for (const ASquadController* Squad : State.GetSquads())
		{
			if (not Squad->GetIsSquadFullyLoadedAndInitialized())
			{
				return false;
			}
		}
		return true;
	}

	AActor* SpawnEnemy(FScenario& Scenario, const TSharedRef<FState>& State, const TCHAR* Path, const FVector& Offset)
	{
		AActor* Unit = Scenario.SpawnUnit(Path, EnemyPlayer, Scenario.GetGround(Offset));
		State->Units.Add(Unit);
		return Unit;
	}

	void QueueWaitLoaded(FScenario& Scenario, const TSharedRef<FState>& State)
	{
		Scenario.WaitUntil(TEXT("squads loaded"), [State] { return GetAreAllSquadsLoaded(*State); }, LoadTimeoutSeconds);
		Scenario.Wait(SettleSeconds);
	}

	bool GetHasActiveCommand(const FState& State, const EAbilityID Ability)
	{
		for (AActor* Unit : State.GetAlive())
		{
			ICommands* Commands = Cast<ICommands>(Unit);
			if (Commands && Commands->GetActiveCommandID() == Ability)
			{
				return true;
			}
		}
		return false;
	}

	/** Two damaged tanks and two hazmat squads, packed as the strategic AI would answer a retreat request. */
	void FillRetreatResult(const FScenario& Scenario, FState& State)
	{
		State.RetreatResult.RequestID = RetreatRequestID;
		State.RetreatResult.Group1.DamagedTanks = {State.First.Get()};
		State.RetreatResult.Group2.DamagedTanks = {State.Second.Get()};
		FDamagedTanksRetreatGroup* Groups[] = {&State.RetreatResult.Group1, &State.RetreatResult.Group2};
		int32 GroupIndex = 0;
		for (ASquadController* Squad : State.GetSquads())
		{
			FWeakActorLocations Hazmat;
			Hazmat.Actor = Squad;
			Hazmat.Locations = {Scenario.GetGround(FVector(-ConstructionDistance, 0.f, 0.f))};
			Groups[GroupIndex % UE_ARRAY_COUNT(Groups)]->HazmatsWithFormationLocations.Add(Hazmat);
			++GroupIndex;
		}
	}

	UEnemyFieldConstructionComponent* GetConstruction(const FScenario& Scenario)
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		return IsValid(Enemy) ? Enemy->GetEnemyFieldConstructionComponent() : nullptr;
	}

	void CreateOrder(FScenario& Scenario, const FState& State)
	{
		UEnemyFieldConstructionComponent* Construction = GetConstruction(Scenario);
		if (not Scenario.Check(IsValid(Construction), TEXT("field_construction_component")))
		{
			return;
		}
		FFindAddtionalLocationsStrategy More;
		More.Strategy = EAdditionalLocationsStrategy::ContinueOnAreaBetweenCurrentAndEnemyLocation;
		More.EnemyLocation = Scenario.GetGround(FVector(EnemyDistance, 0.f, 0.f));
		More.AmountOfLocationsToFind = AdditionalLocationCount;
		Construction->SetFieldConstructionOrderInterval(FastConstructionInterval);
		Construction->CreateFieldConstructionOrder(
			State.GetSquads(), {Scenario.GetGround(FVector(ConstructionDistance, 0.f, 0.f))}, More,
			EFieldConstructionStrategy::VsMixed);
		const TArray<ASquadController*> Squads = State.GetSquads();
		(void)Scenario.Check(not Squads.IsEmpty() && Construction->GetIsSquadAssignedToFieldConstruction(Squads[0]),
		                     TEXT("order_created"));
	}

	UEnemyBaseTrenchComponent* GetTrenches(const FScenario& Scenario)
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		return IsValid(Enemy) ? Enemy->GetEnemyBaseTrenchComponent() : nullptr;
	}

	/** Tries sites around the arena until the trench component accepts a planned straight trench. */
	ARTSFieldTrench* DigTrench(const FScenario& Scenario, UEnemyBaseTrenchComponent& Trenches)
	{
		for (int32 Ring = 0; Ring <= TrenchSiteRings; ++Ring)
		{
			const FVector Start = Scenario.GetGround(FVector(0.f, Ring * TrenchSiteStep, 0.f));
			const FVector End = Start + FVector(TrenchLength, 0.f, 0.f);
			FEnemyTrenchDigArea Area;
			Area.Centre = Start;
			Area.BuildRadius = TrenchBuildRadius;
			ARTSFieldTrench* Trench = Trenches.DigPlannedTrench(Area, {FVector2D(Start), FVector2D(End)},
			                                                    TrenchLength);
			if (IsValid(Trench))
			{
				return Trench;
			}
		}
		return nullptr;
	}

	void QueueDigTrench(FScenario& Scenario, const TSharedRef<FState>& State, const float DigSecondsPerMetre)
	{
		Scenario.Do(TEXT("dig trench"), [&Scenario, State, DigSecondsPerMetre]
		{
			UEnemyBaseTrenchComponent* Trenches = GetTrenches(Scenario);
			if (not Scenario.Check(IsValid(Trenches), TEXT("trench_component")))
			{
				return;
			}
			State->SavedTrenchSettings = Trenches->MapTest_GetSettings();
			FEnemyBaseTrenchSettings Settings = State->SavedTrenchSettings;
			// The scenario sets the positions itself, at the moments it wants.
			Settings.bSetTrenchPositions = false;
			Trenches->MapTest_SetSettings(Settings);
			State->Trench = DigTrench(Scenario, *Trenches);
			if (Scenario.Check(State->Trench.IsValid(), TEXT("trench_laid")))
			{
				State->Trench->SetDigSecondsPerMetre(DigSecondsPerMetre);
				Scenario.Track(State->Trench.Get());
			}
		});
	}

	ARTSTrenchModification* SetPositionNow(const FScenario& Scenario)
	{
		UEnemyBaseTrenchComponent* Trenches = GetTrenches(Scenario);
		if (not IsValid(Trenches))
		{
			return nullptr;
		}
		FEnemyBaseTrenchSettings Settings = Trenches->MapTest_GetSettings();
		Settings.bSetTrenchPositions = true;
		Settings.TrenchPositionCooldownSeconds = 0.f;
		Trenches->MapTest_SetSettings(Settings);
		ARTSTrenchModification* Position = Trenches->TrySetTrenchPosition();
		Settings.bSetTrenchPositions = false;
		Trenches->MapTest_SetSettings(Settings);
		return Position;
	}

	void QueueRestoreTrenches(FScenario& Scenario, const TSharedRef<FState>& State)
	{
		Scenario.Do(TEXT("restore trench settings"), [&Scenario, State]
		{
			if (UEnemyBaseTrenchComponent* Trenches = GetTrenches(Scenario))
			{
				Trenches->MapTest_SetSettings(State->SavedTrenchSettings);
			}
		});
	}

	AMissionManager* FindMissionManager(const FScenario& Scenario)
	{
		for (TActorIterator<AMissionManager> Iterator(&Scenario.GetWorld()); Iterator; ++Iterator)
		{
			return *Iterator;
		}
		return nullptr;
	}

	UEnemyUnitAbilityAIComponent* GetAbilityAI(const FScenario& Scenario)
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		return IsValid(Enemy) ? Enemy->GetEnemyUnitAbilityAIComponent() : nullptr;
	}

	void EnableAbilities(FScenario& Scenario, const TSharedRef<FState>& State)
	{
		AMissionManager* Missions = FindMissionManager(Scenario);
		UEnemyUnitAbilityAIComponent* Abilities = GetAbilityAI(Scenario);
		if (not Scenario.Check(IsValid(Missions) && IsValid(Abilities), TEXT("ability_ai")))
		{
			return;
		}
		if (Missions->GetIsGameDifficultyInitialized())
		{
			State->SavedDifficulty = Missions->GetCurrentGameDifficulty();
		}
		Missions->SetMissionDifficulty(IronmanDifficultyPercentage, ERTSGameDifficulty::Ironman);
		State->AbilityHandle = Abilities->OnEnemyUnitAbilityUsedForTest.AddLambda(
			[State](AActor* UnitActor, const EAbilityID, const FVector&)
			{
				if (State->Units.Contains(UnitActor) && not State->AbilityUser.IsValid())
				{
					State->AbilityUser = UnitActor;
				}
			});
	}

	void RestoreAbilities(const FScenario& Scenario, const FState& State)
	{
		if (UEnemyUnitAbilityAIComponent* Abilities = GetAbilityAI(Scenario))
		{
			Abilities->OnEnemyUnitAbilityUsedForTest.Remove(State.AbilityHandle);
		}
		AMissionManager* Missions = FindMissionManager(Scenario);
		if (IsValid(Missions) && State.SavedDifficulty.bIsInitialized)
		{
			Missions->SetMissionDifficulty(State.SavedDifficulty.DifficultyPercentage,
			                               State.SavedDifficulty.DifficultyLevel);
		}
	}

	ATankMaster* GetFirstTank(const FState& State)
	{
		return Cast<ATankMaster>(State.First.Get());
	}

	bool GetIsDugIn(const FState& State)
	{
		const ATankMaster* Tank = GetFirstTank(State);
		if (not IsValid(Tank))
		{
			return false;
		}
		const UDigInComponent* DigIn = Tank->FindComponentByClass<UDigInComponent>();
		return IsValid(DigIn) && DigIn->GetIsDugIn();
	}
}

using namespace RTSCrashSuite;

// A retreat answer arrives after its tanks or hazmats died, and they die again with the orders running.
RTS_CRASH_SCENARIO(FEnemyControlStrategicRetreatAnswer, "Enemy.Strategic.RetreatAnswer", EGroup::Enemy,
                   TEXT("queried"), TEXT("ordered"))
{
	using namespace EnemyControl::Strategic;
	const TSharedRef<FState> State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn"), [&Scenario, State]
	{
		State->First = SpawnEnemy(Scenario, State, TankPath, FVector::ZeroVector);
		State->Second = SpawnEnemy(Scenario, State, TankPath, FVector(0.f, -UnitSpacing, 0.f));
		SpawnEnemy(Scenario, State, HazmatPath, FVector(0.f, UnitSpacing, 0.f));
		SpawnEnemy(Scenario, State, HazmatPath, FVector(0.f, TwoSpacings, 0.f));
	});
	QueueWaitLoaded(Scenario, State);
	Scenario.Do(TEXT("build answer"), [&Scenario, State] { FillRetreatResult(Scenario, *State); });
	Scenario.KillPoint(TEXT("queried"), [State] { return State->GetAlive(); });
	Scenario.Do(TEXT("handle answer"), [&Scenario, State]
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		if (IsValid(Enemy) && IsValid(Enemy->GetEnemyDirectControlComponent()))
		{
			Enemy->GetEnemyDirectControlComponent()->HandleAsyncRetreatGroupResult(State->RetreatResult);
		}
	});
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("check ordered"), [&Scenario]
	{
		const AEnemyController* Enemy = Scenario.GetEnemy();
		const UEnemyDirectControlComponent* DirectControl =
			IsValid(Enemy) ? Enemy->GetEnemyDirectControlComponent() : nullptr;
		(void)Scenario.Check(Scenario.GetHasKilled() || (IsValid(DirectControl)
			                     && not DirectControl->GetRetreatGroupUnitsToExclude().IsEmpty()),
		                     TEXT("group_ordered"));
	});
	Scenario.KillPoint(TEXT("ordered"), [State] { return State->GetAlive(); });
	Scenario.Wait(DirectControlSeconds);
}

// Squads handed to the strategic AI die once they are on its blackboard. (Their classes are loaded by then, so
// registration cannot be caught pending: the squads finish loading inside their spawn.)
RTS_CRASH_SCENARIO(FEnemyControlStrategicDropped, "Enemy.Strategic.DroppedUnitRegistration", EGroup::Enemy,
                   TEXT("registered"))
{
	using namespace EnemyControl::Strategic;
	const TSharedRef<FState> State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn and register"), [&Scenario, State]
	{
		SpawnEnemy(Scenario, State, SquadPath, FVector::ZeroVector);
		SpawnEnemy(Scenario, State, SquadPath, FVector(0.f, UnitSpacing, 0.f));
		const AEnemyController* Enemy = Scenario.GetEnemy();
		UEnemyStrategicAIComponent* Strategic = IsValid(Enemy) ? Enemy->GetEnemyStrategicAIComponent() : nullptr;
		if (not Scenario.Check(IsValid(Strategic), TEXT("strategic_component")))
		{
			return;
		}
		for (AActor* Unit : State->GetAlive())
		{
			Strategic->RegisterDroppedUnitWithBlackboardWhenReady(Unit);
		}
	});
	QueueWaitLoaded(Scenario, State);
	Scenario.Wait(DirectControlSeconds);
	Scenario.KillPoint(TEXT("registered"), [State] { return State->GetAlive(); });
	Scenario.Wait(DirectControlSeconds);
}

// Engineers die with a construction order queued, while building, and while the extra-location search runs.
RTS_CRASH_SCENARIO(FEnemyControlStrategicConstruction, "Enemy.Strategic.FieldConstruction", EGroup::Enemy,
                   TEXT("queued"), TEXT("building"))
{
	using namespace EnemyControl::Strategic;
	const TSharedRef<FState> State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn engineers"), [&Scenario, State]
	{
		SpawnEnemy(Scenario, State, HazmatPath, FVector::ZeroVector);
		SpawnEnemy(Scenario, State, HazmatPath, FVector(0.f, UnitSpacing, 0.f));
	});
	QueueWaitLoaded(Scenario, State);
	Scenario.Do(TEXT("order construction"), [&Scenario, State] { CreateOrder(Scenario, *State); });
	Scenario.KillPoint(TEXT("queued"), [State] { return State->GetAlive(); });
	Scenario.WaitUntil(TEXT("engineers building"), [State]
	{
		return State->GetAlive().IsEmpty() || GetHasActiveCommand(*State, EAbilityID::IdFieldConstruction);
	}, ConstructionTimeoutSeconds);
	Scenario.KillPoint(TEXT("building"), [State] { return State->GetAlive(); });
	Scenario.Wait(AfterConstructionSeconds);
	Scenario.Do(TEXT("restore interval"), [&Scenario]
	{
		if (UEnemyFieldConstructionComponent* Construction = GetConstruction(Scenario))
		{
			Construction->SetFieldConstructionOrderInterval(DefaultConstructionInterval);
		}
	});
}

// The trench the enemy digs is destroyed half dug, or with a position on it; positions are then asked for again.
RTS_CRASH_SCENARIO(FEnemyControlStrategicTrench, "Enemy.Strategic.TrenchDestroyed", EGroup::Enemy,
                   TEXT("digging"), TEXT("positioned"))
{
	using namespace EnemyControl::Strategic;
	const TSharedRef<FState> State = MakeShared<FState>();
	QueueDigTrench(Scenario, State, SlowDigSecondsPerMetre);
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("digging"), [State] { return TArray<AActor*>{State->Trench.Get()}; });
	Scenario.Do(TEXT("ask for a position"), [&Scenario] { (void)SetPositionNow(Scenario); });
	Scenario.Wait(TrenchThinkSeconds);
	QueueRestoreTrenches(Scenario, State);
	// A second, quickly dug trench (the first one when it survived is finished at its own pace).
	QueueDigTrench(Scenario, State, FastDigSecondsPerMetre);
	Scenario.WaitUntil(TEXT("trench dug"), [State]
	{
		const ARTSFieldTrench* Trench = State->Trench.Get();
		return not IsValid(Trench) || not Trench->GetHasUnbuiltPieces();
	}, DigTimeoutSeconds);
	Scenario.Do(TEXT("set a position"), [&Scenario, State]
	{
		State->First = SetPositionNow(Scenario);
		if (Scenario.Check(State->First.IsValid(), TEXT("position_set")))
		{
			Scenario.Track(State->First.Get());
		}
	});
	Scenario.KillPoint(TEXT("positioned"), [State] { return TArray<AActor*>{State->Trench.Get(), State->First.Get()}; });
	Scenario.Do(TEXT("ask again"), [&Scenario] { (void)SetPositionNow(Scenario); });
	Scenario.Wait(TrenchThinkSeconds);
	QueueRestoreTrenches(Scenario, State);
}

// The ability AI's caster or its target dies while the ability it ordered is running.
RTS_CRASH_SCENARIO(FEnemyControlStrategicAbility, "Enemy.Strategic.UnitAbility", EGroup::Enemy,
                   TEXT("caster"), TEXT("target"))
{
	using namespace EnemyControl::Strategic;
	const TSharedRef<FState> State = MakeShared<FState>();
	Scenario.Do(TEXT("spawn fight"), [&Scenario, State]
	{
		EnableAbilities(Scenario, State);
		SpawnEnemy(Scenario, State, SquadPath, FVector::ZeroVector);
		SpawnEnemy(Scenario, State, SquadPath, FVector(0.f, UnitSpacing, 0.f));
		State->Second = Scenario.SpawnUnit(PlayerSquadPath, HumanPlayer,
		                                   Scenario.GetGround(FVector(AbilityTargetDistance, 0.f, 0.f)));
		State->Third = Scenario.SpawnUnit(PlayerSquadPath, HumanPlayer,
		                                  Scenario.GetGround(FVector(AbilityTargetDistance, UnitSpacing, 0.f)));
	});
	Scenario.WaitUntil(TEXT("ability used"), [State]
	{
		return State->AbilityUser.IsValid() || State->GetAlive().IsEmpty();
	}, AbilityTimeoutSeconds);
	Scenario.KillPoint(TEXT("caster"), [State] { return TArray<AActor*>{State->AbilityUser.Get()}; });
	Scenario.KillPoint(TEXT("target"), [State] { return TArray<AActor*>{State->Second.Get(), State->Third.Get()}; });
	Scenario.Wait(AbilityAfterSeconds);
	Scenario.Do(TEXT("restore difficulty"), [&Scenario, State] { RestoreAbilities(Scenario, *State); });
}

// A watched dug-in tank dies while digging, and once the contact warning watches it.
RTS_CRASH_SCENARIO(FEnemyControlStrategicDugIn, "Enemy.Strategic.DugInWarning", EGroup::Enemy,
                   TEXT("digging"), TEXT("watched"))
{
	using namespace EnemyControl::Strategic;
	const TSharedRef<FState> State = MakeShared<FState>();
	const auto DigInNewTank = [&Scenario, State]
	{
		State->First = SpawnEnemy(Scenario, State, DugInTankPath, FVector::ZeroVector);
	};
	const auto OrderDigIn = [&Scenario, State]
	{
		if (ATankMaster* Tank = GetFirstTank(*State))
		{
			(void)Scenario.Check(Tank->DigIn(true) == ECommandQueueError::NoError, TEXT("dig_in_ordered"));
		}
	};
	Scenario.Do(TEXT("spawn"), DigInNewTank);
	Scenario.Wait(DigInDelaySeconds);
	Scenario.Do(TEXT("dig in"), OrderDigIn);
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("digging"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.WaitUntil(TEXT("dug in"), [State] { return not State->First.IsValid() || GetIsDugIn(*State); },
	                   DigInTimeoutSeconds);
	Scenario.Do(TEXT("check watched"), [&Scenario]
	{
		const UDugInContactWarningSubsystem* Warning = UDugInContactWarningSubsystem::Get(&Scenario.GetWorld());
		(void)Scenario.Check(Scenario.GetHasKilled() || (IsValid(Warning) && Warning->GetNumWatchedTanks() > 0),
		                     TEXT("tank_watched"));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("watched"), [State] { return TArray<AActor*>{State->First.Get()}; });
	Scenario.Wait(WarningSeconds);
}

#endif // RTS_WITH_CRASH_SUITE
