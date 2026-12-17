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
	const bool bIsSetUp = Actor->bAlwaysRelevant && not Actor->IsReplicatingMovement();
	if (bIsSetUp)
	{
		return false;
	}
	// A pawn is otherwise only sent to a client whose viewer is near it, and never while the host's fog hides
	// it; an RTS camera is near nothing.
	Actor->bAlwaysRelevant = true;
	// TODO(net slice 2): the engine only sends what an actor is attached to while the actor replicates its
	// movement (AActor::GetReplicatedCustomConditionState, ActorReplication.cpp:565), so a vehicle that is attached to another actor
	// on the host (carried, towed, loaded) is not attached on the client from here on. Slice 2 has to carry the
	// attach state in its entries or leave movement replication on while a pawn is attached.
	Actor->SetReplicatingMovement(false);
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
