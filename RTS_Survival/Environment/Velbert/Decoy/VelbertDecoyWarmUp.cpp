// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDecoyWarmUp.h"
#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinLookWarmUp.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "TimerManager.h"
#include "VelbertDummy.h"
#include "VelbertLie.h"
#include "VelbertOpeningLamp.h"

namespace VelbertWarmUpConstants
{
	// After the ruins have started theirs, which happens in the first tick.
	constexpr float DelaySeconds = 0.1f;
}

bool UVelbertDecoyWarmUp::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UVelbertDecoyWarmUp::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (not FApp::CanEverRender() || not TActorIterator<AVelbertDummy>(&World))
	{
		return;
	}
	FTimerHandle Unused;
	constexpr bool bLoop = false;
	World.GetTimerManager().SetTimer(Unused, this, &UVelbertDecoyWarmUp::StartWarmUp, VelbertWarmUpConstants::DelaySeconds, bLoop);
}

void UVelbertDecoyWarmUp::Deinitialize()
{
	if (IsValid(M_WarmUp))
	{
		M_WarmUp->Stop();
	}
	Super::Deinitialize();
}

void UVelbertDecoyWarmUp::StartWarmUp()
{
	UWorld* const World = GetWorld();
	if (World == nullptr || GetIsAlreadyRunning())
	{
		return;
	}
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags |= RF_Transient;
	M_Holder = World->SpawnActor<AActor>(Parameters);
	if (not IsValid(M_Holder))
	{
		return;
	}
	M_WarmUp = NewObject<URuinLookWarmUp>(this);
	// First what the next minutes show, then the holes of all walls. The defaults of the settings name no rubble.
	M_WarmUp->Start(*M_Holder, *GetDefault<URuinFallSettings>());
	for (TActorIterator<AVelbertDummy> It(World); It; ++It)
	{
		AddLooks(**It);
	}
	for (TActorIterator<AVelbertLie> It(World); It; ++It)
	{
		AddLooks(**It);
	}
	for (TActorIterator<AVelbertOpeningLamp> It(World); It; ++It)
	{
		AddLooks(**It);
	}
}

void UVelbertDecoyWarmUp::AddLooks(const AActor& Owner)
{
	TInlineComponentArray<UStaticMeshComponent*> Meshes;
	Owner.GetComponents(Meshes);
	for (const UStaticMeshComponent* const Mesh : Meshes)
	{
		if (IsValid(Mesh->GetStaticMesh()))
		{
			M_WarmUp->Add(FRuinLook::From(*Mesh));
		}
	}
}

bool UVelbertDecoyWarmUp::GetIsAlreadyRunning() const
{
	for (TActorIterator<AVelbertDummy> It(GetWorld()); It; ++It)
	{
		const UWallHoleDamageComponent* const Holes = It->FindComponentByClass<UWallHoleDamageComponent>();
		if (IsValid(Holes) && Holes->MayShowHoles.IsBound())
		{
			return true;
		}
	}
	return false;
}
