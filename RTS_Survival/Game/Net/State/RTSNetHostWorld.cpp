// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetHostWorld.h"

#include "RTS_Survival/Game/Net/State/RTSNetPoolSlots.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/ReplicatedState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LevelInstance/LevelInstanceInterface.h"
#include "LevelInstance/LevelInstanceSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/SoftObjectPath.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentGarrisonSelectable.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/Game/Net/RTSNetHostDrivenCopy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/PickupItems/Items/ItemsMaster.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/SquadController.h"

namespace RTSNetHostWorldPrivate
{
	// Command line of the host: plain actors with health spawned during the match become replicated actors.
	const TCHAR* const PlainActorsSwitch = TEXT("RTSNetPlainActors");
	// Level instances nested deeper than this are not followed; no map comes near it.
	constexpr int32 MaxLevelInstanceDepth = 8;
}

bool FRTSNetWorldRules::GetIsMapActorWhoseRemovalIsTold(const AActor& Actor)
{
	return GetIsMapActorOfToldKind(Actor) && GetIsInLevelNamedAlikeOnBothSides(Actor);
}

bool FRTSNetWorldRules::GetIsTakenAwayOnHostsWord(const AActor& Actor)
{
	if (not FRTSNetRole::GetIsConnectedClient(Actor))
	{
		return false;
	}
	return Actor.GetIsReplicated() || Actor.ActorHasTag(FRTSNetHostDrivenCopy::GetTag())
		|| Actor.ActorHasTag(FRTSNetPoolSlots::CrystalTag())
		|| GetIsMapActorWhoseRemovalIsTold(Actor);
}

bool FRTSNetWorldRules::GetIsMapActorOfToldKind(const AActor& Actor)
{
	if (not Actor.IsNetStartupActor() || Actor.GetIsReplicated())
	{
		return false;
	}
	const UClass* const Class = Actor.GetClass();
	return Class != nullptr && GetIsClassWhoseMapRemovalIsTold(*Class);
}

bool FRTSNetWorldRules::GetIsInLevelNamedAlikeOnBothSides(const AActor& Actor)
{
	using namespace RTSNetHostWorldPrivate;
	const UWorld* const World = Actor.GetWorld();
	const ULevelInstanceSubsystem* const LevelInstances = World != nullptr ? World->GetSubsystem<ULevelInstanceSubsystem>() : nullptr;
	const ULevel* Level = Actor.GetLevel();
	// From the actor's level outwards: a level instance inside a level instance is named after both.
	for (int32 Depth = 0; Depth < MaxLevelInstanceDepth; ++Depth)
	{
		if (Level == nullptr || World == nullptr || Level == World->PersistentLevel)
		{
			return true;
		}
		// A sublevel of the map and a cell of a partitioned world carry the name they were saved with; only a
		// level instance is loaded under a made-up name. One that was placed in a map makes that name from its
		// actor's name, which both sides share; one spawned during play makes it from an id of its own, which a
		// client only has when the level-instance actor itself replicates (ALevelInstance::LevelInstanceSpawnGuid).
		const AActor* const Owner = LevelInstances != nullptr ? Cast<AActor>(LevelInstances->GetOwningLevelInstance(Level)) : nullptr;
		if (Owner == nullptr)
		{
			return true;
		}
		if (not Owner->IsNameStableForNetworking() && not Owner->GetIsReplicated())
		{
			return false;
		}
		Level = Owner->GetLevel();
	}
	return false;
}

bool FRTSNetWorldRules::GetIsClassWhoseMapRemovalIsTold(const UClass& Class)
{
	if (Class.IsChildOf(AApartmentGarrisonSelectable::StaticClass()))
	{
		return false;
	}
	// A capture actor is replaced by what was captured: the host destroys it, and so must the client's copy.
	return Class.IsChildOf(AHPActorObjectsMaster::StaticClass()) || Class.IsChildOf(AItemsMaster::StaticClass())
		|| Class.IsChildOf(ACaptureActor::StaticClass());
}

FRTSNetMapActorKey FRTSNetWorldRules::MakeMapActorKey(const AActor& Actor)
{
	FRTSNetMapActorKey Key;
	Key.ActorName = Actor.GetName();
	const ULevel* const Level = Actor.GetLevel();
	const UWorld* const World = Actor.GetWorld();
	const bool bIsInPersistentLevel = Level == nullptr || World == nullptr || Level == World->PersistentLevel;
	if (not bIsInPersistentLevel)
	{
		// As the engine names the level of a destroyed startup actor: the package, without the prefix a play
		// session in the editor gives it, which differs from process to process.
		Key.LevelPackage = UWorld::RemovePIEPrefix(Level->GetOutermost()->GetName());
	}
	return Key;
}

bool FRTSNetWorldRules::TryGetClassToAnnounce(const AActor& Actor, FString& OutClassPath)
{
	const UClass* const Class = Actor.GetClass();
	if (Class == nullptr || Class->HasAnyClassFlags(CLASS_Native) || Actor.IsNetStartupActor())
	{
		return false;
	}
	// The kinds the engine brings to a client: unit pawns, squad controllers and, when they are set up for it,
	// plain actors with health.
	const bool bArrivesByEngine = FRTSNetHostPawnRegistry::GetIsUnitPawn(Actor)
		|| Actor.IsA(ASquadController::StaticClass())
		|| (FRTSNetHostPlainActors::GetIsEnabled() && FRTSNetHostPlainActors::GetIsPlainActor(Actor));
	if (not bArrivesByEngine)
	{
		return false;
	}
	OutClassPath = Class->GetPathName();
	return true;
}

bool FRTSNetWorldRules::GetIsUnitTypeAClientReceives(const EAllUnitType UnitType)
{
	switch (UnitType)
	{
	case EAllUnitType::UNType_Squad:
	case EAllUnitType::UNType_Harvester:
	case EAllUnitType::UNType_Tank:
	case EAllUnitType::UNType_Nomadic:
	case EAllUnitType::UNType_Aircraft:
		return true;
	default:
		return false;
	}
}

void FRTSNetClassUse::NoteClassAboutToBeUsed(const UObject* WorldContextObject, const FSoftObjectPath& ClassPath,
                                             const EAllUnitType UnitType)
{
	if (not FRTSNetWorldRules::GetIsUnitTypeAClientReceives(UnitType))
	{
		return;
	}
	UWorld* const World = GEngine != nullptr
		                      ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
		                      : nullptr;
	// A standalone game and a client leave here.
	if (not FRTSNetRole::GetIsNetworkedMatch(World) || FRTSNetRole::GetIsConnectedClient(World) || ClassPath.IsNull())
	{
		return;
	}
	const FString ClassPathText = ClassPath.ToString();
	for (TActorIterator<ARTSNetStateChannel> Iterator(World); Iterator; ++Iterator)
	{
		ARTSNetStateChannel* const Channel = *Iterator;
		if (IsValid(Channel) && Channel->GetIsHostSide())
		{
			Channel->NoteClassInUse(ClassPathText);
		}
	}
}

bool FRTSNetHostPlainActors::GetIsEnabled()
{
	static const bool bIsEnabled = FParse::Param(FCommandLine::Get(), RTSNetHostWorldPrivate::PlainActorsSwitch);
	return bIsEnabled;
}

bool FRTSNetHostPlainActors::GetIsPlainActor(const AActor& Actor)
{
	return not Actor.IsNetStartupActor() && Actor.IsA(AHPActorObjectsMaster::StaticClass())
		&& not Actor.ActorHasTag(FRTSNetPoolSlots::CrystalTag());
}

bool FRTSNetHostPlainActors::TrySetUp(AActor& Actor)
{
	// The engine takes a change of replication only from an initialized actor (AActor::SetReplicates).
	if (not Actor.IsActorInitialized())
	{
		return false;
	}
	if (Actor.GetIsReplicated())
	{
		return true;
	}
	// A building is near no viewer the engine knows of: an RTS camera is near nothing.
	Actor.bAlwaysRelevant = true;
	// The place is sent whenever it changes: an expansion is spawned at the spawner and set down later. It
	// costs one comparison per update while the actor stands. A building's facing needs the finer of the
	// engine's two rotation formats.
	Actor.SetReplicatingMovement(true);
	Actor.GetReplicatedMovement_Mutable().RotationQuantizationLevel = ERotatorQuantization::ShortComponents;
	Actor.SetNetUpdateFrequency(PlainActorNetUpdateFrequency);
	Actor.SetReplicates(true);
	Actor.ForceNetUpdate();
	++M_NumSetUp;
	return true;
}

void FRTSNetHostPlainActors::AddActor(AActor* Actor)
{
	if (not GetIsEnabled() || not IsValid(Actor) || not GetIsPlainActor(*Actor))
	{
		return;
	}
	if (not TrySetUp(*Actor))
	{
		M_PendingSetUp.AddUnique(Actor);
	}
}

void FRTSNetHostPlainActors::AddAllOf(UWorld& World)
{
	if (not GetIsEnabled())
	{
		return;
	}
	for (TActorIterator<AHPActorObjectsMaster> Iterator(&World); Iterator; ++Iterator)
	{
		AddActor(*Iterator);
	}
}

void FRTSNetHostPlainActors::SetUpPendingActors()
{
	for (int32 Index = M_PendingSetUp.Num() - 1; Index >= 0; --Index)
	{
		AActor* const Actor = M_PendingSetUp[Index].Get();
		if (not IsValid(Actor) || TrySetUp(*Actor))
		{
			M_PendingSetUp.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		}
	}
}
