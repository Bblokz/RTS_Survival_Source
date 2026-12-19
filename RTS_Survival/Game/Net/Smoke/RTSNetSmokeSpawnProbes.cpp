// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeSpawnProbes.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokePools.h"
#include "RTS_Survival/Game/Net/State/RTSNetPoolSlots.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeCopyScope.h"
#if RTS_WITH_MAP_TESTS
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeWorldReader.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Game/Net/Seeding/RTSSeededMapRoll.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Navigation/RTSNavAgents/IRTSNavAgent/IRTSNavAgent.h"
#include "RTS_Survival/PickupItems/Items/ResourcePickup/ResourcePickup.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace RTSNetSmokeSpawnProbesPrivate
{
	using namespace RTSNetSmoke;

	const TCHAR* const SpawnedCheckName = TEXT("gate5_no_gameplay_actor_spawned_on_client_by_itself");
	const TCHAR* const SoldierCheckName = TEXT("gate5_no_squad_soldier_spawned_on_client");
	const TCHAR* const RemovedCheckName = TEXT("gate5_no_gameplay_actor_removed_on_client_by_itself");
	const TCHAR* const OverlapCheckName = TEXT("gate6_overlap_changes_nothing_on_client");

	const TCHAR* const GameModulePackage = TEXT("/Script/RTS_Survival");

	// Most classes a failed check names in its details.
	constexpr int32 MaxListedClasses = 12;
	constexpr int32 MaxProbedProps = 5;
	constexpr int32 MaxProbedPickups = 3;

	// The crush handlers of ADestructableEnvActor, by the lightest vehicle that breaks the prop.
	const FName AnyTankHandlerName(TEXT("HandleBeginOverlap_AnyTank"));
	const FName MediumOrHeavyHandlerName(TEXT("HandleBeginOverlap_MediumOrHeavy"));
	const FName HeavyTankHandlerName(TEXT("HandleBeginOverlap_HeavyTank"));

	/**
	 * Game classes a client may spawn itself: looks and pools that hold no game state. A pooled object (ragdoll,
	 * projectile, bomb, grenade) lies dormant until a shot or a death, which a client does not decide.
	 * Compared with the names of the class and of its parents.
	 */
	const TCHAR* const LocalClassNames[] = {
		TEXT("ApartmentGarrisonSelectable"), TEXT("RTSSlotCapture"), // S3 local capture fixture.
		// Sound and widget pools, radius and build zone display.
		TEXT("RTSPooledAudio"), TEXT("AnimatedIconPoolActor"), TEXT("AnimatedTextPoolActor"),
		TEXT("RTSTimedProgressBarPoolActor"), TEXT("PooledRadiusActor"), TEXT("BuildRadiusZoneDecal"),
		TEXT("DiginProgressBar"), TEXT("RTSRallyPointActor"),
		// Helpers of the client's own player controller, when it has the game's controller.
		TEXT("RTSNavigator"), TEXT("GameUIController"), TEXT("PlayerAimAbility"), TEXT("RTSAsyncSpawner"),
		TEXT("CameraPawn"), TEXT("ConstructionRadiusHelper"), TEXT("BuildingGridOverlay"),
		TEXT("CPPConstructionPreview"), TEXT("FactionUnitPreview"),
		// The same, Blueprints that stand directly on an engine class.
		TEXT("RTS_BP_MarqueeSelection_C"), TEXT("BP_PlayerAimAbilityCursor_C"), TEXT("BP_PlayerRotationArrow_C"),
		TEXT("BP_Player_FormationPositionEffectActor_C"),
		// Dormant pools and their managers.
		TEXT("RTSPooledRagdoll"), TEXT("Projectile"), TEXT("BombActor"), TEXT("GrenadeActor"),
		TEXT("SmallArmsProjectileManager"), TEXT("RTSFireManager"),
		// Stand-ins that only play a look and clear themselves away.
		TEXT("CrowHitProxy"), TEXT("SplinePieceCollapseProxy"), TEXT("CrewEscapeProxy"),
		TEXT("ParachuteJumperProxy"), TEXT("AircraftWreckActor"), TEXT("RadixiteNukeDebrisRain")
	};

	// Spawned at map start from map data alone, the same on the host and on a client (not gated).
	const TCHAR* const ScavengeObjectClassName = TEXT("ScavengeableObject");
	const TCHAR* const ActorSplineClassName = TEXT("RTSActorSpline");
	const TCHAR* const SplineSpawnerClassName = TEXT("ProceduralDestructibleSplineSpawner");

	bool GetHasClassNamed(const UClass* Class, const TCHAR* ClassName)
	{
		for (; Class != nullptr; Class = Class->GetSuperClass())
		{
			if (Class->GetName() == ClassName)
			{
				return true;
			}
		}
		return false;
	}

	/** @return Whether the actor is part of the rules of the game: a unit, something with health or an owner, a prop. */
	bool GetIsGameplayActor(const AActor& Actor)
	{
		return Actor.IsA(ASquadController::StaticClass()) || Actor.IsA(ADestructableEnvActor::StaticClass())
			|| Actor.FindComponentByClass<URTSComponent>() != nullptr
			|| Actor.FindComponentByClass<UHealthComponent>() != nullptr;
	}

	/**
	 * @return Whether the actor is one the map builds for itself at its start: a scavenge object of a loader, or
	 * an actor that a spline actor or a spline spawner owns. A scavenge object spawned any other way has the same
	 * class and is not told apart here.
	 */
	bool GetIsSpawnedByMapRule(const AActor& Actor)
	{
		// A class the host sends is never built locally: the client would hold its own copy beside the host's.
		if (Actor.GetIsReplicated())
		{
			return false;
		}
		if (GetHasClassNamed(Actor.GetClass(), ScavengeObjectClassName))
		{
			return true;
		}
		// Built on both sides from the seed of the match (random prop proxies, decision D17).
		if (Actor.ActorHasTag(FRTSSeededMapRoll::SeededSpawnTag()))
		{
			return true;
		}
		const AActor* const Owner = Actor.GetOwner();
		if (not IsValid(Owner))
		{
			return false;
		}
		if (GetHasClassNamed(Owner->GetClass(), ActorSplineClassName))
		{
			return true;
		}
		for (const UActorComponent* const Component : Owner->GetComponents())
		{
			if (IsValid(Component) && GetHasClassNamed(Component->GetClass(), SplineSpawnerClassName))
			{
				return true;
			}
		}
		return false;
	}

	/** @return Whether a client may hold this actor although it spawned it itself. */
	bool GetIsActorLocalByDesign(const AActor& Actor)
	{
		const UClass* const ActorClass = Actor.GetClass();
		if (Actor.ActorHasTag(TEXT("NetWindowFixture")) && ActorClass->GetFName() == TEXT("ApartmentDestructibleActor"))
		{
			return true;
		}
		for (const TCHAR* const LocalClassName : LocalClassNames)
		{
			if (GetHasClassNamed(ActorClass, LocalClassName))
			{
				return true;
			}
		}
		// An engine class without a Blueprint on top: the HUD, the camera manager, the spectator pawn, a plain
		// holder of an effect.
		return ActorClass->HasAnyClassFlags(CLASS_Native)
			&& ActorClass->GetOutermost()->GetName() != GameModulePackage;
	}

	/** @return The puppet list of this client's state channel; null in a world without one. */
	const FRTSNetClientSquads* FindClientSquads(UWorld& World)
	{
		for (TActorIterator<ARTSNetStateChannel> Iterator(&World); Iterator; ++Iterator)
		{
			if (IsValid(*Iterator) && not Iterator->GetIsHostSide())
			{
				return &Iterator->GetClientSquads();
			}
		}
		return nullptr;
	}

	/** @return The world message reader of this client's state channel; null in a world without one. */
	const FRTSNetClientWorld* FindClientWorld(UWorld& World)
	{
		for (TActorIterator<ARTSNetStateChannel> Iterator(&World); Iterator; ++Iterator)
		{
			if (IsValid(*Iterator) && not Iterator->GetIsHostSide())
			{
				return &Iterator->GetClientWorld();
			}
		}
		return nullptr;
	}

	/**
	 * @return Whether the actor is a soldier a client built for a slot of the host's roster, or is carried by
	 * one. For an actor that is being destroyed: its slot left the roster, so the puppet list no longer holds
	 * it and only the soldier's own mark is left to ask.
	 */
	bool GetIsOrIsCarriedByHostDrivenPuppet(const AActor& Actor)
	{
		const ASquadUnit* const Soldier = Cast<ASquadUnit>(&FRTSNetSmokeCopyScope::GetCarrierOfActor(Actor));
		return Soldier != nullptr && Soldier->GetIsHostDrivenPuppet();
	}

	/**
	 * @return Whether a puppet may carry this actor without the client having spawned anything on its own: the
	 * soldier itself, and what its class brings along through a child actor component (its weapon, a pack).
	 * An actor that puppet-run code spawned and attached or parented to it is not one of those.
	 */
	bool GetIsPuppetOrItsClassPart(const AActor& Actor, const AActor& Carrier)
	{
		return &Actor == &Carrier || Actor.GetParentComponent() != nullptr;
	}

	FString DescribeClassCounts(TMap<FString, int32>& InOutCountPerClass)
	{
		if (InOutCountPerClass.IsEmpty())
		{
			return TEXT("none");
		}
		InOutCountPerClass.ValueSort(TGreater<int32>());
		FString Description;
		int32 Listed = 0;
		for (const TPair<FString, int32>& Entry : InOutCountPerClass)
		{
			if (Listed++ >= MaxListedClasses)
			{
				Description += TEXT(",...");
				break;
			}
			Description += FString::Printf(TEXT("%s%s:%d"), Description.IsEmpty() ? TEXT("") : TEXT(","),
			                               *Entry.Key, Entry.Value);
		}
		return Description;
	}

	FGateCheckResult MakeResult(const TCHAR* Name, const EGateCheckOutcome Outcome, const FString& Details)
	{
		FGateCheckResult Result;
		Result.Name = Name;
		Result.Outcome = Outcome;
		Result.Details = Details;
		return Result;
	}

	bool GetIsGone(const AActor* Actor)
	{
		return not IsValid(Actor) || Actor->IsActorBeingDestroyed();
	}

	/** @return The lightest kind of vehicle that breaks the prop through this component; NONE without a crush handler. */
	ERTSNavAgents GetLightestCrusherOfComponent(const AActor& Prop, const UPrimitiveComponent& Component)
	{
		if (Component.OnComponentBeginOverlap.Contains(&Prop, AnyTankHandlerName))
		{
			return ERTSNavAgents::LightTank;
		}
		if (Component.OnComponentBeginOverlap.Contains(&Prop, MediumOrHeavyHandlerName))
		{
			return ERTSNavAgents::MediumTank;
		}
		if (Component.OnComponentBeginOverlap.Contains(&Prop, HeavyTankHandlerName))
		{
			return ERTSNavAgents::HeavyTank;
		}
		return ERTSNavAgents::NONE;
	}

	/** @return A living vehicle that is heavy enough to break a prop with this handler, or null. */
	ATankMaster* FindVehicleThatCrushes(UWorld& World, const ERTSNavAgents LightestCrusher)
	{
		for (TActorIterator<ATankMaster> Iterator(&World); Iterator; ++Iterator)
		{
			ATankMaster* const Tank = *Iterator;
			if (not IsValid(Tank) || not Tank->IsUnitAlive())
			{
				continue;
			}
			const IRTSNavAgentInterface* const NavAgent = Cast<IRTSNavAgentInterface>(Tank);
			// The kinds are ordered from light to heavy.
			if (NavAgent != nullptr && NavAgent->GetRTSNavAgentType() >= LightestCrusher)
			{
				return Tank;
			}
		}
		return nullptr;
	}

	/** @return The first living unit of the human player, to overlap pickups with. */
	AActor* FindHumanPlayerUnit(UWorld& World)
	{
		for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
		{
			AActor* const Actor = *Iterator;
			if (not IsValid(Actor) || not Actor->IsUnitAlive() || Actor->IsA(AResourcePickup::StaticClass()))
			{
				continue;
			}
			const URTSComponent* const RTSComponent = Actor->FindComponentByClass<URTSComponent>();
			if (RTSComponent != nullptr && RTSComponent->GetOwningPlayer() == RTSPlayers::HumanPlayer)
			{
				return Actor;
			}
		}
		return nullptr;
	}

	/** @brief Fires the begin-overlap event of the component as the engine does when the visitor touches it. */
	void OverlapComponentWithVisitor(UPrimitiveComponent& Component, AActor& Visitor)
	{
		UPrimitiveComponent* const VisitorComponent = Cast<UPrimitiveComponent>(Visitor.GetRootComponent());
		constexpr int32 NoBodyIndex = 0;
		constexpr bool bFromSweep = false;
		Component.OnComponentBeginOverlap.Broadcast(&Component, &Visitor, VisitorComponent, NoBodyIndex, bFromSweep,
		                                            FHitResult());
	}

	struct FOverlapProbeTotals
	{
		// Props that have a crush handler bound, whatever vehicle it needs.
		int32 PropsWithCrushHandler = 0;
		// Props overlapped by a vehicle that is heavy enough to break them: only these can show the gate.
		int32 PropsTried = 0;
		int32 PropsChanged = 0;
		// Pickups that are still enabled.
		int32 PickupsFound = 0;
		// Pickups overlapped by a unit of the human player while a resource manager could take them.
		int32 PickupsTried = 0;
		int32 PickupsChanged = 0;
		bool bHasResourceManager = false;
	};

	void ProbePropOverlaps(UWorld& World, FOverlapProbeTotals& InOutTotals)
	{
		// Collected first: a prop that breaks may change the list of actors.
		TArray<ADestructableEnvActor*> Props;
		for (TActorIterator<ADestructableEnvActor> Iterator(&World); Iterator; ++Iterator)
		{
			if (IsValid(*Iterator) && Iterator->IsUnitAlive())
			{
				Props.Add(*Iterator);
			}
		}
		for (ADestructableEnvActor* const Prop : Props)
		{
			if (InOutTotals.PropsTried >= MaxProbedProps)
			{
				return;
			}
			if (GetIsGone(Prop) || not Prop->IsUnitAlive())
			{
				continue;
			}
			TInlineComponentArray<UPrimitiveComponent*> Components(Prop);
			for (UPrimitiveComponent* const Component : Components)
			{
				const ERTSNavAgents LightestCrusher = IsValid(Component)
					                                      ? GetLightestCrusherOfComponent(*Prop, *Component)
					                                      : ERTSNavAgents::NONE;
				if (LightestCrusher == ERTSNavAgents::NONE)
				{
					continue;
				}
				++InOutTotals.PropsWithCrushHandler;
				ATankMaster* const Crusher = FindVehicleThatCrushes(World, LightestCrusher);
				if (Crusher == nullptr)
				{
					break;
				}
				OverlapComponentWithVisitor(*Component, *Crusher);
				++InOutTotals.PropsTried;
				InOutTotals.PropsChanged += GetIsGone(Prop) || not Prop->IsUnitAlive() ? 1 : 0;
				break;
			}
		}
	}

	void ProbePickupOverlaps(UWorld& World, FOverlapProbeTotals& InOutTotals)
	{
		// Without a resource manager a pickup grants nothing and stays, with or without the gate.
		InOutTotals.bHasResourceManager = FRTS_Statics::GetPlayerResourceManager(&World) != nullptr;
		TArray<AResourcePickup*> Pickups;
		for (TActorIterator<AResourcePickup> Iterator(&World); Iterator; ++Iterator)
		{
			if (IsValid(*Iterator) && Iterator->GetIsItemEnabled())
			{
				Pickups.Add(*Iterator);
			}
		}
		InOutTotals.PickupsFound = Pickups.Num();
		AActor* const Visitor = FindHumanPlayerUnit(World);
		if (Visitor == nullptr || not InOutTotals.bHasResourceManager)
		{
			return;
		}
		for (AResourcePickup* const Pickup : Pickups)
		{
			if (InOutTotals.PickupsTried >= MaxProbedPickups)
			{
				return;
			}
			if (GetIsGone(Pickup))
			{
				continue;
			}
			bool bHasBoundComponent = false;
			TInlineComponentArray<UPrimitiveComponent*> Components(Pickup);
			for (UPrimitiveComponent* const Component : Components)
			{
				if (GetIsGone(Pickup) || not IsValid(Component) || not Component->OnComponentBeginOverlap.IsBound())
				{
					continue;
				}
				bHasBoundComponent = true;
				OverlapComponentWithVisitor(*Component, *Visitor);
			}
			if (not bHasBoundComponent)
			{
				continue;
			}
			++InOutTotals.PickupsTried;
			InOutTotals.PickupsChanged += GetIsGone(Pickup) || not Pickup->GetIsItemEnabled() ? 1 : 0;
		}
	}

	/** @brief Asks for the removal of the first standing building expansion. @return Whether one was asked for. */
	bool ProbeExpansionRemoval(UWorld& World, bool& bOutWasRemoved)
	{
		bOutWasRemoved = false;
		for (TActorIterator<ABuildingExpansion> Iterator(&World); Iterator; ++Iterator)
		{
			ABuildingExpansion* const Expansion = *Iterator;
			// Only a copy of this client can be removed by it; the host's own actors refuse.
			if (not IsValid(Expansion) || GetActorOrigin(*Expansion) == EActorOrigin::Replicated)
			{
				continue;
			}
			constexpr float OnlyThisExpansionRangeCm = 1.f;
			URTSBlueprintFunctionLibrary::DestroyAllBxpsInRange(Expansion->GetActorLocation(),
			                                                    OnlyThisExpansionRangeCm, &World);
			bOutWasRemoved = GetIsGone(Expansion);
			return true;
		}
		return false;
	}
}

TArray<FString> RTSNetSmoke::GetSpawnAndOverlapCheckNames()
{
	using namespace RTSNetSmokeSpawnProbesPrivate;
	return {FString(SpawnedCheckName), FString(SoldierCheckName), FString(RemovedCheckName),
	        FString(OverlapCheckName)};
}

void RTSNetSmoke::BeginClientSpawnWatch(UWorld& World, FClientSpawnWatch& Watch)
{
	using namespace RTSNetSmokeSpawnProbesPrivate;
	if (Watch.bHasBegun)
	{
		return;
	}
	Watch.bHasBegun = true;
	Watch.World = &World;
	Watch.Counts = MakeShared<FClientSpawnWatchCounts>();
	Watch.Counts->bIsWatching = true;
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		const AActor* const Actor = *Iterator;
		// An actor the host drives is removed when the host removes it: that is no removal by this client.
		if (IsValid(Actor) && GetIsGameplayActor(*Actor) && GetActorOrigin(*Actor) != EActorOrigin::Replicated)
		{
			Watch.Counts->WatchedGameplayActors.Add(FObjectKey(Actor));
		}
	}
	const TSharedPtr<FClientSpawnWatchCounts> Counts = Watch.Counts;
	Watch.ActorDestroyedHandle = World.AddOnActorDestroyedHandler(FOnActorDestroyed::FDelegate::CreateLambda(
		[Counts](AActor* Actor)
		{
			if (not Counts->bIsWatching || Actor == nullptr
				|| Counts->WatchedGameplayActors.Remove(FObjectKey(Actor)) == 0)
			{
				return;
			}
			// A puppet leaves when its slot leaves the host's roster: the host removed it, not this client.
			if (Actor->ActorHasTag(FRTSNetPoolSlots::CrystalTag()) || GetIsOrIsCarriedByHostDrivenPuppet(*Actor))
			{
				return;
			}
			// A squad of the map the host said is gone, and the soldiers it takes along: the host's removal too.
			UWorld* const ActorWorld = Actor->GetWorld();
			const FRTSNetClientSquads* const ClientSquads = ActorWorld != nullptr ? FindClientSquads(*ActorWorld) : nullptr;
			if (ClientSquads != nullptr && ClientSquads->GetIsRemovingMapSquad())
			{
				return;
			}
			// An actor of the map the host said is gone (FRTSNetClientWorld), and what it takes along; a copy
			// of an actor the host made during the match leaves on such a record too.
			const FRTSNetClientWorld* const ClientWorld = ActorWorld != nullptr ? FindClientWorld(*ActorWorld) : nullptr;
			if (ClientWorld != nullptr
				&& (ClientWorld->GetIsRemovingMapActor() || FRTSNetSmokeCopyScope::IsExpectedRemoval(*Actor)))
			{
				++Counts->RemovedOnHostWorldRecord;
				return;
			}
			// A unit that died first was ended by its death path: that is judged by the gate 3 checks.
			if (not Actor->IsUnitAlive())
			{
				++Counts->RemovedAfterDeath;
				return;
			}
			++Counts->RemovedAlivePerClass.FindOrAdd(Actor->GetClass()->GetName());
		}));
}

void RTSNetSmoke::ReleaseClientSpawnWatch(FClientSpawnWatch& Watch)
{
	if (Watch.Counts.IsValid())
	{
		Watch.Counts->bIsWatching = false;
	}
	UWorld* const World = Watch.World.Get();
	if (World != nullptr && Watch.ActorDestroyedHandle.IsValid())
	{
		World->RemoveOnActorDestroyedHandler(Watch.ActorDestroyedHandle);
	}
	Watch.ActorDestroyedHandle.Reset();
}

void RTSNetSmoke::JudgeClientSpawning(UWorld& World, FClientSpawnWatch& Watch, TArray<FGateCheckResult>& OutResults)
{
	using namespace RTSNetSmokeSpawnProbesPrivate;
	ReleaseClientSpawnWatch(Watch);

	TMap<FString, int32> SpawnedPerClass;
	int32 PoolCrystals = 0;
	const AActor* const DrivePool = GetClientDrivePool(World);
	int32 SmokeDrivePools = 0;
	int32 SpawnedByItself = 0;
	TMap<FString, int32> MapRulePerClass;
	int32 LocalByDesign = 0;
	int32 LocalByMapRule = 0;
	int32 LocalSoldiers = 0;
	int32 Squads = 0;
	int32 SoldiersHeldBySquads = 0;
	// Soldiers this client built for a slot of the host's roster, and what they carry. Asked of the state
	// channel's puppet list, which only a roster message of the host fills: a soldier the client spawned any
	// other way (its squad's own loading, a reinforcement, a field kit) is not in it and still fails below.
	const FRTSNetClientSquads* const ClientSquads = FindClientSquads(World);
	int32 HostDrivenPuppets = 0;
	int32 HostDrivenPuppetParts = 0;
	// What code running on a puppet spawned and hung on it: the client made that by itself.
	int32 SpawnedByPuppetCode = 0;
	TSet<const AActor*> HostDrivenCopies;
	int32 HostDrivenCopyActors = 0;
	int32 SpawnedByCopyCode = FRTSNetSmokeCopyScope::Count(World);
	if (const FRTSNetClientWorld* const ClientWorld = FindClientWorld(World))
	{
		ClientWorld->GetRuntimeActors().ForEachCopy([&HostDrivenCopies](
			const AActor& Copy, uint32, ERTSNetRuntimeActorKind, const FRTSNetRuntimeActorState&) { HostDrivenCopies.Add(&Copy); });
	}
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		const AActor* const Actor = *Iterator;
		if (not IsValid(Actor))
		{
			continue;
		}
		if (const ASquadController* const Squad = Cast<ASquadController>(Actor))
		{
			++Squads;
			SoldiersHeldBySquads += Squad->GetSquadUnitsCount();
		}
		// A part follows the actor that carries it: its origin, and whether that one may be local.
		const AActor& Carrier = FRTSNetSmokeCopyScope::GetCarrierOfActor(*Actor);
		if (GetActorOrigin(*Actor) != EActorOrigin::Local)
		{
			continue;
		}
		if (Actor == DrivePool)
		{
			++SmokeDrivePools;
			continue;
		}
		if (Actor->ActorHasTag(FRTSNetPoolSlots::CrystalTag()))
		{
			++PoolCrystals;
			continue;
		}
		if (FRTSNetSmokeCopyScope::JudgeActor(*Actor, Carrier, HostDrivenCopies, HostDrivenCopyActors, SpawnedByCopyCode))
		{
			continue;
		}
		if (GetActorOrigin(Carrier) != EActorOrigin::Local)
		{
			continue;
		}
		const bool bIsCarriedByPuppet = ClientSquads != nullptr && ClientSquads->GetIsPuppet(&Carrier);
		if (bIsCarriedByPuppet && not GetIsPuppetOrItsClassPart(*Actor, Carrier))
		{
			++SpawnedByPuppetCode;
			++SpawnedPerClass.FindOrAdd(Actor->GetClass()->GetName());
			continue;
		}
		if (bIsCarriedByPuppet)
		{
			HostDrivenPuppets += Actor == &Carrier ? 1 : 0;
			HostDrivenPuppetParts += Actor == &Carrier ? 0 : 1;
			continue;
		}
		LocalSoldiers += Actor->IsA(ASquadUnit::StaticClass()) ? 1 : 0;
		if (GetIsActorLocalByDesign(*Actor) || GetIsActorLocalByDesign(Carrier))
		{
			++LocalByDesign;
			continue;
		}
		if (GetIsSpawnedByMapRule(*Actor) || GetIsSpawnedByMapRule(Carrier))
		{
			++LocalByMapRule;
			++MapRulePerClass.FindOrAdd(Actor->GetClass()->GetName());
			continue;
		}
		++SpawnedByItself;
		++SpawnedPerClass.FindOrAdd(Actor->GetClass()->GetName());
	}
	// Always something to judge: the client's own camera, HUD and pools are local actors too.
	OutResults.Add(MakeResult(
		SpawnedCheckName,
		SpawnedByItself + SpawnedByPuppetCode + SpawnedByCopyCode > 0 ? EGateCheckOutcome::Failed : EGateCheckOutcome::Passed,
		FString::Printf(TEXT("spawned_by_itself=%d local_by_design=%d local_by_map_rule=%d classes=%s "
			                "map_rule_classes=%s"), SpawnedByItself, LocalByDesign, LocalByMapRule,
		                *DescribeClassCounts(SpawnedPerClass), *DescribeClassCounts(MapRulePerClass))));
	OutResults.Last().Details += FString::Printf(
		TEXT(" host_driven_puppets=%d parts_they_carry=%d spawned_by_puppet_code=%d"), HostDrivenPuppets,
		HostDrivenPuppetParts, SpawnedByPuppetCode);
	OutResults.Last().Details += FString::Printf(TEXT(" pool_crystals=%d host_driven_copies_and_parts=%d spawned_by_copy_code=%d"), PoolCrystals, HostDrivenCopyActors, SpawnedByCopyCode);
	OutResults.Last().Details += FString::Printf(TEXT(" smoke_only_NetSmokeRadixitePool=%d"), SmokeDrivePools);

	// A soldier a squad holds is judged by where it came from: the host's soldiers under a client's squad are
	// no spawn of the client. A held soldier of the client's own is in the world and counted above.
	const bool bHasOwnSoldiers = LocalSoldiers > 0;
	OutResults.Add(MakeResult(
		SoldierCheckName,
		bHasOwnSoldiers ? EGateCheckOutcome::Failed : (Squads > 0 ? EGateCheckOutcome::Passed : EGateCheckOutcome::Vacuous),
		FString::Printf(TEXT("squads=%d soldiers_spawned_by_itself=%d soldiers_held_by_squads=%d"), Squads,
		                LocalSoldiers, SoldiersHeldBySquads)));
	OutResults.Last().Details += FString::Printf(TEXT(" host_driven_puppets=%d"), HostDrivenPuppets);

	FClientSpawnWatchCounts EmptyCounts;
	FClientSpawnWatchCounts& Counts = Watch.Counts.IsValid() ? *Watch.Counts : EmptyCounts;
	int32 RemovedAlive = 0;
	for (const TPair<FString, int32>& Entry : Counts.RemovedAlivePerClass)
	{
		RemovedAlive += Entry.Value;
	}
	// Vacuous until the client tries a removal itself (ProbeClientRemovalAndOverlaps): watching alone proves little.
	OutResults.Add(MakeResult(
		RemovedCheckName, RemovedAlive > 0 ? EGateCheckOutcome::Failed : EGateCheckOutcome::Vacuous,
		FString::Printf(TEXT("removed_by_itself_while_alive=%d classes=%s removed_after_death=%d "
			                "removed_on_host_world_record_not_counted=%d"), RemovedAlive,
		                *DescribeClassCounts(Counts.RemovedAlivePerClass), Counts.RemovedAfterDeath,
		                Counts.RemovedOnHostWorldRecord)));
}

void RTSNetSmoke::ProbeClientRemovalAndOverlaps(UWorld& World, TArray<FGateCheckResult>& InOutSpawnResults,
                                                FGateCheckResult& OutOverlapResult)
{
	using namespace RTSNetSmokeSpawnProbesPrivate;
	FOverlapProbeTotals Overlaps;
	ProbePropOverlaps(World, Overlaps);
	ProbePickupOverlaps(World, Overlaps);
	const int32 OverlapsTried = Overlaps.PropsTried + Overlaps.PickupsTried;
	const int32 OverlapsChanged = Overlaps.PropsChanged + Overlaps.PickupsChanged;
	EGateCheckOutcome OverlapOutcome = OverlapsTried > 0 ? EGateCheckOutcome::Passed : EGateCheckOutcome::Vacuous;
	if (OverlapsChanged > 0)
	{
		OverlapOutcome = EGateCheckOutcome::Failed;
	}
	OutOverlapResult = MakeResult(
		OverlapCheckName, OverlapOutcome,
		FString::Printf(TEXT("props_with_crush_handler=%d props_overlapped_by_heavy_enough_vehicle=%d "
			                "props_broken=%d pickups=%d resource_manager=%d pickups_overlapped=%d pickups_taken=%d"),
		                Overlaps.PropsWithCrushHandler, Overlaps.PropsTried, Overlaps.PropsChanged,
		                Overlaps.PickupsFound, Overlaps.bHasResourceManager ? 1 : 0, Overlaps.PickupsTried,
		                Overlaps.PickupsChanged));

	// After the overlaps: a removed expansion must not change what they find.
	bool bWasExpansionRemoved = false;
	const bool bHasTriedRemoval = ProbeExpansionRemoval(World, bWasExpansionRemoved);
	for (FGateCheckResult& Result : InOutSpawnResults)
	{
		if (Result.Name != RemovedCheckName)
		{
			continue;
		}
		Result.Details += FString::Printf(TEXT(" expansions_asked_to_remove=%d of_those_removed=%d"),
		                                  bHasTriedRemoval ? 1 : 0, bWasExpansionRemoved ? 1 : 0);
		if (bWasExpansionRemoved)
		{
			Result.Outcome = EGateCheckOutcome::Failed;
		}
		else if (bHasTriedRemoval && Result.Outcome == EGateCheckOutcome::Vacuous)
		{
			Result.Outcome = EGateCheckOutcome::Passed;
		}
	}
}

#endif // RTS_WITH_MAP_TESTS
