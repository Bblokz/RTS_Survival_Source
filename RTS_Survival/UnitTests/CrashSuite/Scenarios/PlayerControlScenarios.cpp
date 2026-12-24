// Copyright (C) Bas Blokzijl - All rights reserved.

// The player's hands on units that die: selection and its UI, control groups, queued orders, minimap orders,
// research that applies to living units, and previews or armed abilities whose unit is gone.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommandRouter.h"
#include "RTS_Survival/Player/PlayerControlGroupManager/PlayerControlGroupManager.h"
#include "RTS_Survival/Player/PlayerTechManager/PlayerTechManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSCrashSuite::Training::PlayerControl
{
	const TCHAR* const GermanSquadPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const GermanTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	const TCHAR* const EnemyTankPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const EnemySquadPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");
	const TCHAR* const GermanHqPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/SKDFZ-7/Ger_HQ_Truck.Ger_HQ_Truck_C");

	constexpr int32 HumanPlayer = 1;
	constexpr int32 EnemyPlayer = 2;
	constexpr int32 TestGroup = 3;
	constexpr int32 AbilitySlots = 12;
	constexpr float UnitSpacing = 600.f;
	constexpr float EnemyDistance = 2200.f;
	constexpr float MarchDistance = 2000.f;
	constexpr float SquadLoadSeconds = 1.5f;
	constexpr float SettleSeconds = 0.5f;
	constexpr float ResearchSeconds = 1.f;
	constexpr float ResearchTimeoutSeconds = 10.f;
	constexpr float AfterKillSeconds = 3.f;

	struct FArmyState
	{
		TArray<TWeakObjectPtr<AActor>> Units;
		TArray<TWeakObjectPtr<AActor>> Enemies;
		ETechnology Technology = ETechnology::Tech_NONE;
	};

	int32 GRunCounter = 0;

	TArray<AActor*> Resolve(const TArray<TWeakObjectPtr<AActor>>& Weak)
	{
		TArray<AActor*> Actors;
		for (const TWeakObjectPtr<AActor>& Actor : Weak)
		{
			if (Actor.IsValid())
			{
				Actors.Add(Actor.Get());
			}
		}
		return Actors;
	}

	void SpawnArmy(FScenario& Scenario, FArmyState& State)
	{
		const TCHAR* const Paths[] = {GermanSquadPath, GermanTankPath, GermanSquadPath, GermanTankPath};
		int32 Index = 0;
		for (const TCHAR* Path : Paths)
		{
			const FVector Location = Scenario.GetGround(FVector(0.f, Index++ * UnitSpacing, 0.f));
			State.Units.Add(Scenario.SpawnUnit(Path, HumanPlayer, Location));
		}
	}

	void SpawnEnemies(FScenario& Scenario, FArmyState& State)
	{
		const TCHAR* const Paths[] = {EnemyTankPath, EnemySquadPath, EnemyTankPath};
		int32 Index = 0;
		for (const TCHAR* Path : Paths)
		{
			const FVector Location = Scenario.GetGround(FVector(EnemyDistance, Index++ * UnitSpacing, 0.f));
			State.Enemies.Add(Scenario.SpawnUnit(Path, EnemyPlayer, Location));
		}
	}

	void AddArmy(FScenario& Scenario, const TSharedRef<FArmyState>& State)
	{
		Scenario.Do(TEXT("spawn army"), [&Scenario, State]
		{
			++GRunCounter;
			SpawnArmy(Scenario, *State);
		});
		Scenario.Wait(SquadLoadSeconds);
	}

	// Selects the living units as a drag over them would.
	void SelectArmy(const FScenario& Scenario, const FArmyState& State)
	{
		ACPPController* Player = Scenario.GetPlayer();
		if (not IsValid(Player))
		{
			return;
		}
		TArray<ASquadUnit*> Soldiers;
		TArray<ASelectablePawnMaster*> Pawns;
		for (AActor* Unit : Resolve(State.Units))
		{
			if (not RTSFunctionLibrary::RTSIsValid(Unit))
			{
				continue;
			}
			if (ASquadController* Squad = Cast<ASquadController>(Unit))
			{
				Soldiers.Append(Squad->GetSquadUnitsChecked());
				continue;
			}
			if (ASelectablePawnMaster* Pawn = Cast<ASelectablePawnMaster>(Unit))
			{
				Pawns.Add(Pawn);
			}
		}
		Player->SelectUnitsFromMarquee(Soldiers, {}, Pawns);
	}

	void CheckArmyIsSelected(FScenario& Scenario)
	{
		const ACPPController* Player = Scenario.GetPlayer();
		(void)Scenario.Check(Scenario.GetHasKilled() || (IsValid(Player) && not Player->TSelectedPawnMasters.IsEmpty()
			                     && not Player->TSelectedSquadControllers.IsEmpty()), TEXT("army_selected"));
	}

	void ResetSelection(const FScenario& Scenario)
	{
		if (ACPPController* Player = Scenario.GetPlayer())
		{
			Player->ResetSelectionArrays();
		}
	}

	void SaveControlGroup(const FScenario& Scenario)
	{
		const ACPPController* Player = Scenario.GetPlayer();
		UPlayerControlGroupManager* Groups = IsValid(Player)
			                                     ? Player->FindComponentByClass<UPlayerControlGroupManager>()
			                                     : nullptr;
		if (not IsValid(Groups))
		{
			return;
		}
		AActor* AddedActor = nullptr;
		constexpr bool bIsHoldingShift = false;
		constexpr bool bIsHoldingControl = true;
		(void)Groups->UseControlGroup(TestGroup, bIsHoldingShift, bIsHoldingControl, AddedActor);
	}

	// Returns how many units accepted the order.
	uint32 OrderLivingUnits(const FScenario& Scenario, const FArmyState& State, const ERTSUnitOrderKind OrderKind,
	                      AActor* Target, const uint16 Flags)
	{
		ACPPController* Player = Scenario.GetPlayer();
		if (not IsValid(Player))
		{
			return 0;
		}
		FRTSPlayerCommand Command;
		Command.Type = OrderKind == ERTSUnitOrderKind::None
			               ? ERTSPlayerCommandType::MoveUnits
			               : ERTSPlayerCommandType::UnitOrder;
		Command.UnitOrderKind = OrderKind;
		Command.Flags = Flags;
		Command.Target.Actor = Target;
		int32 Index = 0;
		for (AActor* Unit : Resolve(State.Units))
		{
			if (not RTSFunctionLibrary::RTSIsValid(Unit))
			{
				continue;
			}
			FRTSPlayerCommandUnit& Entry = Command.Units.AddDefaulted_GetRef();
			Entry.Unit.Actor = Unit;
			Entry.Location = Scenario.GetGround(FVector(MarchDistance, Index++ * UnitSpacing, 0.f));
		}
		if (Command.Units.IsEmpty())
		{
			return 0;
		}
		FRTSPlayerCommandResult Result;
		FRTSPlayerCommandRouter::Submit(*Player, Command, Result);
		return Result.NumAccepted;
	}

	// Move, attack three targets in turn, move on: all but the first wait in the command queue.
	void QueueOrders(FScenario& Scenario, const FArmyState& State)
	{
		uint32 AcceptedAttacks = 0;
		OrderLivingUnits(Scenario, State, ERTSUnitOrderKind::None, nullptr, RTSPlayerCommandFlags::ResetQueue);
		for (AActor* Enemy : Resolve(State.Enemies))
		{
			AcceptedAttacks += OrderLivingUnits(Scenario, State, ERTSUnitOrderKind::AttackActor, Enemy, 0);
		}
		(void)Scenario.Check(AcceptedAttacks > 0, TEXT("attack_orders_queued"));
		OrderLivingUnits(Scenario, State, ERTSUnitOrderKind::None, nullptr, 0);
	}

	void CycleSelectionUI(const FScenario& Scenario, const FArmyState& State)
	{
		ACPPController* Player = Scenario.GetPlayer();
		if (not IsValid(Player))
		{
			return;
		}
		for (AActor* Unit : Resolve(State.Units))
		{
			const URTSComponent* RtsComponent = Unit->FindComponentByClass<URTSComponent>();
			if (not RTSFunctionLibrary::RTSIsValid(Unit) || not IsValid(RtsComponent))
			{
				continue;
			}
			const FTrainingOption Option = RtsComponent->GetUnitTrainingOption();
			(void)Player->TryAdvancePrimaryToUnitType(Option, 0);
			Player->SelectOnScreenUnitsOfType(Option, 0);
			Player->OnlySelectUnitsOfType(Option);
			Player->RemoveUnitAtIndex(Option, 0);
			return;
		}
	}

	// Presses the ability button of the primary selected unit that holds this ability.
	bool ActivateAbility(const FScenario& Scenario, AActor* Unit, const EAbilityID Ability)
	{
		ACPPController* Player = Scenario.GetPlayer();
		ICommands* Commands = Cast<ICommands>(Unit);
		if (not IsValid(Player) || Commands == nullptr)
		{
			return false;
		}
		const TArray<EAbilityID> Abilities = Commands->GetUnitAbilities();
		const int32 Index = Abilities.IndexOfByKey(Ability);
		if (Index == INDEX_NONE || Index >= AbilitySlots)
		{
			return false;
		}
		Player->ActivateActionButton(Index);
		return true;
	}

	// Cancels an armed ability or a preview with the escape key; the press opens the menu when neither is left.
	void PressEscapeToCancel(const FScenario& Scenario)
	{
		ACPPController* Player = Scenario.GetPlayer();
		UFunction* Escape = IsValid(Player) ? Player->FindFunction(TEXT("OnHitEscape")) : nullptr;
		if (Escape == nullptr)
		{
			return;
		}
		Player->ProcessEvent(Escape, nullptr);
		Player->CloseEscapeMenu();
	}

	// Field modification kits only: they are never written to the player's saved profile.
	ETechnology ChooseTechnology()
	{
		const ETechnology Technologies[] = {
			ETechnology::Tech_FieldKit_HatchGunnerMG42, ETechnology::Tech_FieldKit_FastUnload,
			ETechnology::Tech_FieldKit_ElectricTurretDrive, ETechnology::Tech_FieldKit_RadixRepairCell,
			ETechnology::Tech_FieldKit_RadixFuelInjection, ETechnology::Tech_FieldKit_RoofGrenadeLauncher,
			ETechnology::Tech_FieldKit_BurrowerStG44, ETechnology::Tech_FieldKit_RecoveryCrews,
			ETechnology::Tech_FieldKit_RoofShrapnel
		};
		return Technologies[GRunCounter % static_cast<int32>(UE_ARRAY_COUNT(Technologies))];
	}

	UPlayerTechManager* GetTechManager(const FScenario& Scenario)
	{
		const ACPPController* Player = Scenario.GetPlayer();
		return IsValid(Player) ? Player->FindComponentByClass<UPlayerTechManager>() : nullptr;
	}
}

using namespace RTSCrashSuite;

// Selected units die, their group is saved and recalled, and the recalled group gets an order.
RTS_CRASH_SCENARIO(FTrainingControlGroups, "Training.Player.ControlGroups", EGroup::Field, TEXT("selected"),
                   TEXT("grouped"), TEXT("recalled"))
{
	using namespace Training::PlayerControl;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	AddArmy(Scenario, State);
	Scenario.Do(TEXT("select"), [&Scenario, State]
	{
		SelectArmy(Scenario, *State);
		CheckArmyIsSelected(Scenario);
	});
	Scenario.KillPoint(TEXT("selected"), [State] { return Resolve(State->Units); });
	Scenario.Do(TEXT("save group"), [&Scenario] { SaveControlGroup(Scenario); });
	Scenario.KillPoint(TEXT("grouped"), [State] { return Resolve(State->Units); });
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("recall group"), [&Scenario]
	{
		ResetSelection(Scenario);
		if (ACPPController* Player = Scenario.GetPlayer())
		{
			Player->UseControlGroupFromUI(TestGroup);
		}
	});
	Scenario.KillPoint(TEXT("recalled"), [State] { return Resolve(State->Units); });
	Scenario.Do(TEXT("order the group"), [&Scenario, State]
	{
		OrderLivingUnits(Scenario, *State, ERTSUnitOrderKind::None, nullptr, RTSPlayerCommandFlags::ResetQueue);
		if (ACPPController* Player = Scenario.GetPlayer())
		{
			Player->UseControlGroupFromUI(TestGroup);
		}
	});
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("empty group and selection"), [&Scenario]
	{
		ResetSelection(Scenario);
		SaveControlGroup(Scenario);
	});
}

// Targets of orders that still wait in the queue die; then the units that hold the queue die.
RTS_CRASH_SCENARIO(FTrainingQueuedTargets, "Training.Player.QueuedTargets", EGroup::Field, TEXT("queued"),
                   TEXT("running"))
{
	using namespace Training::PlayerControl;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	AddArmy(Scenario, State);
	Scenario.Do(TEXT("queue orders"), [&Scenario, State]
	{
		SpawnEnemies(Scenario, *State);
		SelectArmy(Scenario, *State);
		QueueOrders(Scenario, *State);
	});
	// Reverse order: with one victim it is the last target of the queue that dies, not the current one.
	Scenario.KillPoint(TEXT("queued"), [State]
	{
		TArray<AActor*> Targets = Resolve(State->Enemies);
		Algo::Reverse(Targets);
		return Targets;
	});
	Scenario.Wait(AfterKillSeconds);
	Scenario.KillPoint(TEXT("running"), [State] { return Resolve(State->Units); });
	Scenario.Do(TEXT("queue one more"), [&Scenario, State]
	{
		OrderLivingUnits(Scenario, *State, ERTSUnitOrderKind::None, nullptr, 0);
	});
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("reset selection"), [&Scenario] { ResetSelection(Scenario); });
}

// A minimap order to a mixed selection, of which units die on the way; the next order goes to the same selection.
RTS_CRASH_SCENARIO(FTrainingMinimapOrder, "Training.Player.MinimapOrder", EGroup::Field, TEXT("selected"),
                   TEXT("moving"))
{
	using namespace Training::PlayerControl;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	AddArmy(Scenario, State);
	Scenario.Do(TEXT("select"), [&Scenario, State] { SelectArmy(Scenario, *State); });
	Scenario.KillPoint(TEXT("selected"), [State] { return Resolve(State->Units); });
	const auto OrderByMinimap = [&Scenario](const float Distance)
	{
		if (ACPPController* Player = Scenario.GetPlayer())
		{
			Player->IssueMiniMapMoveOrder(Scenario.GetGround(FVector(Distance, 0.f, 0.f)));
		}
	};
	Scenario.Do(TEXT("first order"), [OrderByMinimap] { OrderByMinimap(MarchDistance); });
	Scenario.WaitUntil(TEXT("army moves"), [State]
	{
		const TArray<AActor*> Units = Resolve(State->Units);
		// After the selection died nothing has to move.
		return Units.IsEmpty() || Units.ContainsByPredicate([](AActor* Unit)
		{
			return Unit->IsA<ATankMaster>() && (not RTSFunctionLibrary::RTSIsValid(Unit)
				|| not Unit->GetVelocity().IsNearlyZero());
		});
	}, ResearchTimeoutSeconds);
	Scenario.KillPoint(TEXT("moving"), [State] { return Resolve(State->Units); });
	Scenario.Do(TEXT("second order"), [OrderByMinimap] { OrderByMinimap(EnemyDistance); });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("reset selection"), [&Scenario] { ResetSelection(Scenario); });
}

// The shown (primary) unit dies under the bottom UI, then the player clicks through the selection tiles.
RTS_CRASH_SCENARIO(FTrainingSelectionUI, "Training.Player.SelectionUI", EGroup::Field, TEXT("shown"))
{
	using namespace Training::PlayerControl;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	AddArmy(Scenario, State);
	Scenario.Do(TEXT("select"), [&Scenario, State] { SelectArmy(Scenario, *State); });
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("shown"), [State] { return Resolve(State->Units); });
	Scenario.Do(TEXT("click the tiles"), [&Scenario, State] { CycleSelectionUI(Scenario, *State); });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("click again"), [&Scenario, State] { CycleSelectionUI(Scenario, *State); });
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("reset selection"), [&Scenario] { ResetSelection(Scenario); });
}

// An attack ability waits for its click while the unit that armed it dies.
RTS_CRASH_SCENARIO(FTrainingArmedAbility, "Training.Player.ArmedAbility", EGroup::Field, TEXT("armed"))
{
	using namespace Training::PlayerControl;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	Scenario.Do(TEXT("spawn tank"), [&Scenario, State]
	{
		State->Units.Add(Scenario.SpawnUnit(GermanTankPath, HumanPlayer, Scenario.GetGround(FVector::ZeroVector)));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("arm attack"), [&Scenario, State]
	{
		SelectArmy(Scenario, *State);
		const TArray<AActor*> Units = Resolve(State->Units);
		(void)Scenario.Check(not Units.IsEmpty() && ActivateAbility(Scenario, Units[0], EAbilityID::IdAttack),
		                     TEXT("attack_armed"));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("armed"), [State] { return Resolve(State->Units); });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("cancel and reset"), [&Scenario]
	{
		PressEscapeToCancel(Scenario);
		ResetSelection(Scenario);
	});
}

// The truck whose building preview follows the cursor dies, also by removal without its death path.
RTS_CRASH_SCENARIO(FTrainingBuildPreview, "Training.Player.BuildingPreview", EGroup::Field, TEXT("previewing"))
{
	using namespace Training::PlayerControl;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	Scenario.Do(TEXT("spawn truck"), [&Scenario, State]
	{
		State->Units.Add(Scenario.SpawnUnit(GermanHqPath, HumanPlayer, Scenario.GetGround(FVector::ZeroVector)));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.Do(TEXT("start preview"), [&Scenario, State]
	{
		ACPPController* Player = Scenario.GetPlayer();
		const TArray<AActor*> Units = Resolve(State->Units);
		if (not Scenario.Check(IsValid(Player) && not Units.IsEmpty(), TEXT("truck_spawned")))
		{
			return;
		}
		Player->SelectSingleUnitFromUI(Units[0]);
		(void)Scenario.Check(ActivateAbility(Scenario, Units[0], EAbilityID::IdCreateBuilding),
		                     TEXT("preview_started"));
	});
	Scenario.Wait(SettleSeconds);
	Scenario.KillPoint(TEXT("previewing"), [State] { return Resolve(State->Units); });
	Scenario.Wait(AfterKillSeconds);
	Scenario.Do(TEXT("cancel and reset"), [&Scenario]
	{
		PressEscapeToCancel(Scenario);
		ResetSelection(Scenario);
	});
}

// Units die while a research runs and while its effect asset loads and is applied to them. A technology stays
// researched for the whole process, so later runs take another one until the list is used up.
RTS_CRASH_SCENARIO(FTrainingResearch, "Training.Player.Research", EGroup::Field, TEXT("researching"),
                   TEXT("applying"))
{
	using namespace Training::PlayerControl;
	const TSharedRef<FArmyState> State = MakeShared<FArmyState>();
	AddArmy(Scenario, State);
	Scenario.Do(TEXT("start research"), [&Scenario, State]
	{
		UPlayerTechManager* Tech = GetTechManager(Scenario);
		if (not Scenario.Check(IsValid(Tech), TEXT("tech_manager")))
		{
			return;
		}
		State->Technology = ChooseTechnology();
		if (Tech->GetIsTechnologyResearchedOrPending(State->Technology))
		{
			return;
		}
		(void)Scenario.Check(Tech->TryPayAndStartResearch(State->Technology, {}, ResearchSeconds),
		                     TEXT("research_started"));
	});
	Scenario.KillPoint(TEXT("researching"), [State] { return Resolve(State->Units); });
	Scenario.WaitUntil(TEXT("research done"), [&Scenario, State]
	{
		const UPlayerTechManager* Tech = GetTechManager(Scenario);
		return not IsValid(Tech) || not Tech->GetIsResearchInProgress(State->Technology);
	}, ResearchTimeoutSeconds);
	Scenario.KillPoint(TEXT("applying"), [State] { return Resolve(State->Units); });
	Scenario.Wait(AfterKillSeconds);
}

#endif // RTS_WITH_CRASH_SUITE
