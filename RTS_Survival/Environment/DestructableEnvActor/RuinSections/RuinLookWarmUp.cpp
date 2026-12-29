// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinLookWarmUp.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PSOPrecache.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RuinSectionComponent.h"
#include "RuinSectionSet.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinLook, Log, All);

namespace RuinLookConstants
{
	constexpr float StepSeconds = 0.05f;
	constexpr int32 WallsPerStep = 12;
	// The project prepares at most 32 at once; this stays well below, the match runs meanwhile.
	constexpr int32 MaxProbes = 8;
	constexpr double GiveUpSeconds = 60.;
	// A wall that is hit too early shows its holes after this in any case.
	constexpr double MaxHoldSeconds = 1.;
	// The renderer runs up to three frames behind the game.
	constexpr uint64 DrawnFrames = 5;
	constexpr double ProbeDepth = -50000.;
	constexpr double ProbeSize = 0.01;
}

FString FRuinLook::GetKey() const
{
	const FString Key = FString::Printf(TEXT("%d%d%d%d%d"), int32(Mobility), bIsInstanced ? 1 : 0, bCastsShadow ? 1 : 0, bIsMirrored ? 1 : 0,
	                              IsValid(Mesh) && Mesh->HasValidNaniteData() ? 1 : 0);
	const int32 Slots = IsValid(Mesh) ? Mesh->GetStaticMaterials().Num() : 0;
	TArray<FString> Names;
	for (int32 Slot = 0; Slot < Slots; ++Slot)
	{
		const UMaterialInterface* const Worn = Materials.IsValidIndex(Slot) && IsValid(Materials[Slot]) ? Materials[Slot].Get() : Mesh->GetMaterial(Slot);
		Names.AddUnique(GetPathNameSafe(Worn));
	}
	Names.Sort();
	return Key + FString::Join(Names, TEXT("|"));
}

FRuinLook FRuinLook::From(const UStaticMeshComponent& Component)
{
	FRuinLook Look;
	Look.Mesh = Component.GetStaticMesh();
	for (int32 Slot = 0; Slot < Component.GetNumMaterials(); ++Slot)
	{
		Look.Materials.Add(Component.GetMaterial(Slot));
	}
	Look.Mobility = Component.Mobility;
	Look.bIsInstanced = Component.IsA<UInstancedStaticMeshComponent>();
	Look.bCastsShadow = Component.CastShadow;
	Look.bIsMirrored = Component.GetComponentTransform().GetDeterminant() < 0.;
	return Look;
}

// ---------------------------------------------------------------- what to prepare

void URuinLookWarmUp::Start(AActor& Holder, const URuinFallSettings& Settings)
{
	if (not FApp::CanEverRender())
	{
		return;
	}
	M_Holder = &Holder;
	M_StartSeconds = FPlatformTime::Seconds();
	bool bIsCold = false;
#if RTS_WITH_MAP_TESTS
	// A rehearsal of a hit that comes before anything is ready.
	bIsCold = FParse::Param(FCommandLine::Get(), TEXT("RTSRuinFallColdLooks"));
#endif
	for (TActorIterator<AActor> It(Holder.GetWorld()); It; ++It)
	{
		UWallHoleDamageComponent* const Holes = It->FindComponentByClass<UWallHoleDamageComponent>();
		if (not IsValid(Holes) || not IsValid(Holes->GetWallMeshComponent()))
		{
			continue;
		}
		Holes->MayShowHoles.BindUObject(this, &URuinLookWarmUp::GetMayShowHoles, TWeakObjectPtr<UWallHoleDamageComponent>(Holes));
		if (not bIsCold)
		{
			M_Walls.Add(Holes);
		}
	}
	for (UStaticMesh* const Mesh : bIsCold ? TArray<UStaticMesh*>() : Settings.GetAllRubble())
	{
		FRuinLook Look;
		Look.Mesh = Mesh;
		Look.bIsInstanced = true;
		Add(Look);
	}
	constexpr bool bLoop = true;
	Holder.GetWorld()->GetTimerManager().SetTimer(M_Timer, this, &URuinLookWarmUp::Step, RuinLookConstants::StepSeconds, bLoop);
}

void URuinLookWarmUp::Stop()
{
	const UWorld* const World = IsValid(M_Holder) ? M_Holder->GetWorld() : nullptr;
	if (World != nullptr)
	{
		World->GetTimerManager().ClearTimer(M_Timer);
	}
	M_Queue.Reset();
	for (UStaticMeshComponent* const Probe : M_Probes)
	{
		if (IsValid(Probe))
		{
			Probe->DestroyComponent();
		}
	}
	M_Probes.Reset();
}

void URuinLookWarmUp::Add(const FRuinLook& Look)
{
	if (not IsValid(Look.Mesh) || not IsValid(M_Holder))
	{
		return;
	}
	bool bIsKnown = false;
	M_Known.Add(Look.GetKey(), &bIsKnown);
	if (not bIsKnown)
	{
		M_Queue.Add(Look);
	}
}

FRuinLook URuinLookWarmUp::GetHoleLook(const UWallHoleDamageComponent& Holes)
{
	FRuinLook Look = FRuinLook::From(*Holes.GetWallMeshComponent());
	const TArray<TObjectPtr<UMaterialInterface>>& Damaged = Holes.GetDamagedMaterials();
	for (int32 Slot = 0; Slot < FMath::Min(Look.Materials.Num(), Damaged.Num()); ++Slot)
	{
		if (IsValid(Damaged[Slot]))
		{
			Look.Materials[Slot] = Damaged[Slot];
		}
	}
	return Look;
}

void URuinLookWarmUp::AddWall(const UWallHoleDamageComponent& Holes)
{
	Add(GetHoleLook(Holes));
	const URuinSectionComponent* const Sections = Holes.GetOwner()->FindComponentByClass<URuinSectionComponent>();
	if (not IsValid(Sections) || not Sections->GetIsUsable())
	{
		return;
	}
	// Houses of one kind in the same clothes have the same sections.
	bool bIsKnown = false;
	M_Known.Add(GetNameSafe(Sections->SectionSet) + FRuinLook::From(*Holes.GetWallMeshComponent()).GetKey(), &bIsKnown);
	if (bIsKnown)
	{
		return;
	}
	TArray<FRuinLook> Looks;
	Sections->CollectLooks(Looks);
	for (const FRuinLook& Look : Looks)
	{
		Add(Look);
	}
}

// ---------------------------------------------------------------- a few at a time

void URuinLookWarmUp::Step()
{
	if (not IsValid(M_Holder))
	{
		return;
	}
	StepWalls();
	StepProbes();
	StepHeldWalls();
	if (not bM_HasReported && M_Walls.IsEmpty() && GetWaiting() == 0)
	{
		bM_HasReported = true;
		UE_LOG(LogRuinLook, Display, TEXT("RTS_RUINFALL LOOKS ready: %d in %.1f s"), M_Ready.Num(), FPlatformTime::Seconds() - M_StartSeconds);
	}
}

void URuinLookWarmUp::StepWalls()
{
	for (int32 Count = 0; Count < RuinLookConstants::WallsPerStep && not M_Walls.IsEmpty(); ++Count)
	{
		const UWallHoleDamageComponent* const Holes = M_Walls.Pop(EAllowShrinking::No).Get();
		if (IsValid(Holes) && IsValid(Holes->GetOwner()) && IsValid(Holes->GetWallMeshComponent()))
		{
			AddWall(*Holes);
		}
	}
}

void URuinLookWarmUp::StepProbes()
{
	using namespace RuinLookConstants;
	const double Now = FPlatformTime::Seconds();
	for (int32 Index = M_Probes.Num() - 1; Index >= 0; --Index)
	{
		const bool bIsLate = Now - M_ProbeStarts[Index] > GiveUpSeconds;
		if (not GetIsProbeDrawn(Index) && not bIsLate)
		{
			continue;
		}
		M_Ready.Add(M_ProbeKeys[Index]);
		if (IsValid(M_Probes[Index]))
		{
			M_Probes[Index]->DestroyComponent();
		}
		M_Probes.RemoveAt(Index);
		M_ProbeKeys.RemoveAt(Index);
		M_ProbeStarts.RemoveAt(Index);
		M_ProbeFrames.RemoveAt(Index);
	}
	while (M_Probes.Num() < MaxProbes && not M_Queue.IsEmpty())
	{
		const FRuinLook Look = M_Queue[0];
		M_Queue.RemoveAt(0);
		StartProbe(Look, Look.GetKey());
	}
}

bool URuinLookWarmUp::GetIsProbeDrawn(const int32 Index)
{
	const UStaticMeshComponent* const Probe = M_Probes[Index];
	if (not IsValid(Probe))
	{
		return true;
	}
	bool bIsMissing = Probe->IsPSOPrecaching() || not Probe->IsRegistered();
	for (int32 Slot = 0; Slot < Probe->GetNumMaterials() && not bIsMissing; ++Slot)
	{
		const UMaterialInterface* const Material = Probe->GetMaterial(Slot);
		bIsMissing = IsValid(Material) && Material->IsCompiling();
	}
	if (bIsMissing)
	{
		M_ProbeFrames[Index] = GFrameCounter;
	}
	return GFrameCounter - M_ProbeFrames[Index] >= RuinLookConstants::DrawnFrames;
}

void URuinLookWarmUp::StartProbe(const FRuinLook& Look, const FString& Key)
{
	if (not IsValid(Look.Mesh))
	{
		return;
	}
	UClass* const ProbeClass = Look.bIsInstanced ? UInstancedStaticMeshComponent::StaticClass() : UStaticMeshComponent::StaticClass();
	UStaticMeshComponent* const Probe = NewObject<UStaticMeshComponent>(M_Holder, ProbeClass, NAME_None, RF_Transient);
	Probe->CastShadow = Look.bCastsShadow;
	Probe->OverrideMaterials = Look.Materials;
	Probe->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Probe->SetCanEverAffectNavigation(false);
	Probe->SetGenerateOverlapEvents(false);
	// Far below the map and as small as a stone, but really in the scene: only a first drawing fetches everything.
	const FVector Size = FVector(Look.bIsMirrored ? -1. : 1., 1., 1.) * RuinLookConstants::ProbeSize;
	Probe->SetWorldTransform(FTransform(FQuat::Identity, FVector(0., 0., RuinLookConstants::ProbeDepth), Size));
	// Only now: a static component may not be moved.
	Probe->Mobility = Look.Mobility;
	Probe->SetStaticMesh(Look.Mesh);
	if (UInstancedStaticMeshComponent* const Instances = Cast<UInstancedStaticMeshComponent>(Probe))
	{
		Instances->SetNumCustomDataFloats(1);
		Instances->AddInstance(FTransform::Identity);
	}
	Probe->RegisterComponent();
	M_Probes.Add(Probe);
	M_ProbeKeys.Add(Key);
	M_ProbeStarts.Add(FPlatformTime::Seconds());
	M_ProbeFrames.Add(GFrameCounter);
}

// ---------------------------------------------------------------- hit too early

bool URuinLookWarmUp::GetMayShowHoles(const TWeakObjectPtr<UWallHoleDamageComponent> Wall)
{
	const UWallHoleDamageComponent* const Holes = Wall.Get();
	if (not IsValid(M_Holder) || not IsValid(Holes) || not IsValid(Holes->GetWallMeshComponent()))
	{
		return true;
	}
	if (GetIsReadyOrAsk(GetHoleLook(*Holes)))
	{
		return true;
	}
	const double Now = FPlatformTime::Seconds();
	const double Since = M_HeldWalls.FindOrAdd(Wall, Now);
	return Now - Since > RuinLookConstants::MaxHoldSeconds;
}

bool URuinLookWarmUp::GetIsReadyOrAsk(const FRuinLook& Look)
{
	if (GetIsReady(Look) || not IsValid(Look.Mesh))
	{
		return true;
	}
	const FString Key = Look.GetKey();
	if (not M_ProbeKeys.Contains(Key))
	{
		// Its turn is now; it does not matter that it stays in the queue, the second time costs nothing.
		M_Known.Add(Key);
		StartProbe(Look, Key);
	}
	return false;
}

void URuinLookWarmUp::StepHeldWalls()
{
	TArray<TWeakObjectPtr<UWallHoleDamageComponent>> Walls;
	M_HeldWalls.GenerateKeyArray(Walls);
	for (const TWeakObjectPtr<UWallHoleDamageComponent>& Wall : Walls)
	{
		UWallHoleDamageComponent* const Holes = Wall.Get();
		ADestructableEnvActor* const House = IsValid(Holes) ? Cast<ADestructableEnvActor>(Holes->GetOwner()) : nullptr;
		const bool bIsGone = not IsValid(Holes) || (House != nullptr && not House->IsUnitAlive());
		if (not bIsGone && not GetMayShowHoles(Wall))
		{
			continue;
		}
		if (not bIsGone)
		{
			Holes->ShowHoles();
		}
		M_HeldWalls.Remove(Wall);
	}
}
