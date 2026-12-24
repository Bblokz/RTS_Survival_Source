// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourVehicleStunned/BehVehicleStunned.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadKnockedDown.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadShocked.h"
#include "RTS_Survival/Behaviours/Derived/Suppression/BehSquadSuppressed.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceComponent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/MedicComponent/MedicComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace RTSCrashSuite::Weapons::Behaviour
{
#define RTS_CRASH_BLUEPRINTS "/Game/RTS_Survival/Blueprints/"
#define RTS_CRASH_VEHICLES RTS_CRASH_BLUEPRINTS "GroundVehicles/TrackBasedVehicle/"
#define RTS_CRASH_BEHAVIOURS RTS_CRASH_BLUEPRINTS "Behaviours/"

	const TCHAR* const T34Path = TEXT(RTS_CRASH_VEHICLES "Rus_Medium/T34/Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const PanzerIVPath = TEXT(
		RTS_CRASH_VEHICLES "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	const TCHAR* const CommanderTankPath = TEXT(
		RTS_CRASH_VEHICLES
		"Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_Commander.Ger_Vehicle_PanzerIV_Commander_C");
	const TCHAR* const AmbulancePath = TEXT(
		RTS_CRASH_VEHICLES
		"Ger_ArmoredCar/Sdkfz-250/Ger_ArmoredCar_Sdkfz250_ArmouredAmbulance."
		"Ger_ArmoredCar_Sdkfz250_ArmouredAmbulance_C");
	const TCHAR* const MauserPath = TEXT(RTS_CRASH_BLUEPRINTS "Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");
	const TCHAR* const MedicSquadPath = TEXT(
		RTS_CRASH_BLUEPRINTS
		"Squads/Ger/Barracks_Infantry/Scavengers/Squad_Ger_MedicScavengers.Squad_Ger_MedicScavengers_C");

	const TCHAR* const TickHealPath = TEXT(
		RTS_CRASH_BEHAVIOURS "Healing/Behaviour_TickHeal_10_3Sec.Behaviour_TickHeal_10_3Sec_C");
	const TCHAR* const TickRepairPath = TEXT(
		RTS_CRASH_BEHAVIOURS "Healing/Behaviour_TickRepair_10_INF.Behaviour_TickRepair_10_INF_C");
	const TCHAR* const DamageBuffPath = TEXT(
		RTS_CRASH_BEHAVIOURS "Weapon/BP_Beh_20PercDamage.BP_Beh_20PercDamage_C");
	const TCHAR* const FastReloadPath = TEXT(
		RTS_CRASH_BEHAVIOURS "Weapon/BP_Beh_Weapon_FastReload.BP_Beh_Weapon_FastReload_C");
	const TCHAR* const PulseRepairPath = TEXT(
		RTS_CRASH_BEHAVIOURS "PulseBeh/BP_Beh_PulseRepair.BP_Beh_PulseRepair_C");
	const TCHAR* const StressPath = TEXT(RTS_CRASH_BEHAVIOURS "Stress/BP_InfantryStress.BP_InfantryStress_C");
	const TCHAR* const EngineFirePath = TEXT(
		RTS_CRASH_BLUEPRINTS "GroundVehicles/ModuleSystem/EngineFire/Beh_EngineFireHeavy.Beh_EngineFireHeavy_C");

#undef RTS_CRASH_BLUEPRINTS
#undef RTS_CRASH_VEHICLES
#undef RTS_CRASH_BEHAVIOURS

	constexpr int32 FriendPlayer = 1;
	constexpr int32 FoePlayer = 2;
	constexpr float Spacing = 450.f;
	constexpr float FoeDistance = 1800.f;
	constexpr float MoveDistance = 2500.f;
	constexpr float LoadTimeoutSeconds = 20.f;
	constexpr float EventTimeoutSeconds = 20.f;
	// The behaviour component ticks every 2 s unless a behaviour asks for more.
	constexpr float BehaviourTickSeconds = 2.2f;
	constexpr float ShortStunSeconds = 2.f;
	constexpr float InjuredHealthFraction = 0.25f;
	constexpr float AlmostDeadHealth = 1.f;
	constexpr int32 HighestRankIndex = 4;

	struct FUnits
	{
		TWeakObjectPtr<AActor> Main;
		TArray<TWeakObjectPtr<AActor>> Others;
		int32 BaselineBehaviours = 0;

		TArray<AActor*> GetOthers() const
		{
			TArray<AActor*> Alive;
			for (const TWeakObjectPtr<AActor>& Other : Others)
			{
				if (Other.IsValid())
				{
					Alive.Add(Other.Get());
				}
			}
			return Alive;
		}
	};

	bool GetIsLoaded(const TWeakObjectPtr<AActor>& Unit)
	{
		if (not Unit.IsValid())
		{
			return true;
		}
		const ASquadController* Squad = Cast<ASquadController>(Unit.Get());
		return not IsValid(Squad) || Squad->GetIsSquadFullyLoadedAndInitialized();
	}

	bool GetAreAllLoaded(const TSharedRef<FUnits>& Units)
	{
		for (const TWeakObjectPtr<AActor>& Other : Units->Others)
		{
			if (not GetIsLoaded(Other))
			{
				return false;
			}
		}
		return GetIsLoaded(Units->Main);
	}

	TArray<ASquadUnit*> GetSoldiers(const TWeakObjectPtr<AActor>& Unit)
	{
		ASquadController* Squad = Cast<ASquadController>(Unit.Get());
		if (not IsValid(Squad))
		{
			return {};
		}
		return Squad->GetSquadUnitsChecked();
	}

	UBehaviourComp* GetBehaviourComp(const TWeakObjectPtr<AActor>& Unit)
	{
		if (not Unit.IsValid())
		{
			return nullptr;
		}
		const ASquadController* Squad = Cast<ASquadController>(Unit.Get());
		if (IsValid(Squad))
		{
			return Squad->GetBehaviourComponentOfSquad();
		}
		return Unit->FindComponentByClass<UBehaviourComp>();
	}

	bool GetIsAnySoldierSuppressed(const TWeakObjectPtr<AActor>& Squad)
	{
		for (const ASquadUnit* Soldier : GetSoldiers(Squad))
		{
			if (IsValid(Soldier) && Soldier->GetIsSuppressed())
			{
				return true;
			}
		}
		return false;
	}

	bool GetHasBehaviour(const TWeakObjectPtr<AActor>& Unit, const TSubclassOf<UBehaviour> Class)
	{
		const UBehaviourComp* Comp = GetBehaviourComp(Unit);
		return IsValid(Comp) && IsValid(Comp->GetBehaviourByClass(Class));
	}

	int32 CountBehaviours(const TWeakObjectPtr<AActor>& Unit)
	{
		const UBehaviourComp* Comp = GetBehaviourComp(Unit);
		int32 Count = IsValid(Comp) ? Comp->GetBehaviours().Num() : 0;
		for (const ASquadUnit* Soldier : GetSoldiers(Unit))
		{
			const UBehaviourComp* SoldierComp = IsValid(Soldier)
				                                    ? Soldier->FindComponentByClass<UBehaviourComp>()
				                                    : nullptr;
			Count += IsValid(SoldierComp) ? SoldierComp->GetBehaviours().Num() : 0;
		}
		return Count;
	}

	int32 CountBehavioursOfOthers(const TSharedRef<FUnits>& Units)
	{
		int32 Count = 0;
		for (const TWeakObjectPtr<AActor>& Other : Units->Others)
		{
			Count += CountBehaviours(Other);
		}
		return Count;
	}

	TSubclassOf<UBehaviour> LoadBehaviour(FScenario& Scenario, const TCHAR* Path)
	{
		UClass* Class = LoadClass<UBehaviour>(nullptr, Path);
		(void)Scenario.Check(IsValid(Class), FString::Printf(TEXT("behaviour_loads:%s"), Path));
		return Class;
	}

	void AddBehaviourTo(FScenario& Scenario, const TWeakObjectPtr<AActor>& Unit, const TSubclassOf<UBehaviour> Class)
	{
		UBehaviourComp* Comp = GetBehaviourComp(Unit);
		if (IsValid(Comp) && IsValid(Class))
		{
			Comp->AddBehaviour(Class);
			return;
		}
		(void)Scenario.Check(Scenario.GetHasKilled(), TEXT("behaviour_component_and_class"));
	}

	void SpawnUnits(FScenario& Scenario, const TSharedRef<FUnits>& Units, const TCHAR* MainPath,
	                const TArray<const TCHAR*>& OtherPaths, const int32 OtherPlayer, const float Distance)
	{
		Scenario.Do(TEXT("spawn"), [&Scenario, Units, MainPath, OtherPaths, OtherPlayer, Distance]
		{
			Units->Main = Scenario.SpawnUnit(MainPath, FriendPlayer, Scenario.GetGround(FVector::ZeroVector));
			for (int32 Index = 0; Index < OtherPaths.Num(); ++Index)
			{
				const FVector Offset(Distance, Spacing * Index, 0.f);
				Units->Others.Add(Scenario.SpawnUnit(OtherPaths[Index], OtherPlayer, Scenario.GetGround(Offset)));
			}
		});
	}

	void WaitLoaded(FScenario& Scenario, const TSharedRef<FUnits>& Units)
	{
		Scenario.WaitUntil(TEXT("loaded"), [Units] { return GetAreAllLoaded(Units); }, LoadTimeoutSeconds);
		Scenario.Wait(0.5f);
	}

	FVictimGetter MainVictim(const TSharedRef<FUnits>& Units)
	{
		return [Units] { return TArray<AActor*>{Units->Main.Get()}; };
	}

	FVictimGetter OtherVictims(const TSharedRef<FUnits>& Units)
	{
		return [Units] { return Units->GetOthers(); };
	}

	/** Add, swap, remove and refresh on a firing tank while its component ticks them; then it or its target dies. */
	void BuildBehaviourChurn(FScenario& Scenario)
	{
		const TSharedRef<FUnits> Units = MakeShared<FUnits>();
		SpawnUnits(Scenario, Units, PanzerIVPath, {T34Path, T34Path}, FoePlayer, FoeDistance);
		WaitLoaded(Scenario, Units);
		Scenario.Do(TEXT("add behaviours and attack"), [&Scenario, Units]
		{
			for (const TCHAR* Path : {TickHealPath, TickRepairPath, DamageBuffPath, FastReloadPath})
			{
				AddBehaviourTo(Scenario, Units->Main, LoadBehaviour(Scenario, Path));
			}
			ICommands* Commands = Cast<ICommands>(Units->Main.Get());
			if (Commands != nullptr && Units->Others.Num() > 0 && Units->Others[0].IsValid())
			{
				Commands->AttackActor(Units->Others[0].Get(), true);
			}
			(void)Scenario.Check(CountBehaviours(Units->Main) >= 4, TEXT("behaviours_active"));
		});
		Scenario.KillPoint(TEXT("same_frame"), MainVictim(Units));
		Scenario.Wait(BehaviourTickSeconds);
		Scenario.KillPoint(TEXT("ticking"), MainVictim(Units));
		Scenario.Do(TEXT("swap and refresh"), [&Scenario, Units]
		{
			UBehaviourComp* Comp = GetBehaviourComp(Units->Main);
			if (not IsValid(Comp))
			{
				return;
			}
			Comp->SwapBehaviour(LoadBehaviour(Scenario, DamageBuffPath), LoadBehaviour(Scenario, FastReloadPath));
			AddBehaviourTo(Scenario, Units->Main, LoadBehaviour(Scenario, TickHealPath));
			Comp->RefreshAllBehaviours();
		});
		Scenario.KillPoint(TEXT("target_dies"), OtherVictims(Units));
		// Past the 3 s lifetime of the timed heal, so it expires on the survivors.
		Scenario.Wait(2.f * BehaviourTickSeconds);
		Scenario.KillPoint(TEXT("expired"), MainVictim(Units));
		Scenario.Wait(1.f);
	}

	/** An engine fire kills its own tank inside the behaviour tick, with other behaviours queued after it. */
	void BuildKilledByOwnBehaviour(FScenario& Scenario)
	{
		const TSharedRef<FUnits> Units = MakeShared<FUnits>();
		SpawnUnits(Scenario, Units, PanzerIVPath, {T34Path}, FoePlayer, FoeDistance);
		WaitLoaded(Scenario, Units);
		Scenario.Do(TEXT("set on fire"), [&Scenario, Units]
		{
			UHealthComponent* Health = Units->Main.IsValid()
				                           ? Units->Main->FindComponentByClass<UHealthComponent>()
				                           : nullptr;
			if (not Scenario.Check(IsValid(Health), TEXT("tank_health")))
			{
				return;
			}
			Health->SetCurrentHealth(AlmostDeadHealth);
			for (const TCHAR* Path : {EngineFirePath, TickRepairPath, DamageBuffPath, TickHealPath})
			{
				AddBehaviourTo(Scenario, Units->Main, LoadBehaviour(Scenario, Path));
			}
		});
		Scenario.Wait(0.3f);
		Scenario.KillPoint(TEXT("burning"), MainVictim(Units));
		Scenario.WaitUntil(TEXT("fire kills the tank"), [&Scenario, Units]
		{
			const UHealthComponent* Health =
				Units->Main.IsValid() ? Units->Main->FindComponentByClass<UHealthComponent>() : nullptr;
			return Scenario.GetHasKilled() || not IsValid(Health) || Health->GetCurrentHealth() <= 0.f;
		}, EventTimeoutSeconds);
		Scenario.Wait(2.f * BehaviourTickSeconds);
	}

	void InjureSoldiers(const TWeakObjectPtr<AActor>& Squad)
	{
		for (const ASquadUnit* Soldier : GetSoldiers(Squad))
		{
			UHealthComponent* Health = IsValid(Soldier) ? Soldier->GetHealthComponent() : nullptr;
			if (IsValid(Health))
			{
				Health->SetCurrentHealth(Health->GetCurrentHealth() * InjuredHealthFraction);
			}
		}
	}

	float GetSoldierHealthOfOthers(const TSharedRef<FUnits>& Units)
	{
		float Total = 0.f;
		for (const TWeakObjectPtr<AActor>& Other : Units->Others)
		{
			for (const ASquadUnit* Soldier : GetSoldiers(Other))
			{
				const UHealthComponent* Health =
					IsValid(Soldier) ? Soldier->FindComponentByClass<UHealthComponent>() : nullptr;
				Total += IsValid(Health) ? Health->GetCurrentHealth() : 0.f;
			}
		}
		return Total;
	}

	/** Area behaviour source and receivers die while the source tracks them and a sweep is pending. */
	void BuildAura(FScenario& Scenario, const TCHAR* SourcePath)
	{
		const TSharedRef<FUnits> Units = MakeShared<FUnits>();
		Scenario.Do(TEXT("spawn receivers"), [&Scenario, Units]
		{
			int32 Index = 0;
			for (const TCHAR* Path : {PanzerIVPath, MauserPath, PanzerIVPath})
			{
				const FVector Offset(Spacing, Spacing * (Index++ - 1), 0.f);
				Units->Others.Add(Scenario.SpawnUnit(Path, FriendPlayer, Scenario.GetGround(Offset)));
			}
		});
		WaitLoaded(Scenario, Units);
		const TSharedRef<float> InjuredHealth = MakeShared<float>(0.f);
		Scenario.Do(TEXT("spawn source"), [&Scenario, Units, SourcePath, InjuredHealth]
		{
			// A heal aura only takes injured infantry.
			for (const TWeakObjectPtr<AActor>& Other : Units->Others)
			{
				InjureSoldiers(Other);
			}
			*InjuredHealth = GetSoldierHealthOfOthers(Units);
			Units->BaselineBehaviours = CountBehavioursOfOthers(Units);
			Units->Main = Scenario.SpawnUnit(SourcePath, FriendPlayer, Scenario.GetGround(FVector::ZeroVector));
		});
		Scenario.WaitUntil(TEXT("aura applied"), [Units, InjuredHealth]
		{
			// A single heal can be gone again before it is counted; the health it gave stays.
			return CountBehavioursOfOthers(Units) > Units->BaselineBehaviours
				|| GetSoldierHealthOfOthers(Units) > *InjuredHealth;
		}, EventTimeoutSeconds);
		Scenario.Do(TEXT("select source"), [Units]
		{
			USelectionComponent* Selection = Units->Main.IsValid()
				                                 ? Units->Main->FindComponentByClass<USelectionComponent>()
				                                 : nullptr;
			if (IsValid(Selection))
			{
				Selection->SetUnitSelected();
			}
		});
		Scenario.KillPoint(TEXT("receivers"), OtherVictims(Units));
		Scenario.Wait(BehaviourTickSeconds);
		Scenario.KillPoint(TEXT("source"), MainVictim(Units));
		Scenario.Wait(2.f * BehaviourTickSeconds);
	}

	/** The pulse behaviour asks for its targets with an async overlap; owner and targets die before the answer. */
	void BuildPulseAura(FScenario& Scenario)
	{
		const TSharedRef<FUnits> Units = MakeShared<FUnits>();
		SpawnUnits(Scenario, Units, PanzerIVPath, {PanzerIVPath, PanzerIVPath}, FriendPlayer, Spacing);
		WaitLoaded(Scenario, Units);
		Scenario.Do(TEXT("add pulse"), [&Scenario, Units]
		{
			Units->BaselineBehaviours = CountBehavioursOfOthers(Units);
			AddBehaviourTo(Scenario, Units->Main, LoadBehaviour(Scenario, PulseRepairPath));
		});
		Scenario.KillPoint(TEXT("pulse_pending_owner"), MainVictim(Units));
		Scenario.KillPoint(TEXT("pulse_pending_targets"), OtherVictims(Units));
		Scenario.WaitUntil(TEXT("pulse reaches the allies"), [&Scenario, Units]
		{
			return Scenario.GetHasKilled() || CountBehavioursOfOthers(Units) > Units->BaselineBehaviours;
		}, EventTimeoutSeconds);
		Scenario.Wait(BehaviourTickSeconds);
		Scenario.KillPoint(TEXT("pulsing"), MainVictim(Units));
		Scenario.Wait(2.f * BehaviourTickSeconds);
	}

	/** Weapon behaviours waiting for a loading squad, then applied to weapons whose soldiers die one by one. */
	void BuildSquadWeaponBehaviour(FScenario& Scenario)
	{
		const TSharedRef<FUnits> Units = MakeShared<FUnits>();
		SpawnUnits(Scenario, Units, MauserPath, {}, FriendPlayer, Spacing);
		Scenario.Do(TEXT("add while loading"), [&Scenario, Units]
		{
			AddBehaviourTo(Scenario, Units->Main, LoadBehaviour(Scenario, DamageBuffPath));
			AddBehaviourTo(Scenario, Units->Main, LoadBehaviour(Scenario, StressPath));
		});
		Scenario.KillPoint(TEXT("loading"), MainVictim(Units));
		WaitLoaded(Scenario, Units);
		Scenario.KillPoint(TEXT("soldier_with_buff"), [Units]
		{
			TArray<AActor*> Victims;
			for (ASquadUnit* Soldier : GetSoldiers(Units->Main))
			{
				Victims.Add(Soldier);
			}
			return Victims;
		});
		Scenario.Wait(BehaviourTickSeconds);
		Scenario.Do(TEXT("remove behaviours"), [&Scenario, Units]
		{
			UBehaviourComp* Comp = GetBehaviourComp(Units->Main);
			if (IsValid(Comp))
			{
				Comp->RemoveBehaviour(LoadBehaviour(Scenario, DamageBuffPath));
				Comp->RemoveBehaviour(LoadBehaviour(Scenario, StressPath));
			}
		});
		Scenario.Wait(1.f);
	}

	/** A marching squad is pinned or knocked down; orders wait for it, and it or one soldier dies meanwhile. */
	void BuildSuppressed(FScenario& Scenario, const TSubclassOf<UBehaviour> Suppression)
	{
		const TSharedRef<FUnits> Units = MakeShared<FUnits>();
		SpawnUnits(Scenario, Units, MauserPath, {}, FriendPlayer, Spacing);
		WaitLoaded(Scenario, Units);
		const auto Move = [&Scenario, Units](const float Direction)
		{
			ICommands* Commands = Cast<ICommands>(Units->Main.Get());
			if (Commands != nullptr)
			{
				Commands->MoveToLocation(Scenario.GetGround(FVector(Direction * MoveDistance, 0.f, 0.f)), true,
				                         FRotator::ZeroRotator);
			}
		};
		Scenario.Do(TEXT("march"), [Move] { Move(1.f); });
		Scenario.Wait(1.f);
		Scenario.Do(TEXT("suppress and give a new order"), [&Scenario, Units, Suppression, Move]
		{
			AddBehaviourTo(Scenario, Units->Main, Suppression);
			Move(-1.f);
		});
		const FVictimGetter Soldiers = [Units]
		{
			TArray<AActor*> Victims;
			for (ASquadUnit* Soldier : GetSoldiers(Units->Main))
			{
				Victims.Add(Soldier);
			}
			return Victims;
		};
		Scenario.Wait(0.3f);
		Scenario.WaitUntil(TEXT("soldiers suppressed"), [&Scenario, Units]
		{
			return Scenario.GetHasKilled() || GetIsAnySoldierSuppressed(Units->Main);
		}, EventTimeoutSeconds);
		Scenario.KillPoint(TEXT("falling_soldiers"), Soldiers);
		Scenario.KillPoint(TEXT("held_order_squad"), MainVictim(Units));
		Scenario.Wait(2.5f);
		Scenario.KillPoint(TEXT("getting_up_soldiers"), Soldiers);
		Scenario.Wait(5.f);
	}

	/** A firing tank is stunned: abilities and weapons are taken away and given back after it may be dead. */
	void BuildStunnedTank(FScenario& Scenario)
	{
		const TSharedRef<FUnits> Units = MakeShared<FUnits>();
		SpawnUnits(Scenario, Units, PanzerIVPath, {T34Path}, FoePlayer, FoeDistance);
		WaitLoaded(Scenario, Units);
		Scenario.Do(TEXT("attack"), [Units]
		{
			ICommands* Commands = Cast<ICommands>(Units->Main.Get());
			if (Commands != nullptr && Units->Others.Num() > 0 && Units->Others[0].IsValid())
			{
				Commands->AttackActor(Units->Others[0].Get(), true);
			}
		});
		Scenario.Wait(1.f);
		Scenario.Do(TEXT("stun"), [&Scenario, Units]
		{
			UBehaviourComp* Comp = GetBehaviourComp(Units->Main);
			if (Scenario.Check(IsValid(Comp), TEXT("tank_behaviour_component")))
			{
				Comp->AddBehaviourWithDuration(UBehVehicleStunned::StaticClass(), ShortStunSeconds);
			}
		});
		Scenario.Do(TEXT("check stunned"), [&Scenario, Units]
		{
			(void)Scenario.Check(GetHasBehaviour(Units->Main, UBehVehicleStunned::StaticClass()), TEXT("is_stunned"));
		});
		Scenario.KillPoint(TEXT("stunned"), MainVictim(Units));
		Scenario.KillPoint(TEXT("attacker_target"), OtherVictims(Units));
		Scenario.WaitUntil(TEXT("stun over"), [&Scenario, Units]
		{
			return Scenario.GetHasKilled()
				|| not GetHasBehaviour(Units->Main, UBehVehicleStunned::StaticClass());
		}, EventTimeoutSeconds);
		Scenario.KillPoint(TEXT("recovered"), MainVictim(Units));
		Scenario.Wait(1.f);
	}

	void PromoteUnit(FScenario& Scenario, const TWeakObjectPtr<AActor>& Unit)
	{
		URTSExperienceComp* Experience = Unit.IsValid() ? Unit->FindComponentByClass<URTSExperienceComp>() : nullptr;
		if (IsValid(Experience))
		{
			Experience->GrantLevelsUpTo(HighestRankIndex);
			return;
		}
		(void)Scenario.Check(Scenario.GetHasKilled(), TEXT("experience_component"));
	}

	/** All ranks at once add behaviours, effects and camo loads; the unit dies in that frame or right after. */
	void BuildPromotion(FScenario& Scenario)
	{
		const TSharedRef<FUnits> Units = MakeShared<FUnits>();
		SpawnUnits(Scenario, Units, PanzerIVPath, {MauserPath}, FriendPlayer, Spacing);
		WaitLoaded(Scenario, Units);
		Scenario.Do(TEXT("promote"), [&Scenario, Units]
		{
			Units->BaselineBehaviours = CountBehaviours(Units->Main);
			PromoteUnit(Scenario, Units->Main);
			for (const TWeakObjectPtr<AActor>& Other : Units->Others)
			{
				PromoteUnit(Scenario, Other);
			}
		});
		Scenario.KillPoint(TEXT("tank_same_frame"), MainVictim(Units));
		Scenario.KillPoint(TEXT("squad_same_frame"), OtherVictims(Units));
		Scenario.WaitUntil(TEXT("rank behaviour added"), [&Scenario, Units]
		{
			return Scenario.GetHasKilled() || CountBehaviours(Units->Main) > Units->BaselineBehaviours;
		}, EventTimeoutSeconds);
		Scenario.Wait(BehaviourTickSeconds);
		Scenario.KillPoint(TEXT("veteran"), MainVictim(Units));
		Scenario.Wait(1.f);
	}

	ASquadUnit* FindMedic(const TWeakObjectPtr<AActor>& Squad)
	{
		for (ASquadUnit* Soldier : GetSoldiers(Squad))
		{
			if (IsValid(Soldier) && IsValid(Soldier->GetMedicComponent()))
			{
				return Soldier;
			}
		}
		return nullptr;
	}

	bool GetIsAnyMedicIn(const TWeakObjectPtr<AActor>& Squad, const bool bMustBeHealing)
	{
		for (const ASquadUnit* Soldier : GetSoldiers(Squad))
		{
			const UMedicComponent* Medic = IsValid(Soldier) ? Soldier->GetMedicComponent() : nullptr;
			if (not IsValid(Medic))
			{
				continue;
			}
			const EMedicHealState State = Medic->GetHealState();
			const bool bIsBusy = bMustBeHealing
				                     ? State == EMedicHealState::Healing
				                     : State != EMedicHealState::Idle;
			if (bIsBusy)
			{
				return true;
			}
		}
		return false;
	}

	/** Medics search, walk to and heal injured soldiers; patient, medic or both squads die at each stage. */
	void BuildMedic(FScenario& Scenario, const bool bByOrder)
	{
		const TSharedRef<FUnits> Units = MakeShared<FUnits>();
		SpawnUnits(Scenario, Units, MedicSquadPath, {MauserPath}, FriendPlayer, Spacing * 1.5f);
		WaitLoaded(Scenario, Units);
		Scenario.Do(TEXT("injure"), [&Scenario, Units, bByOrder]
		{
			(void)Scenario.Check(IsValid(FindMedic(Units->Main)), TEXT("squad_has_medic"));
			for (const TWeakObjectPtr<AActor>& Other : Units->Others)
			{
				InjureSoldiers(Other);
			}
			ICommands* Commands = Cast<ICommands>(Units->Main.Get());
			const TArray<ASquadUnit*> Patients =
				Units->Others.Num() > 0 ? GetSoldiers(Units->Others[0]) : TArray<ASquadUnit*>();
			if (bByOrder && Commands != nullptr && Patients.Num() > 0)
			{
				const ECommandQueueError Error = Commands->HealTarget(Patients[0], true);
				(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("heal_order_accepted"));
			}
		});
		Scenario.WaitUntil(TEXT("medic has a patient"), [&Scenario, Units]
		{
			return Scenario.GetHasKilled() || GetIsAnyMedicIn(Units->Main, false);
		}, EventTimeoutSeconds);
		Scenario.KillPoint(TEXT("approach_patient"), OtherVictims(Units));
		Scenario.KillPoint(TEXT("approach_medic"), [Units]
		{
			return TArray<AActor*>{FindMedic(Units->Main)};
		});
		Scenario.WaitUntil(TEXT("healing"), [&Scenario, Units]
		{
			return Scenario.GetHasKilled() || GetIsAnyMedicIn(Units->Main, true);
		}, EventTimeoutSeconds);
		Scenario.KillPoint(TEXT("healing_patient"), OtherVictims(Units));
		Scenario.KillPoint(TEXT("healing_medic_squad"), MainVictim(Units));
		Scenario.Wait(3.f);
	}
}

using namespace RTSCrashSuite;

RTS_CRASH_SCENARIO(FWeaponsBehChurn, "Weapons.Behaviour.Churn", EGroup::Field, TEXT("same_frame"),
                   TEXT("ticking"), TEXT("target_dies"), TEXT("expired"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildBehaviourChurn(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsBehEngineFire, "Weapons.Behaviour.KilledByOwnTick", EGroup::Field, TEXT("burning"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildKilledByOwnBehaviour(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsAuraAmbulance, "Weapons.Behaviour.AuraAmbulance", EGroup::Field, TEXT("receivers"),
                   TEXT("source"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildAura(Scenario, RTSCrashSuite::Weapons::Behaviour::AmbulancePath);
}

RTS_CRASH_SCENARIO(FWeaponsAuraCommander, "Weapons.Behaviour.AuraCommander", EGroup::Field, TEXT("receivers"),
                   TEXT("source"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildAura(Scenario, RTSCrashSuite::Weapons::Behaviour::CommanderTankPath);
}

RTS_CRASH_SCENARIO(FWeaponsPulse, "Weapons.Behaviour.PulseAura", EGroup::Field, TEXT("pulse_pending_owner"),
                   TEXT("pulse_pending_targets"), TEXT("pulsing"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildPulseAura(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsBehSquadWeapon, "Weapons.Behaviour.SquadWeapon", EGroup::Field, TEXT("loading"),
                   TEXT("soldier_with_buff"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildSquadWeaponBehaviour(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsKnockedDown, "Weapons.Behaviour.KnockedDown", EGroup::Field, TEXT("falling_soldiers"),
                   TEXT("held_order_squad"), TEXT("getting_up_soldiers"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildSuppressed(Scenario, UBehSquadKnockedDown::StaticClass());
}

RTS_CRASH_SCENARIO(FWeaponsShocked, "Weapons.Behaviour.Shocked", EGroup::Field, TEXT("falling_soldiers"),
                   TEXT("held_order_squad"), TEXT("getting_up_soldiers"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildSuppressed(Scenario, UBehSquadShocked::StaticClass());
}

RTS_CRASH_SCENARIO(FWeaponsSuppressed, "Weapons.Behaviour.Suppressed", EGroup::Field, TEXT("falling_soldiers"),
                   TEXT("held_order_squad"), TEXT("getting_up_soldiers"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildSuppressed(Scenario, UBehSquadSuppressed::StaticClass());
}

RTS_CRASH_SCENARIO(FWeaponsStunned, "Weapons.Behaviour.VehicleStunned", EGroup::Field, TEXT("stunned"),
                   TEXT("attacker_target"), TEXT("recovered"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildStunnedTank(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsPromotion, "Weapons.Experience.Promotion", EGroup::Field, TEXT("tank_same_frame"),
                   TEXT("squad_same_frame"), TEXT("veteran"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildPromotion(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsMedicAuto, "Weapons.Medic.Auto", EGroup::Field, TEXT("approach_patient"), TEXT("approach_medic"), TEXT("healing_patient"),
                   TEXT("healing_medic_squad"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildMedic(Scenario, false);
}

RTS_CRASH_SCENARIO(FWeaponsMedicOrder, "Weapons.Medic.Order", EGroup::Field, TEXT("approach_patient"), TEXT("approach_medic"), TEXT("healing_patient"),
                   TEXT("healing_medic_squad"))
{
	RTSCrashSuite::Weapons::Behaviour::BuildMedic(Scenario, true);
}

#endif // RTS_WITH_CRASH_SUITE
