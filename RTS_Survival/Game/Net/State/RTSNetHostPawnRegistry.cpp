// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetHostPawnRegistry.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

bool FRTSNetHostPawnRegistry::GetIsUnitPawn(const AActor& Actor)
{
	// Nomadic vehicles and trains (ATrainUnit) are tank masters too. Soldiers are left out on purpose: a client gets them from its squads,
	// not as actors of the engine.
	return Actor.IsA(ATankMaster::StaticClass()) || Actor.IsA(AAircraftMaster::StaticClass());
}

bool FRTSNetHostPawnRegistry::TryRegister(AActor* Actor)
{
	if (not IsValid(Actor) || not Actor->GetIsReplicated() || not GetIsUnitPawn(*Actor))
	{
		return false;
	}
	// A pawn that is attached to another actor keeps its movement replication: see below.
	const bool bIsAttached = Actor->GetAttachParentActor() != nullptr;
	const bool bIsSetUp = Actor->bAlwaysRelevant && (bIsAttached || not Actor->IsReplicatingMovement());
	if (bIsSetUp)
	{
		return false;
	}
	// A pawn is otherwise only sent to a client whose viewer is near it, and never while the host's fog hides
	// it; an RTS camera is near nothing.
	Actor->bAlwaysRelevant = true;
	// The engine only sends what an actor is attached to while the actor replicates its movement
	// (AActor::GetReplicatedCustomConditionState, ActorReplication.cpp:565). FRTSNetHostUnits therefore turns
	// movement replication back on for as long as a pawn is attached to another actor (carried, towed, loaded),
	// and the set-up of a later client must not switch it off under a pawn that is attached now.
	if (not bIsAttached)
	{
		Actor->SetReplicatingMovement(false);
	}
	Actor->SetNetUpdateFrequency(UnitNetUpdateFrequency);
	++M_NumRegistered;
	return true;
}

int32 FRTSNetHostPawnRegistry::RegisterAllOf(UWorld& World)
{
	int32 NumSetUp = 0;
	for (TActorIterator<APawn> Iterator(&World); Iterator; ++Iterator)
	{
		NumSetUp += TryRegister(*Iterator) ? 1 : 0;
	}
	return NumSetUp;
}
