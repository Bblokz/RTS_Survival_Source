// Copyright (C) Bas Blokzijl - All rights reserved.

#include "../CrashSuite.h"

#if RTS_WITH_CRASH_SUITE

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Subsystems/FireSubsystem/ERTSFireType.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/ERTSRadiusType.h"
#include "RTS_Survival/Subsystems/RadiusSubsystem/RTSRadiusPoolSubsystem/RTSRadiusPoolSubsystem.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/CollisionSetup/TriggerOverlapLogic.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"

namespace RTSCrashSuite::Weapons::Environment
{
#define RTS_CRASH_VEHICLES "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
#define RTS_CRASH_PROPS "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/"

	const TCHAR* const TigerPath = TEXT(
		RTS_CRASH_VEHICLES "Ger_Heavy/TigerII/Ger_Vehicle_TigerII.Ger_Vehicle_TigerII_C");
	const TCHAR* const PanzerIVPath = TEXT(
		RTS_CRASH_VEHICLES "Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C");
	const TCHAR* const MauserPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Squads/Ger/Squad_Ger_Mauser.Squad_Ger_Mauser_C");

	// Falls by physics impulse after a delay.
	const TCHAR* const PolePath = TEXT(
		RTS_CRASH_PROPS "Civilian/Poles/BP_Civilian_Dest_CrushablePole.BP_Civilian_Dest_CrushablePole_C");
	// Tips over on timers.
	const TCHAR* const PipesPath = TEXT(
		RTS_CRASH_PROPS "Industrial/Pipes/BP_Dest_Crushable_RusPipes1.BP_Dest_Crushable_RusPipes1_C");
	// Loads a geometry collection a tick after its death.
	const TCHAR* const DeadTreePath = TEXT(RTS_CRASH_PROPS "BP_Scorch_Dest_DeadTree.BP_Scorch_Dest_DeadTree_C");
	const TCHAR* const DrainPipePath = TEXT(
		RTS_CRASH_PROPS "Airport/BP_Airport_Dest_DrainPipeStack.BP_Airport_Dest_DrainPipeStack_C");
	// Swaps to a mesh that is loaded async.
	const TCHAR* const BarrelStackPath = TEXT(
		RTS_CRASH_PROPS "Airport/BP_Airport_Dest_BarrelStack.BP_Airport_Dest_BarrelStack_C");
	const TCHAR* const SandbagPath = TEXT(
		RTS_CRASH_PROPS
		"NaturalCover/SandBagWalls/BP_Cover_RusSandbags_SingleStraight.BP_Cover_RusSandbags_SingleStraight_C");

#undef RTS_CRASH_VEHICLES
#undef RTS_CRASH_PROPS

	constexpr int32 FriendPlayer = 1;
	constexpr int32 HumanSlot = 1;
	constexpr int32 FoePlayer = 2;
	constexpr float CrushPropDistance = 800.f;
	constexpr float CrushDriveDistance = 2200.f;
	constexpr float AttackDistance = 1800.f;
	constexpr float PropSpacing = 350.f;
	constexpr float CoverDistance = 600.f;
	constexpr float LoadTimeoutSeconds = 20.f;
	constexpr float EventTimeoutSeconds = 20.f;
	constexpr float LethalDamage = 1000000.f;
	constexpr float BlastRadius = 900.f;
	constexpr float BlastDamage = 5000.f;
	constexpr float BlastFalloff = 1.f;
	constexpr float FireLifetimeSeconds = 2.f;
	constexpr float RadiusLifetimeSeconds = 1.5f;
	constexpr float RadiusSize = 600.f;

	struct FScene
	{
		TWeakObjectPtr<AActor> Unit;
		TWeakObjectPtr<AActor> Other;
		TArray<TWeakObjectPtr<ADestructableEnvActor>> Props;

		TArray<AActor*> GetProps() const
		{
			TArray<AActor*> Alive;
			for (const TWeakObjectPtr<ADestructableEnvActor>& Prop : Props)
			{
				if (Prop.IsValid())
				{
					Alive.Add(Prop.Get());
				}
			}
			return Alive;
		}

		bool GetIsAnyPropDown() const
		{
			for (const TWeakObjectPtr<ADestructableEnvActor>& Prop : Props)
			{
				if (not Prop.IsValid() || not Prop->IsUnitAlive())
				{
					return true;
				}
			}
			return false;
		}
	};

	void SpawnProp(FScenario& Scenario, const TSharedRef<FScene>& Scene, const TCHAR* Path, const FVector& Offset)
	{
		UClass* PropClass = LoadClass<ADestructableEnvActor>(nullptr, Path);
		if (not Scenario.Check(IsValid(PropClass), FString::Printf(TEXT("prop_loads:%s"), Path)))
		{
			return;
		}
		const FTransform Transform(Scenario.GetGround(Offset));
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADestructableEnvActor* Prop = Scenario.GetWorld().SpawnActor<ADestructableEnvActor>(
			PropClass, Transform, Parameters);
		if (not Scenario.Check(IsValid(Prop), TEXT("prop_spawns")))
		{
			return;
		}
		Scenario.Track(Prop);
		Scene->Props.Add(Prop);
	}

	bool GetIsLoaded(const TWeakObjectPtr<AActor>& Unit)
	{
		const ASquadController* Squad = Cast<ASquadController>(Unit.Get());
		return not IsValid(Squad) || Squad->GetIsSquadFullyLoadedAndInitialized();
	}

	void MoveUnit(const TWeakObjectPtr<AActor>& Unit, const FVector& Location)
	{
		ICommands* Commands = Cast<ICommands>(Unit.Get());
		if (Commands != nullptr)
		{
			Commands->MoveToLocation(Location, true, FRotator::ZeroRotator);
		}
	}

	void KillPropByDamage(const TSharedRef<FScene>& Scene)
	{
		for (const TWeakObjectPtr<ADestructableEnvActor>& Prop : Scene->Props)
		{
			if (Prop.IsValid())
			{
				UGameplayStatics::ApplyDamage(Prop.Get(), LethalDamage, nullptr, nullptr, nullptr);
			}
		}
	}

	FVictimGetter UnitVictim(const TSharedRef<FScene>& Scene)
	{
		return [Scene] { return TArray<AActor*>{Scene->Unit.Get()}; };
	}

	FVictimGetter PropVictims(const TSharedRef<FScene>& Scene)
	{
		return [Scene] { return Scene->GetProps(); };
	}

	/** A heavy tank runs over a prop; tank or prop goes while the delayed fall is pending. */
	void BuildCrush(FScenario& Scenario, const TCHAR* PropPath)
	{
		const TSharedRef<FScene> Scene = MakeShared<FScene>();
		Scenario.Do(TEXT("spawn tank"), [&Scenario, Scene]
		{
			Scene->Unit = Scenario.SpawnUnit(TigerPath, FriendPlayer, Scenario.GetGround(FVector::ZeroVector));
		});
		Scenario.Wait(0.5f);
		Scenario.Do(TEXT("drive"), [&Scenario, Scene]
		{
			MoveUnit(Scene->Unit, Scenario.GetGround(FVector(CrushDriveDistance, 0.f, 0.f)));
		});
		Scenario.Wait(0.3f);
		// Placed after the order, so the path leads through it.
		Scenario.Do(TEXT("place prop on the path"), [&Scenario, Scene, PropPath]
		{
			SpawnProp(Scenario, Scene, PropPath, FVector(CrushPropDistance, 0.f, 0.f));
		});
		Scenario.KillPoint(TEXT("approaching"), PropVictims(Scene));
		Scenario.WaitUntil(TEXT("prop crushed"), [&Scenario, Scene]
		{
			return Scenario.GetHasKilled() || Scene->GetIsAnyPropDown();
		}, EventTimeoutSeconds);
		Scenario.KillPoint(TEXT("crusher_in_delay"), UnitVictim(Scene));
		Scenario.KillPoint(TEXT("prop_in_delay"), PropVictims(Scene));
		Scenario.Wait(4.f);
	}

	/** The prop dies and is removed before its next-tick timer, async load and lifetime timer come back. */
	void BuildCollapse(FScenario& Scenario, const TCHAR* PropPath)
	{
		const TSharedRef<FScene> Scene = MakeShared<FScene>();
		Scenario.Do(TEXT("spawn props"), [&Scenario, Scene, PropPath]
		{
			SpawnProp(Scenario, Scene, PropPath, FVector::ZeroVector);
			SpawnProp(Scenario, Scene, PropPath, FVector(0.f, PropSpacing, 0.f));
		});
		Scenario.Wait(0.5f);
		Scenario.Do(TEXT("destroy by damage"), [&Scenario, Scene]
		{
			KillPropByDamage(Scene);
			(void)Scenario.Check(Scene->GetIsAnyPropDown(), TEXT("prop_died"));
		});
		Scenario.KillPoint(TEXT("death_frame"), PropVictims(Scene));
		Scenario.Wait(0.15f);
		Scenario.KillPoint(TEXT("loading"), PropVictims(Scene));
		Scenario.Wait(1.f);
		Scenario.KillPoint(TEXT("collapsing"), PropVictims(Scene));
		Scenario.Wait(5.f);
	}

	/** A tank shells a prop; prop or tank goes while shells are in the air. */
	void BuildAttackedProp(FScenario& Scenario)
	{
		const TSharedRef<FScene> Scene = MakeShared<FScene>();
		Scenario.Do(TEXT("spawn"), [&Scenario, Scene]
		{
			// The human slot: the AI only targets what carries the fog's enemy-vision tag, which a prop never gets.
			Scene->Unit = Scenario.SpawnUnit(PanzerIVPath, HumanSlot, Scenario.GetGround(FVector::ZeroVector));
			SpawnProp(Scenario, Scene, BarrelStackPath, FVector(AttackDistance, 0.f, 0.f));
		});
		Scenario.Wait(0.5f);
		Scenario.Do(TEXT("attack prop"), [&Scenario, Scene]
		{
			ICommands* Commands = Cast<ICommands>(Scene->Unit.Get());
			const bool bCanOrder = Commands != nullptr && not Scene->Props.IsEmpty() && Scene->Props[0].IsValid();
			if (not Scenario.Check(bCanOrder, TEXT("tank_and_prop_exist")))
			{
				return;
			}
			const ECommandQueueError Error = Commands->AttackActor(Scene->Props[0].Get(), true);
			(void)Scenario.Check(Error == ECommandQueueError::NoError, TEXT("attack_prop_accepted"));
		});
		Scenario.WaitUntil(TEXT("shell in air"), [&Scenario]
		{
			for (TActorIterator<AProjectile> It(&Scenario.GetWorld()); It; ++It)
			{
				if (not It->IsHidden())
				{
					return true;
				}
			}
			return false;
		}, EventTimeoutSeconds);
		Scenario.KillPoint(TEXT("shell_to_prop"), PropVictims(Scene));
		Scenario.KillPoint(TEXT("shooter"), UnitVictim(Scene));
		Scenario.Wait(3.f);
	}

	/** Parameters of the protected AOE_DealDamageInRadiusAsync UFUNCTION, in its declared order. */
	struct FBlastParameters
	{
		FVector Epicenter = FVector::ZeroVector;
		float Radius = BlastRadius;
		float BaseDamage = BlastDamage;
		float DamageFalloffExponent = BlastFalloff;
		ERTSDamageType DamageType = ERTSDamageType::Kinetic;
		ETriggerOverlapLogic OverlapLogic = ETriggerOverlapLogic::OverlapBoth;
		TArray<AActor*> ActorsToIgnore;
	};

	void StartPropBlast(FScenario& Scenario, const TSharedRef<FScene>& Scene)
	{
		if (Scene->Props.IsEmpty() || not Scene->Props[0].IsValid())
		{
			return;
		}
		ADestructableEnvActor* Prop = Scene->Props[0].Get();
		UFunction* Blast = Prop->FindFunction(TEXT("AOE_DealDamageInRadiusAsync"));
		if (not Scenario.Check(IsValid(Blast) && Blast->ParmsSize == sizeof(FBlastParameters),
		                       TEXT("blast_function_matches")))
		{
			return;
		}
		FBlastParameters Parameters;
		Parameters.Epicenter = Prop->GetActorLocation();
		Prop->ProcessEvent(Blast, &Parameters);
	}

	/** A prop queries its blast async; prop and targets are gone when the answer arrives. */
	void BuildPropBlast(FScenario& Scenario)
	{
		const TSharedRef<FScene> Scene = MakeShared<FScene>();
		Scenario.Do(TEXT("spawn"), [&Scenario, Scene]
		{
			SpawnProp(Scenario, Scene, BarrelStackPath, FVector::ZeroVector);
			Scene->Unit = Scenario.SpawnUnit(
				PanzerIVPath, FoePlayer, Scenario.GetGround(FVector(PropSpacing, 0.f, 0.f)));
			Scene->Other = Scenario.SpawnUnit(
				MauserPath, FriendPlayer, Scenario.GetGround(FVector(0.f, PropSpacing, 0.f)));
		});
		Scenario.WaitUntil(TEXT("loaded"), [Scene] { return GetIsLoaded(Scene->Other); }, LoadTimeoutSeconds);
		Scenario.Do(TEXT("blast"), [&Scenario, Scene] { StartPropBlast(Scenario, Scene); });
		Scenario.KillPoint(TEXT("source"), PropVictims(Scene));
		Scenario.KillPoint(TEXT("targets"), [Scene]
		{
			return TArray<AActor*>{Scene->Unit.Get(), Scene->Other.Get()};
		});
		Scenario.Wait(3.f);
	}

	bool GetIsAnySoldierUsingCover(const TWeakObjectPtr<AActor>& Unit)
	{
		ASquadController* Squad = Cast<ASquadController>(Unit.Get());
		if (not IsValid(Squad))
		{
			return false;
		}
		for (const ASquadUnit* Soldier : Squad->GetSquadUnitsChecked())
		{
			if (IsValid(Soldier) && Soldier->GetCoverRuntimeState().GetHasAssignment())
			{
				return true;
			}
		}
		return false;
	}

	/** The cover a squad reserved or lies behind is destroyed, then the squad moves on or dies. */
	void BuildCoverDestroyed(FScenario& Scenario)
	{
		const TSharedRef<FScene> Scene = MakeShared<FScene>();
		Scenario.Do(TEXT("spawn"), [&Scenario, Scene]
		{
			SpawnProp(Scenario, Scene, SandbagPath, FVector(CoverDistance, 0.f, 0.f));
			SpawnProp(Scenario, Scene, SandbagPath, FVector(CoverDistance, PropSpacing, 0.f));
			Scene->Unit = Scenario.SpawnUnit(MauserPath, FriendPlayer, Scenario.GetGround(FVector::ZeroVector));
		});
		Scenario.WaitUntil(TEXT("loaded"), [Scene] { return GetIsLoaded(Scene->Unit); }, LoadTimeoutSeconds);
		// The cover finder needs a moment to scan the new walls.
		Scenario.Wait(2.f);
		Scenario.Do(TEXT("move to the walls"), [&Scenario, Scene]
		{
			MoveUnit(Scene->Unit, Scenario.GetGround(FVector(CoverDistance - PropSpacing * 0.5f, 0.f, 0.f)));
		});
		Scenario.WaitUntil(TEXT("cover assigned"),
		                   [Scene] { return GetIsAnySoldierUsingCover(Scene->Unit); }, EventTimeoutSeconds);
		Scenario.KillPoint(TEXT("cover"), PropVictims(Scene));
		Scenario.Wait(2.f);
		Scenario.KillPoint(TEXT("squad_in_cover"), UnitVictim(Scene));
		Scenario.Do(TEXT("destroy walls by damage and move on"), [&Scenario, Scene]
		{
			KillPropByDamage(Scene);
			MoveUnit(Scene->Unit, Scenario.GetGround(FVector(-CoverDistance, 0.f, 0.f)));
		});
		Scenario.Wait(4.f);
	}

	void AttachEffects(FScenario& Scenario, const TSharedRef<FScene>& Scene)
	{
		AActor* Unit = Scene->Unit.Get();
		if (not IsValid(Unit))
		{
			return;
		}
		URTSRadiusPoolSubsystem* Radii = Scenario.GetWorld().GetSubsystem<URTSRadiusPoolSubsystem>();
		if (Scenario.Check(IsValid(Radii), TEXT("radius_subsystem")))
		{
			const int32 Id = Radii->CreateRTSRadius(
				Unit->GetActorLocation(), RadiusSize, ERTSRadiusType::FUllCircle_Weaponrange, RadiusLifetimeSeconds);
			UE_LOG(LogTemp, Display, TEXT("CrashSuite attached effects: radius id %d"), Id);
			Radii->AttachRTSRadiusToActor(Id, Unit, FVector::ZeroVector);
		}
		URTSFireSubsystem* Fires = Scenario.GetWorld().GetSubsystem<URTSFireSubsystem>();
		if (Scenario.Check(IsValid(Fires), TEXT("fire_subsystem")))
		{
			const int32 FireHandle = Fires->SpawnFireAttached(
				Unit, ERTSFireType::Medium, FireLifetimeSeconds, FVector::ZeroVector, FVector::OneVector,
				FRTSFireEffectParams());
			UE_LOG(LogTemp, Display, TEXT("CrashSuite attached effects: fire handle %d"), FireHandle);
		}
		USelectionComponent* Selection = Unit->FindComponentByClass<USelectionComponent>();
		if (IsValid(Selection))
		{
			Selection->SetUnitSelected();
		}
	}

	/** Pooled radius and fire follow a selected, speaking unit that dies before their timers run out. */
	void BuildAttachedEffects(FScenario& Scenario, const TCHAR* UnitPath)
	{
		const TSharedRef<FScene> Scene = MakeShared<FScene>();
		Scenario.Do(TEXT("spawn"), [&Scenario, Scene, UnitPath]
		{
			Scene->Unit = Scenario.SpawnUnit(UnitPath, FriendPlayer, Scenario.GetGround(FVector::ZeroVector));
		});
		Scenario.WaitUntil(TEXT("loaded"), [Scene] { return GetIsLoaded(Scene->Unit); }, LoadTimeoutSeconds);
		Scenario.Do(TEXT("attach effects, select and order"), [&Scenario, Scene]
		{
			AttachEffects(Scenario, Scene);
			MoveUnit(Scene->Unit, Scenario.GetGround(FVector(AttackDistance, 0.f, 0.f)));
		});
		Scenario.KillPoint(TEXT("attached"), UnitVictim(Scene));
		// Past both lifetimes.
		Scenario.Wait(FireLifetimeSeconds + 1.f);
	}
}

using namespace RTSCrashSuite;

RTS_CRASH_SCENARIO(FWeaponsCrushPole, "Weapons.Environment.CrushPole", EGroup::Field, TEXT("approaching"),
                   TEXT("crusher_in_delay"), TEXT("prop_in_delay"))
{
	RTSCrashSuite::Weapons::Environment::BuildCrush(Scenario, RTSCrashSuite::Weapons::Environment::PolePath);
}

RTS_CRASH_SCENARIO(FWeaponsCrushPipes, "Weapons.Environment.CrushVerticalCollapse", EGroup::Field,
                   TEXT("approaching"), TEXT("crusher_in_delay"), TEXT("prop_in_delay"))
{
	RTSCrashSuite::Weapons::Environment::BuildCrush(Scenario, RTSCrashSuite::Weapons::Environment::PipesPath);
}

RTS_CRASH_SCENARIO(FWeaponsCollapseSwap, "Weapons.Environment.CollapseSwap", EGroup::Field, TEXT("death_frame"),
                   TEXT("loading"), TEXT("collapsing"))
{
	RTSCrashSuite::Weapons::Environment::BuildCollapse(Scenario, RTSCrashSuite::Weapons::Environment::BarrelStackPath);
}

RTS_CRASH_SCENARIO(FWeaponsCollapseGeometry, "Weapons.Environment.CollapseGeometry", EGroup::Field,
                   TEXT("death_frame"), TEXT("loading"), TEXT("collapsing"))
{
	RTSCrashSuite::Weapons::Environment::BuildCollapse(Scenario, RTSCrashSuite::Weapons::Environment::DrainPipePath);
}

RTS_CRASH_SCENARIO(FWeaponsCollapseTree, "Weapons.Environment.CollapseTree", EGroup::Field, TEXT("death_frame"),
                   TEXT("loading"), TEXT("collapsing"))
{
	RTSCrashSuite::Weapons::Environment::BuildCollapse(Scenario, RTSCrashSuite::Weapons::Environment::DeadTreePath);
}

RTS_CRASH_SCENARIO(FWeaponsPropTarget, "Weapons.Environment.PropTargeted", EGroup::Field, TEXT("shell_to_prop"),
                   TEXT("shooter"))
{
	RTSCrashSuite::Weapons::Environment::BuildAttackedProp(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsPropBlast, "Weapons.Environment.PropBlast", EGroup::Field, TEXT("source"),
                   TEXT("targets"))
{
	RTSCrashSuite::Weapons::Environment::BuildPropBlast(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsCover, "Weapons.Environment.CoverDestroyed", EGroup::Field, TEXT("cover"),
                   TEXT("squad_in_cover"))
{
	RTSCrashSuite::Weapons::Environment::BuildCoverDestroyed(Scenario);
}

RTS_CRASH_SCENARIO(FWeaponsEffectsTank, "Weapons.Effects.AttachedToTank", EGroup::Field, TEXT("attached"))
{
	RTSCrashSuite::Weapons::Environment::BuildAttachedEffects(Scenario, RTSCrashSuite::Weapons::Environment::PanzerIVPath);
}

RTS_CRASH_SCENARIO(FWeaponsEffectsSquad, "Weapons.Effects.AttachedToSquad", EGroup::Field, TEXT("attached"))
{
	RTSCrashSuite::Weapons::Environment::BuildAttachedEffects(Scenario, RTSCrashSuite::Weapons::Environment::MauserPath);
}

#endif // RTS_WITH_CRASH_SUITE
