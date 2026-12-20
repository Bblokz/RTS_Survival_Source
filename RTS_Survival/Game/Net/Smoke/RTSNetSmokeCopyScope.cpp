// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeCopyScope.h"

#if RTS_WITH_MAP_TESTS
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "UObject/ObjectKey.h"

namespace RTSNetSmokeCopyPrivate
{
	// Game thread only, one smoke client per process. Stack entries also cover nested construction.
	FObjectKey WatchedWorld;
	TSet<FObjectKey> Violations;
	TArray<TSet<FObjectKey>> Allowed;
}

struct FRTSNetSmokeCopyScope::FEvents
{
	TMap<FObjectKey, FString> Spawned;
	TWeakObjectPtr<const AActor> Copy;

	void Snapshot(const AActor& Actor) const
	{
		TSet<FObjectKey>& Parts = RTSNetSmokeCopyPrivate::Allowed.Last();
		Parts.Add(FObjectKey(&Actor));
		TArray<AActor*> Attached;
		Actor.GetAttachedActors(Attached, true, true);
		TArray<AActor*> Children;
		Actor.GetAllChildActors(Children, true);
		Attached.Append(Children);
		for (const AActor* const Part : Attached)
		{
			if (IsValid(Part) && FRTSNetSmokeCopyScope::IsPart(*Part, Actor))
			{
				Parts.Add(FObjectKey(Part));
			}
		}
	}

	void Report(const FObjectKey& Key, const FString& ClassName, const TCHAR* Action) const
	{
		RTSNetSmokeCopyPrivate::Violations.Add(Key);
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE RTCOPY action=%s class=%s"), Action, *ClassName);
	}
};

bool FRTSNetSmokeCopyScope::JudgeActor(const AActor& Actor, const AActor& Carrier, const TSet<const AActor*>& Copies,
                                       int32& AllowedCount, int32& ViolationsCount)
{
	const AActor* Copy = Copies.Contains(&Actor) ? &Actor : &Carrier;
	if (not Copies.Contains(Copy))
	{
		Copy = Actor.GetOwner();
	}
	if (not Copies.Contains(Copy))
	{
		return false;
	}
	if (IsPart(Actor, *Copy))
	{
		++AllowedCount;
		return true;
	}
	if (not RTSNetSmokeCopyPrivate::Violations.Contains(FObjectKey(&Actor)))
	{
		++ViolationsCount;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE RTCOPY action=carried class=%s"), *Actor.GetClass()->GetName());
	}
	return true;
}

/**
 * @return The actor that carries this one: up through child actor components and attachments (an embedded
 * turret, an infantry weapon, a building attachment); the actor itself when nothing carries it.
 */
const AActor& FRTSNetSmokeCopyScope::GetCarrierOfActor(const AActor& Actor)
{
	const AActor* Carrier = &Actor;
	for (;;)
	{
		const AActor* Parent = Carrier->GetParentActor();
		if (Parent == nullptr)
		{
			Parent = Carrier->GetAttachParentActor();
		}
		if (Parent == nullptr || Parent == Carrier)
		{
			return *Carrier;
		}
		Carrier = Parent;
	}
}

bool FRTSNetSmokeCopyScope::IsPart(const AActor& Actor, const AActor& Copy)
{
	const AActor* Root = &Actor;
	while (Root->GetParentComponent() != nullptr && Root->GetParentActor() != nullptr && Root != &Copy)
	{
		Root = Root->GetParentActor();
	}
	const ABuildingExpansion* const Expansion = Cast<ABuildingExpansion>(&Copy);
	const ANomadicVehicle* const Nomad = Cast<ANomadicVehicle>(&Copy);
	return Root == &Copy || (Expansion != nullptr && Expansion->NetCopy_GetIsBuildingAttachment(*Root))
		|| (Nomad != nullptr && Nomad->NetCopy_GetIsBuildingAttachment(*Root));
}

bool FRTSNetSmokeCopyScope::IsExpectedRemoval(const AActor& Actor)
{
	using namespace RTSNetSmokeCopyPrivate;
	return not Allowed.IsEmpty() && Allowed.Last().Contains(FObjectKey(&Actor));
}

int32 FRTSNetSmokeCopyScope::Count(const UWorld& World)
{
	using namespace RTSNetSmokeCopyPrivate;
	return WatchedWorld == FObjectKey(&World) ? Violations.Num() : 0;
}

FRTSNetSmokeCopyScope::FRTSNetSmokeCopyScope(UWorld& World, const AActor* const Copy)
{
	using namespace RTSNetSmokeCopyPrivate;
	static const bool bSmoke = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeClient"));
	if (not bSmoke)
	{
		return;
	}
	if (WatchedWorld != FObjectKey(&World))
	{
		WatchedWorld = FObjectKey(&World);
		Violations.Reset();
	}
	Allowed.AddDefaulted();
	M_World = &World;
	M_Events = MakeShared<FEvents>();
	if (Copy != nullptr)
	{
		SetCopy(*Copy);
		M_Events->Snapshot(*Copy);
	}
	const TSharedPtr<FEvents> Events = M_Events;
	M_Spawn = World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([Events](AActor* Actor)
	{
		if (Actor != nullptr)
		{
			Events->Spawned.Add(FObjectKey(Actor), Actor->GetClass()->GetName());
		}
	}));
	M_Destroy = World.AddOnActorDestroyedHandler(FOnActorDestroyed::FDelegate::CreateLambda([Events](AActor* Actor)
	{
		if (Actor != nullptr && not IsExpectedRemoval(*Actor) && not Events->Spawned.Contains(FObjectKey(Actor)))
		{
			Events->Report(FObjectKey(Actor), Actor->GetClass()->GetName(), TEXT("destroyed"));
		}
	}));
}

void FRTSNetSmokeCopyScope::SetCopy(const AActor& Copy)
{
	if (M_Events)
	{
		M_Events->Copy = &Copy;
		RTSNetSmokeCopyPrivate::Allowed.Last().Add(FObjectKey(&Copy));
	}
}

FRTSNetSmokeCopyScope::~FRTSNetSmokeCopyScope()
{
	if (not M_Events)
	{
		return;
	}
	if (UWorld* const World = M_World.Get())
	{
		World->RemoveOnActorSpawnedHandler(M_Spawn);
		World->RemoveOnActorDestroyedHandler(M_Destroy);
	}
	const AActor* const Copy = M_Events->Copy.Get();
	for (const auto& Pair : M_Events->Spawned)
	{
		const AActor* const Actor = Cast<AActor>(Pair.Key.ResolveObjectPtr());
		if (Actor != nullptr && Copy != nullptr && IsPart(*Actor, *Copy))
		{
			continue;
		}
		M_Events->Report(Pair.Key, Pair.Value, TEXT("spawned"));
	}
	RTSNetSmokeCopyPrivate::Allowed.Pop();
}
#endif
