// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHeartComponent.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Collapse/DestroySpawnActorsParameters.h"
#include "RTS_Survival/Collapse/FRTS_Collapse/FRTS_Collapse.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

const FName UPDHeartComponent::BeatTag = TEXT("PDBeat");
const FName UPDHeartComponent::EggTag = TEXT("PDEgg");

void UPDHeartComponent::BeginPlay()
{
	Super::BeginPlay();
	FindMeshes();
	SetEggCount(EggsAtStart);
	OnSunk.AddUObject(this, &UPDHeartComponent::LeaveHusk);
}

void UPDHeartComponent::FindMeshes()
{
	M_Eggs.Reset();
	TArray<UPrimitiveComponent*> Beating;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(BeatTag))
		{
			Beating.Add(Mesh);
		}
		if (Mesh->ComponentHasTag(EggTag))
		{
			M_Eggs.Add(Mesh);
		}
	}
	M_Eggs.Sort([](const UStaticMeshComponent& Left, const UStaticMeshComponent& Right)
	{
		return Left.GetName() < Right.GetName();
	});
	if (Beating.IsEmpty() || M_Eggs.Num() != MaxEggs)
	{
		RTSFunctionLibrary::ReportError("The heart " + GetNameSafe(GetOwner()) + " needs meshes with the tag PDBeat and three with PDEgg");
	}
	SetMeshes(Beating);
}

void UPDHeartComponent::SetEggCount(const int32 NewEggCount)
{
	M_EggCount = FMath::Clamp(NewEggCount, 0, MaxEggs);
	for (int32 Index = 0; Index < M_Eggs.Num(); ++Index)
	{
		if (IsValid(M_Eggs[Index]))
		{
			M_Eggs[Index]->SetVisibility(Index < M_EggCount);
		}
	}
}

void UPDHeartComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                      FActorComponentTickFunction* const ThisTickFunction)
{
	// Read here and not told by the building, because the copy on a co-op guest dies without the events of the host.
	AActor* const Heart = GetOwner();
	if (not GetBeat().GetIsDying() && IsValid(Heart) && not Heart->IsUnitAlive())
	{
		StartDeathWithOwner();
	}
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

void UPDHeartComponent::StartDeathWithOwner()
{
	const UHealthComponent* const Health = GetOwner()->FindComponentByClass<UHealthComponent>();
	if (IsValid(Health))
	{
		Health->MakeHealthBarInvisible();
	}
	StartDeath();
}

void UPDHeartComponent::LeaveHusk()
{
	AActor* const Heart = GetOwner();
	if (not IsValid(Heart))
	{
		return;
	}
	FDestroySpawnActorsParameters Remains;
	// The husk draws a frame or more after it is made; until then the sunken heart, which has the same shape, stays.
	constexpr float OverlapSeconds = 0.15f;
	Remains.DelayTillDestroyActor = OverlapSeconds;
	if (GetHasHusk())
	{
		// The place of the heart is added to this, its rotation is not.
		FDestroySpawnActor Husk;
		Husk.ActorToSpawn = HuskClass;
		Husk.SpawnTransform.SetRotation(Heart->GetActorQuat());
		Remains.ActorsToSpawn.Add(Husk);
	}
	FRTS_Collapse::OnDestroySpawnActors(Heart, Remains, FCollapseFX());
}
