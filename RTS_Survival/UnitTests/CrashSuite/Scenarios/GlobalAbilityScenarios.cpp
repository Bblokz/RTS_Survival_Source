// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/GlobalAbilitySetDataAsset.h"
#include "RTS_Survival/GlobalAbilitySystem/DevSettings/RTSGlobalAbilitySettings.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/AirMinefield/AirDroppedMine.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/FireStrikes/IncendiaryCanister.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/CargoParachuteDescentComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Paratroopers/ParachuteDescentComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/RadixiteNuke/RadixiteNuke.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ReconFlight/GlobalAbilityVisionBubble.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/ResourceDrop/ParachutedResourcePayload.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Sonnengewehr/SonnengewehrBeam.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Aircraft/GliderDelivery/GliderTankDelivery.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/TeamWeapons/TeamWeapon.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "UObject/StrongObjectPtr.h"

namespace RTSCrashSuite::AirAbility::Abilities
{
	const TCHAR* const TargetTankClass = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/"
		"Rus_Vehicle_T3476.Rus_Vehicle_T3476_C");
	const TCHAR* const TargetSquadClass = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Rus/Rus_Squad_Mosin.Rus_Squad_Mosin_C");

	constexpr int32 Human = 1;
	constexpr int32 Enemy = 2;
	constexpr float PreviewExtent = 6000.f;
	constexpr float AircraftHeight = 2500.f;
	constexpr float SpawnLineHalfLength = 1200.f;
	constexpr float TargetSpacing = 600.f;
	constexpr float LineHalfLength = 1500.f;
	constexpr float HiddenTargetDistance = 9000.f;
	constexpr float ArrivalTimeoutSeconds = 60.f;
	constexpr float LandedHeight = 400.f;
	constexpr float OverTargetDistance = 2500.f;
	constexpr float DeadCasterWindowSeconds = 0.5f;
	constexpr float SurvivorMoveDistance = 2000.f;

	struct FCastState
	{
		TStrongObjectPtr<UGlobalAbility> Ability;
		TWeakObjectPtr<AActor> Caster;
		TArray<TWeakObjectPtr<AActor>> Targets;
	};

	using FCastRef = TSharedRef<FCastState>;

	template <typename TActor>
	TArray<AActor*> AllOf(const FScenario& Scenario)
	{
		TArray<AActor*> Found;
		for (TActorIterator<TActor> It(&Scenario.GetWorld()); It; ++It)
		{
			if (IsValid(*It))
			{
				Found.Add(*It);
			}
		}
		return Found;
	}

	/** Actors currently hanging under a parachute: soldiers, cargo crates, guns and buildings. */
	TArray<AActor*> Descending(const FScenario& Scenario)
	{
		TArray<AActor*> Found;
		for (TActorIterator<AActor> It(&Scenario.GetWorld()); It; ++It)
		{
			const UCargoParachuteDescentComponent* Cargo = It->FindComponentByClass<UCargoParachuteDescentComponent>();
			if (It->FindComponentByClass<UParachuteDescentComponent>() || (Cargo && Cargo->GetIsDescending()))
			{
				Found.Add(*It);
			}
		}
		return Found;
	}

	TArray<AActor*> Targets(const FCastState& State)
	{
		TArray<AActor*> Alive;
		for (const TWeakObjectPtr<AActor>& Target : State.Targets)
		{
			if (Target.IsValid())
			{
				Alive.Add(Target.Get());
			}
		}
		return Alive;
	}

	/** Squads and tanks that exist but were not spawned as targets: what the ability delivered. */
	TArray<AActor*> Delivered(const FScenario& Scenario, const FCastState& State)
	{
		TArray<AActor*> Units = AllOf<ASquadController>(Scenario);
		Units.Append(AllOf<ATankMaster>(Scenario));
		const TArray<AActor*> SpawnedTargets = Targets(State);
		const float GroundZ = Scenario.GetGround(FVector::ZeroVector).Z;
		// Units still carried by or hanging under the transport are not delivered yet.
		Units.RemoveAll([&SpawnedTargets, GroundZ](const AActor* Unit)
		{
			return SpawnedTargets.Contains(Unit) || IsValid(Unit->GetAttachParentActor())
				|| Unit->GetActorLocation().Z > GroundZ + LandedHeight;
		});
		return Units;
	}

	TArray<AActor*> Caster(const FCastState& State)
	{
		TArray<AActor*> Found;
		if (State.Caster.IsValid())
		{
			Found.Add(State.Caster.Get());
		}
		return Found;
	}

	void SpawnTargets(FScenario& Scenario, const FCastRef& State, const float Distance)
	{
		State->Targets.Add(Scenario.SpawnUnit(TargetTankClass, Enemy,
		                                      Scenario.GetGround(FVector(Distance, 0.f, 0.f))));
		State->Targets.Add(Scenario.SpawnUnit(TargetSquadClass, Enemy,
		                                      Scenario.GetGround(FVector(Distance, TargetSpacing, 0.f))));
		State->Targets.Add(Scenario.SpawnUnit(TargetTankClass, Enemy,
		                                      Scenario.GetGround(FVector(Distance, -TargetSpacing, 0.f))));
	}

	bool PrepareAbility(FScenario& Scenario, const FCastRef& State, const EGlobalAbility Type)
	{
		UGlobalAbilitySetDataAsset* Asset =
			GetDefault<URTSGlobalAbilitySettings>()->GlobalAbilityDataAsset.LoadSynchronous();
		if (not Scenario.Check(IsValid(Asset) && IsValid(Asset->FindAbilityTemplate(Type)), TEXT("ability_template")))
		{
			return false;
		}
		AActor* Owner = Scenario.GetWorld().SpawnActor<AActor>();
		if (not IsValid(Owner))
		{
			return false;
		}
		Scenario.Track(Owner);
		State->Caster = Owner;
		UGlobalAbilitiesManager* Manager = NewObject<UGlobalAbilitiesManager>(Owner);
		Manager->RegisterComponent();
		const FVector Centre = Scenario.GetGround(FVector::ZeroVector);
		Manager->SetupForAbilityPreview(Centre, FVector::ForwardVector, PreviewExtent, Centre.Z + AircraftHeight,
		                                SpawnLineHalfLength);
		State->Ability.Reset(Asset->GetGLobalAbilityForTypeAsCopyFromTemplate(Type).Get());
		if (not Scenario.Check(State->Ability.IsValid(), TEXT("ability_copy")))
		{
			return false;
		}
		State->Ability->InitGlobalAbility(Human, Manager, nullptr);
		return true;
	}

	/**
	 * Guns and parachutes of earlier runs outlive their squads (the suite destroys those without a death), and a kill
	 * point would take them for the ones of this run.
	 */
	void RemoveLeftovers(const FScenario& Scenario)
	{
		TArray<AActor*> Leftovers = Descending(Scenario);
		Leftovers.Append(AllOf<ATeamWeapon>(Scenario));
		for (AActor* Leftover : Leftovers)
		{
			if (IsValid(Leftover))
			{
				Leftover->Destroy();
			}
		}
	}

	/** Spawns enemies around the target spot, then casts the ability on it, at a point or along a strip. */
	void AddCast(FScenario& Scenario, const FCastRef& State, const EGlobalAbility Type, const bool bAlongLine)
	{
		Scenario.Do(TEXT("spawn targets"), [&Scenario, State]
		{
			RemoveLeftovers(Scenario);
			SpawnTargets(Scenario, State, 0.f);
		});
		Scenario.Wait(0.5f);
		Scenario.Do(TEXT("cast"), [&Scenario, State, Type, bAlongLine]
		{
			if (not PrepareAbility(Scenario, State, Type))
			{
				return;
			}
			const FVector Centre = Scenario.GetGround(FVector::ZeroVector);
			const FVector HalfLine(0.f, LineHalfLength, 0.f);
			if (bAlongLine)
			{
				State->Ability->ExecuteAbilityAlongLine(Centre - HalfLine, Centre + HalfLine);
				return;
			}
			State->Ability->ExecuteAbilityAtLocation(Centre);
		});
	}

	/** In the game the manager is what keeps an ability alive: once it is gone the ability gets collected. */
	void AddReleaseWithDeadCaster(FScenario& Scenario, const FCastRef& State)
	{
		Scenario.Wait(DeadCasterWindowSeconds);
		Scenario.Do(TEXT("release orphan ability"), [&Scenario, State]
		{
			if (not State->Caster.IsValid())
			{
				State->Ability.Reset();
				Scenario.CollectGarbageNow();
			}
		});
	}

	/** Phases: caster dies while the aircraft class is still loading. */
	void AddCasterEarly(FScenario& Scenario, const FCastRef& State)
	{
		Scenario.KillPoint(TEXT("caster_early"), [State] { return Caster(*State); });
		AddReleaseWithDeadCaster(Scenario, State);
	}

	template <typename TActor>
	void AddWaitFor(FScenario& Scenario, const FCastRef& State, const TCHAR* Label)
	{
		Scenario.WaitUntil(Label, [&Scenario, State]
		{
			return not State->Caster.IsValid() || AllOf<TActor>(Scenario).Num() > 0;
		}, ArrivalTimeoutSeconds);
	}

	/** Waits for the flight, then offers the aircraft and the caster as victims. */
	void AddAircraftKills(FScenario& Scenario, const FCastRef& State)
	{
		AddWaitFor<AAircraftMaster>(Scenario, State, TEXT("aircraft spawned"));
		Scenario.Wait(0.5f);
		Scenario.KillPoint(TEXT("aircraft"), [&Scenario] { return AllOf<AAircraftMaster>(Scenario); });
		Scenario.KillPoint(TEXT("caster_flying"), [State] { return Caster(*State); });
		AddReleaseWithDeadCaster(Scenario, State);
	}

	/** Removes what a run leaves behind: the same process runs the next one. */
	void AddCleanup(FScenario& Scenario, const FCastRef& State)
	{
		Scenario.Do(TEXT("clean up ability"), [&Scenario, State]
		{
			State->Ability.Reset();
			if (State->Caster.IsValid())
			{
				State->Caster->Destroy();
			}
			TArray<AActor*> Leftovers = AllOf<ARadixiteNuke>(Scenario);
			Leftovers.Append(AllOf<ASonnengewehrBeam>(Scenario));
			Leftovers.Append(AllOf<AAirDroppedMine>(Scenario));
			Leftovers.Append(AllOf<AIncendiaryCanister>(Scenario));
			Leftovers.Append(AllOf<AGliderTankDelivery>(Scenario));
			Leftovers.Append(AllOf<AParachutedResourcePayload>(Scenario));
			Leftovers.Append(AllOf<AGlobalAbilityVisionBubble>(Scenario));
			Leftovers.Append(AllOf<AAircraftMaster>(Scenario));
			for (AActor* Leftover : Leftovers)
			{
				if (IsValid(Leftover))
				{
					Leftover->Destroy();
				}
			}
			Scenario.CollectGarbageNow();
		});
	}

	void OrderSurvivors(const FScenario& Scenario, const FCastState& State)
	{
		const FVector Goal = Scenario.GetGround(FVector(-SurvivorMoveDistance, 0.f, 0.f));
		for (AActor* Unit : Delivered(Scenario, State))
		{
			if (ICommands* Commands = Cast<ICommands>(Unit))
			{
				(void)Commands->MoveToLocation(Goal, true, FRotator::ZeroRotator);
			}
		}
	}

	bool GetIsAnyAircraftOverTarget(const FScenario& Scenario)
	{
		const FVector Centre = Scenario.GetGround(FVector::ZeroVector);
		const TArray<AActor*> Aircraft = AllOf<AAircraftMaster>(Scenario);
		if (Aircraft.Num() == 0)
		{
			return true;
		}
		return Aircraft.ContainsByPredicate([&Centre](const AActor* Plane)
		{
			return FVector::Dist2D(Plane->GetActorLocation(), Centre) <= OverTargetDistance;
		});
	}

	/** The strike may have wiped out every enemy: the kill point then gets a fresh group under the same fire. */
	void AddTargetKills(FScenario& Scenario, const FCastRef& State, const TCHAR* Phase)
	{
		Scenario.Do(TEXT("top up targets"), [&Scenario, State]
		{
			if (Targets(*State).Num() == 0)
			{
				SpawnTargets(Scenario, State, 0.f);
			}
		});
		Scenario.KillPoint(Phase, [State] { return Targets(*State); });
	}

	/** A flight that attacks a spot: caster, aircraft and the units under the attack die. */
	void BuildStrike(FScenario& Scenario, const EGlobalAbility Type, const bool bAlongLine,
	                 const float SecondsOverTarget)
	{
		const FCastRef State = MakeShared<FCastState>();
		AddCast(Scenario, State, Type, bAlongLine);
		AddCasterEarly(Scenario, State);
		AddAircraftKills(Scenario, State);
		Scenario.WaitUntil(TEXT("over target"), [&Scenario, State]
		{
			return not State->Caster.IsValid() || GetIsAnyAircraftOverTarget(Scenario);
		}, ArrivalTimeoutSeconds);
		Scenario.Wait(0.5f);
		AddTargetKills(Scenario, State, TEXT("targets"));
		Scenario.Wait(SecondsOverTarget);
		AddCleanup(Scenario, State);
	}

	/** A transport that delivers units: caster and aircraft die, then whatever hangs or has landed. */
	void BuildDrop(FScenario& Scenario, const EGlobalAbility Type, const float SecondsAfterLanding)
	{
		const FCastRef State = MakeShared<FCastState>();
		AddCast(Scenario, State, Type, false);
		AddCasterEarly(Scenario, State);
		AddAircraftKills(Scenario, State);
		Scenario.WaitUntil(TEXT("something delivered"), [&Scenario, State]
		{
			return not State->Caster.IsValid() || Delivered(Scenario, *State).Num() > 0;
		}, ArrivalTimeoutSeconds);
		Scenario.Wait(0.3f);
		Scenario.KillPoint(TEXT("delivered"), [&Scenario, State] { return Delivered(Scenario, *State); });
		Scenario.KillPoint(TEXT("caster_delivering"), [State] { return Caster(*State); });
		AddReleaseWithDeadCaster(Scenario, State);
		Scenario.Wait(SecondsAfterLanding);
		Scenario.Do(TEXT("order survivors"), [&Scenario, State] { OrderSurvivors(Scenario, *State); });
		Scenario.Wait(2.f);
		AddCleanup(Scenario, State);
	}

	/** Parachuted payloads: the hanging actor and the caster die mid-air. */
	void BuildParachute(FScenario& Scenario, const EGlobalAbility Type, const float SecondsAfterLanding)
	{
		const FCastRef State = MakeShared<FCastState>();
		AddCast(Scenario, State, Type, false);
		Scenario.WaitUntil(TEXT("under a parachute"), [&Scenario, State]
		{
			return not State->Caster.IsValid() || Descending(Scenario).Num() > 0;
		}, ArrivalTimeoutSeconds);
		Scenario.KillPoint(TEXT("hanging"), [&Scenario] { return Descending(Scenario); });
		Scenario.KillPoint(TEXT("aircraft"), [&Scenario] { return AllOf<AAircraftMaster>(Scenario); });
		Scenario.KillPoint(TEXT("caster"), [State] { return Caster(*State); });
		AddReleaseWithDeadCaster(Scenario, State);
		Scenario.Wait(SecondsAfterLanding);
		Scenario.Do(TEXT("order survivors"), [&Scenario, State] { OrderSurvivors(Scenario, *State); });
		Scenario.Wait(2.f);
		AddCleanup(Scenario, State);
	}

	/** An ability that leaves its own actor behind (bomb, beam, gliders, ...): that actor and the caster die. */
	template <typename TActor>
	void BuildWithEffectActor(FScenario& Scenario, const EGlobalAbility Type, const float SecondsIntoEffect,
	                          const float SecondsAfter)
	{
		const FCastRef State = MakeShared<FCastState>();
		AddCast(Scenario, State, Type, false);
		AddCasterEarly(Scenario, State);
		AddWaitFor<TActor>(Scenario, State, TEXT("effect actor spawned"));
		Scenario.KillPoint(TEXT("effect_start"), [&Scenario] { return AllOf<TActor>(Scenario); });
		Scenario.Wait(SecondsIntoEffect);
		Scenario.KillPoint(TEXT("caster_effect"), [State] { return Caster(*State); });
		AddReleaseWithDeadCaster(Scenario, State);
		AddTargetKills(Scenario, State, TEXT("targets"));
		Scenario.Wait(SecondsAfter);
		AddCleanup(Scenario, State);
	}
}

using namespace RTSCrashSuite;

// Artillery: burst and shell timers after the caster is gone and after the targets died.
RTS_CRASH_SCENARIO(FAirAbilityBarrage, "Ability.Barrage", EGroup::Field, TEXT("caster_start"),
                   TEXT("caster_shelling"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	const FCastRef State = MakeShared<FCastState>();
	AddCast(Scenario, State, EGlobalAbility::GA_Barrage, false);
	Scenario.Wait(0.1f);
	Scenario.KillPoint(TEXT("caster_start"), [State] { return Caster(*State); });
	AddReleaseWithDeadCaster(Scenario, State);
	Scenario.Wait(4.f);
	Scenario.KillPoint(TEXT("caster_shelling"), [State] { return Caster(*State); });
	AddReleaseWithDeadCaster(Scenario, State);
	AddTargetKills(Scenario, State, TEXT("targets"));
	Scenario.Wait(4.f);
	AddCleanup(Scenario, State);
}

RTS_CRASH_SCENARIO(FAirAbilityCarpetBombing, "Ability.CarpetBombing", EGroup::Field, TEXT("caster_early"),
                   TEXT("aircraft"), TEXT("caster_flying"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	BuildStrike(Scenario, EGlobalAbility::GA_HeavyCarpet_Ju390B_250Gr, true, 8.f);
}

RTS_CRASH_SCENARIO(FAirAbilityStrafing, "Ability.Strafing", EGroup::Field, TEXT("caster_early"), TEXT("aircraft"),
                   TEXT("caster_flying"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	BuildStrike(Scenario, EGlobalAbility::GA_3xJu87Strafing, false, 6.f);
}

// Dive bombers whose bomb release at the pull-out has its own target bookkeeping.
RTS_CRASH_SCENARIO(FAirAbilityRocketStrike, "Ability.RocketStrike", EGroup::Field, TEXT("caster_early"),
                   TEXT("aircraft"), TEXT("caster_flying"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	BuildStrike(Scenario, EGlobalAbility::GA_2xMiG21RocketStrike, false, 6.f);
}

RTS_CRASH_SCENARIO(FAirAbilityIncendiary, "Ability.IncendiaryStrike", EGroup::Field, TEXT("caster_early"),
                   TEXT("aircraft"), TEXT("caster_flying"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	BuildStrike(Scenario, EGlobalAbility::GA_GerIncendiaryJu87, true, 8.f);
}

RTS_CRASH_SCENARIO(FAirAbilityReconFlight, "Ability.ReconFlight", EGroup::Field, TEXT("caster_early"),
                   TEXT("aircraft"), TEXT("caster_flying"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	BuildStrike(Scenario, EGlobalAbility::GA_GerReconFlight, true, 5.f);
}

RTS_CRASH_SCENARIO(FAirAbilityFlareCurtain, "Ability.FlareCurtain", EGroup::Field, TEXT("caster_early"),
                   TEXT("aircraft"), TEXT("caster_flying"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	BuildStrike(Scenario, EGlobalAbility::GA_GerFlareCurtain, false, 6.f);
}

// Mines: the flight and caster die while dropping, mines die before and while units drive over them.
RTS_CRASH_SCENARIO(FAirAbilityAirMinefield, "Ability.AirMinefield", EGroup::Field, TEXT("aircraft"),
                   TEXT("caster_flying"), TEXT("mines"), TEXT("walkers"))
{
	using namespace AirAbility::Abilities;
	const FCastRef State = MakeShared<FCastState>();
	AddCast(Scenario, State, EGlobalAbility::GA_GerAirMinefield, true);
	AddAircraftKills(Scenario, State);
	AddWaitFor<AAirDroppedMine>(Scenario, State, TEXT("mines down"));
	Scenario.Wait(3.f);
	Scenario.Do(TEXT("drive into the mines"), [&Scenario, State]
	{
		for (AActor* Target : Targets(*State))
		{
			ICommands* Commands = Cast<ICommands>(Target);
			if (Commands)
			{
				(void)Commands->MoveToLocation(Scenario.GetGround(FVector(-LineHalfLength, 0.f, 0.f)), true,
				                               FRotator::ZeroRotator);
			}
		}
	});
	Scenario.KillPoint(TEXT("mines"), [&Scenario] { return AllOf<AAirDroppedMine>(Scenario); });
	Scenario.Wait(1.f);
	AddTargetKills(Scenario, State, TEXT("walkers"));
	Scenario.Wait(4.f);
	AddCleanup(Scenario, State);
}

RTS_CRASH_SCENARIO(FAirAbilitySquadDrop, "Ability.SquadDrop", EGroup::Field, TEXT("caster_early"), TEXT("aircraft"),
                   TEXT("caster_flying"), TEXT("delivered"), TEXT("caster_delivering"))
{
	using namespace AirAbility::Abilities;
	BuildDrop(Scenario, EGlobalAbility::GA_GerRedSpineDrop, 3.f);
}

RTS_CRASH_SCENARIO(FAirAbilityTankDrop, "Ability.TankDrop", EGroup::Field, TEXT("caster_early"), TEXT("aircraft"),
                   TEXT("caster_flying"), TEXT("delivered"), TEXT("caster_delivering"))
{
	using namespace AirAbility::Abilities;
	BuildDrop(Scenario, EGlobalAbility::GA_GerFlakLuchsStugDrop, 3.f);
}

RTS_CRASH_SCENARIO(FAirAbilityParatroopers, "Ability.Paratroopers", EGroup::Field, TEXT("hanging"),
                   TEXT("aircraft"), TEXT("caster"))
{
	using namespace AirAbility::Abilities;
	BuildParachute(Scenario, EGlobalAbility::GA_GerParatroopers, 6.f);
}

// Own path: the gun crew comes down as stand-ins and the team weapon squad is formed on the next tick.
RTS_CRASH_SCENARIO(FAirAbilityGunDrop, "Ability.ParatrooperGunDrop", EGroup::Field, TEXT("hanging"),
                   TEXT("aircraft"), TEXT("caster"))
{
	using namespace AirAbility::Abilities;
	BuildParachute(Scenario, EGlobalAbility::GA_GerSFH18Drop, 8.f);
}

RTS_CRASH_SCENARIO(FAirAbilityBunkerDrop, "Ability.BunkerDrop", EGroup::Field, TEXT("hanging"), TEXT("aircraft"),
                   TEXT("caster"))
{
	using namespace AirAbility::Abilities;
	BuildParachute(Scenario, EGlobalAbility::GA_GerFieldBunkerDrop, 6.f);
}

RTS_CRASH_SCENARIO(FAirAbilityResourceDrop, "Ability.ResourceDrop", EGroup::Field, TEXT("caster_early"),
                   TEXT("effect_start"), TEXT("caster_effect"))
{
	using namespace AirAbility::Abilities;
	BuildWithEffectActor<AParachutedResourcePayload>(Scenario, EGlobalAbility::GA_GerConstructionSupplyDrop, 3.f, 5.f);
}

// The repair depot parachutes in and its component keeps checking for the landing.
RTS_CRASH_SCENARIO(FAirAbilityFieldWorkshop, "Ability.FieldWorkshop", EGroup::Field, TEXT("hanging"),
                   TEXT("aircraft"), TEXT("caster"))
{
	using namespace AirAbility::Abilities;
	BuildParachute(Scenario, EGlobalAbility::GA_GerFieldWorkshopDrop, 6.f);
}

// Several flights started by one ability, which reports the end once all of them are done.
RTS_CRASH_SCENARIO(FAirAbilityCompositeDrop, "Ability.CompositeDrop", EGroup::Field, TEXT("caster_early"),
                   TEXT("aircraft"), TEXT("caster_flying"), TEXT("delivered"), TEXT("caster_delivering"))
{
	using namespace AirAbility::Abilities;
	BuildDrop(Scenario, EGlobalAbility::GA_GerLuftlandeSturm, 4.f);
}

RTS_CRASH_SCENARIO(FAirAbilityGliderDrop, "Ability.GliderTankDrop", EGroup::Field, TEXT("caster_early"),
                   TEXT("effect_start"), TEXT("caster_effect"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	BuildWithEffectActor<AGliderTankDelivery>(Scenario, EGlobalAbility::GA_GerE100Drop, 3.f, 6.f);
}

RTS_CRASH_SCENARIO(FAirAbilityNuke, "Ability.RadixiteNuke", EGroup::Field, TEXT("caster_early"),
                   TEXT("effect_start"), TEXT("caster_effect"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	BuildWithEffectActor<ARadixiteNuke>(Scenario, EGlobalAbility::GA_GerRadixiteNuke, 4.f, 6.f);
}

RTS_CRASH_SCENARIO(FAirAbilitySonnengewehr, "Ability.Sonnengewehr", EGroup::Field, TEXT("caster_early"),
                   TEXT("effect_start"), TEXT("caster_effect"), TEXT("targets"))
{
	using namespace AirAbility::Abilities;
	BuildWithEffectActor<ASonnengewehrBeam>(Scenario, EGlobalAbility::GA_GerSonnengewehr, 3.f, 5.f);
}

// Reveal bubbles attached to hidden enemies, which then die; a second cast walks the previous picks.
RTS_CRASH_SCENARIO(FAirAbilitySpies, "Ability.SpiesInfiltration", EGroup::Field, TEXT("revealed"), TEXT("caster"),
                   TEXT("recast_revealed"))
{
	using namespace AirAbility::Abilities;
	const FCastRef State = MakeShared<FCastState>();
	Scenario.Do(TEXT("spawn hidden enemies"), [&Scenario, State]
	{
		SpawnTargets(Scenario, State, HiddenTargetDistance);
	});
	Scenario.Wait(2.f);
	Scenario.Do(TEXT("cast"), [&Scenario, State]
	{
		if (PrepareAbility(Scenario, State, EGlobalAbility::GA_GerSpiesInfiltration))
		{
			State->Ability->ExecuteAbilityAtLocation(FVector::ZeroVector);
		}
	});
	Scenario.Wait(1.f);
	Scenario.KillPoint(TEXT("revealed"), [State] { return Targets(*State); });
	Scenario.KillPoint(TEXT("caster"), [State] { return Caster(*State); });
	AddReleaseWithDeadCaster(Scenario, State);
	Scenario.Wait(1.f);
	Scenario.Do(TEXT("cast again"), [State]
	{
		if (State->Ability.IsValid() && State->Caster.IsValid())
		{
			State->Ability->ExecuteAbilityAtLocation(FVector::ZeroVector);
		}
	});
	Scenario.Wait(0.5f);
	Scenario.KillPoint(TEXT("recast_revealed"), [State] { return Targets(*State); });
	Scenario.Wait(3.f);
	AddCleanup(Scenario, State);
}

#endif // RTS_WITH_CRASH_SUITE
