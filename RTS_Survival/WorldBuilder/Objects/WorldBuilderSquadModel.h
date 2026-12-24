// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** A soldier or gun of a squad, and where the builder shows it. */
struct FWorldBuilderSquadMember
{
	UClass* ActorClass = nullptr;
	// Relative to the squad.
	FTransform Transform;
};

/** What a squad looks like before its soldiers exist: a squad itself has no meshes, a match loads them later. */
namespace WorldBuilderSquadModel
{
	/** @return Every soldier and the gun of the squad; empty when the class is no squad. Loads their classes. */
	TArray<FWorldBuilderSquadMember> ListMembers(const UClass& SquadClass);
}
