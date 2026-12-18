// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetHostWorld.h"

#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/ReplicatedState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/SoftObjectPath.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentGarrisonSelectable.h"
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
}

bool FRTSNetWorldRules::GetIsMapActorWhoseRemovalIsTold(const AActor& Actor)
{
	if (not Actor.IsNetStartupActor() || Actor.GetIsReplicated())
	{
		return false;
	}
	const UClass* const Class = Actor.GetClass();
	return Class != nullptr && GetIsClassWhoseMapRemovalIsTold(*Class);
}

bool FRTSNetWorldRules::GetIsClassWhoseMapRemovalIsTold(const UClass& Class)
{
	if (Class.IsChildOf(AApartmentGarrisonSelectable::StaticClass()))
	{
		return false;
	}
	return Class.IsChildOf(AHPActorObjectsMaster::StaticClass()) || Class.IsChildOf(AItemsMaster::StaticClass());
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
	return not Actor.IsNetStartupActor() && Actor.IsA(AHPActorObjectsMaster::StaticClass());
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
