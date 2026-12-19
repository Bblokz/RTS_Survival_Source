// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RadixitePoolCrystalsComponent.h"
#include "Engine/Level.h"
#include "Misc/Crc.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostRuntimeActors.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "LandscapeProxy.h"
#include "GameFramework/Pawn.h"
#include "NavigationSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RadixitePoolCrystalsPrivate
{
	constexpr float GroundTraceUpCm = 400.f;
	constexpr float GroundTraceDownCm = 800.f;
	constexpr float GrowTickSeconds = 1.f / 30.f;
}

URadixitePoolCrystalsComponent::URadixitePoolCrystalsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ACPPResourceMaster* URadixitePoolCrystalsComponent::GetCrystalInSlot(const int32 SlotIndex) const
{
	return GetIsValidSlotIndex(SlotIndex) ? M_SlotStates[SlotIndex].Crystal.Get() : nullptr;
}

int32 URadixitePoolCrystalsComponent::GetRegrowthCount(const int32 SlotIndex) const
{
	return GetIsValidSlotIndex(SlotIndex) ? M_SlotStates[SlotIndex].RegrowthCount : 0;
}

int32 URadixitePoolCrystalsComponent::GetFirstAmount(const int32 SlotIndex) const
{
	return GetIsValidSlotIndex(SlotIndex) ? M_SlotStates[SlotIndex].FirstAmount : 0;
}

bool URadixitePoolCrystalsComponent::GetIsRegrowPending(const int32 SlotIndex) const
{
	return GetIsValidSlotIndex(SlotIndex) && M_SlotStates[SlotIndex].bIsRegrowPending;
}

FVector URadixitePoolCrystalsComponent::GetSlotWorldLocation(const int32 SlotIndex) const
{
	return GetIsValidSlotIndex(SlotIndex) ? M_SlotStates[SlotIndex].WorldLocation : FVector::ZeroVector;
}

void URadixitePoolCrystalsComponent::BeginPlay()
{
	Super::BeginPlay();
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner) || not GetIsValidCrystalClass())
	{
		return;
	}
	FRTSNetMapActorKey Key = FRTSNetWorldRules::MakeMapActorKey(*Owner);
	if (Key.LevelPackage.IsEmpty() && Owner->GetLevel())
	{
		Key.LevelPackage = UWorld::RemovePIEPrefix(Owner->GetLevel()->GetOutermost()->GetName());
	}
	M_PoolIdentity = Key.LevelPackage + TEXT(":") + Key.ActorName;
	// Next tick: a pool spawned during play has its crater collision in the scene queries only from then on, and
	// the crystals are set on the crater rim by a trace.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimerForNextTick(
			FTimerDelegate::CreateUObject(this, &URadixitePoolCrystalsComponent::BeginPlay_InitSlots));
	}
}

bool URadixitePoolCrystalsComponent::GetIsValidCrystalClass() const
{
	if (IsValid(M_CrystalClass.Get()))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_CrystalClass", "GetIsValidCrystalClass", this);
	return false;
}

int32 URadixitePoolCrystalsComponent::GetCrystalSeed(const int32 SlotIndex, const int32 Generation) const
{
	const FString Identity = FString::Printf(TEXT("%s:%d:%d"), *M_PoolIdentity, SlotIndex, Generation);
	return static_cast<int32>(FCrc::StrCrc32(*Identity));
}

void URadixitePoolCrystalsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		for (FRadixitePoolSlotState& Slot : M_SlotStates)
		{
			World->GetTimerManager().ClearTimer(Slot.RegrowTimer);
			World->GetTimerManager().ClearTimer(Slot.GrowTimer);
		}
	}
	for (const FRadixitePoolSlotState& Slot : M_SlotStates)
	{
		if (ACPPResourceMaster* Crystal = Slot.Crystal.Get())
		{
			Crystal->OnDestroyed.RemoveDynamic(this, &URadixitePoolCrystalsComponent::OnCrystalDestroyed);
			if (UResourceComponent* Resource = Crystal->GetResourceComponent())
			{
				Resource->OnAmountChanged.RemoveAll(this);
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void URadixitePoolCrystalsComponent::BeginPlay_InitSlots()
{
	if (not IsValid(GetOwner()) || GetOwner()->IsActorBeingDestroyed())
	{
		return;
	}
	InitSlotLayout(GetOwner()->GetActorTransform());
	for (int32 SlotIndex = 0; SlotIndex < M_SlotStates.Num(); ++SlotIndex)
	{
		if (not FRTSNetRole::GetIsConnectedClient(*this))
		{
			RememberBlockers(SlotIndex);
		}
		SpawnCrystal(SlotIndex, false);
	}
}

void URadixitePoolCrystalsComponent::InitSlotLayout(const FTransform& OwnerTransform)
{
	M_SlotStates.SetNum(M_CrystalSlots.Num());
	for (int32 SlotIndex = 0; SlotIndex < M_CrystalSlots.Num(); ++SlotIndex)
	{
		const FTransform& Slot = M_CrystalSlots[SlotIndex];
		FRadixitePoolSlotState& State = M_SlotStates[SlotIndex];
		const FVector SlotLocation = OwnerTransform.TransformPosition(Slot.GetLocation());
		State.WorldLocation = bM_SnapSlotsToGround ? GetGroundedSlotLocation(SlotLocation) : SlotLocation;
		// Yaw only: the crystal Blueprint tilts its own mesh; a tilted actor would tilt its harvest ring.
		State.WorldRotation = FRotator(0.f, (OwnerTransform.GetRotation() * Slot.GetRotation()).Rotator().Yaw, 0.f);
		State.FullScale = FMath::Max(0.1f, Slot.GetScale3D().X);
	}
}

void URadixitePoolCrystalsComponent::RememberBlockers(const int32 SlotIndex)
{
	TArray<AActor*> ActorsAtStart;
	GetActorsOnSlot(SlotIndex, ActorsAtStart);
	for (AActor* Actor : ActorsAtStart)
	{
		// Units move: one parked on a spot at the start must still hold a later regrowth back.
		if (not Actor->IsA<APawn>())
		{
			M_SlotStates[SlotIndex].ActorsAtStart.Add(Actor);
		}
	}
}

FVector URadixitePoolCrystalsComponent::GetGroundedSlotLocation(const FVector& SlotLocation) const
{
	using namespace RadixitePoolCrystalsPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return SlotLocation;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RadixitePoolSlotGround), true);
	for (const FRadixitePoolSlotState& Slot : M_SlotStates)
	{
		if (Slot.Crystal.IsValid())
		{
			Params.AddIgnoredActor(Slot.Crystal.Get());
		}
	}
	// Visibility: the crater mesh only blocks a few channels (Visibility among them), the landscape blocks all.
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, SlotLocation + FVector(0.f, 0.f, GroundTraceUpCm),
	                                    SlotLocation - FVector(0.f, 0.f, GroundTraceDownCm), ECC_Visibility, Params))
	{
		return Hit.ImpactPoint - FVector(0.f, 0.f, M_GroundSink);
	}
	return SlotLocation;
}

ACPPResourceMaster* URadixitePoolCrystalsComponent::SpawnCrystal(const int32 SlotIndex, const bool bIsRegrowth)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not GetIsValidSlotIndex(SlotIndex))
	{
		return nullptr;
	}
	FRadixitePoolSlotState& State = M_SlotStates[SlotIndex];
	const float StartScale = bIsRegrowth && M_Regrowth.GrowSeconds > 0.f
		                         ? State.FullScale * M_Regrowth.GrowStartScale
		                         : State.FullScale;
	// The construction script rolls the crystal's look and amount from its scale: roll it at full size.
	const FTransform FullTransform(State.WorldRotation, State.WorldLocation, FVector(State.FullScale));
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const int32 Seed = GetCrystalSeed(SlotIndex, State.RegrowthCount);
	Parameters.CustomPreSpawnInitalization = [Seed](AActor* Actor)
	{
		if (ACPPResourceMaster* const Resource = Cast<ACPPResourceMaster>(Actor))
		{
			Resource->InitPoolCrystal(Seed);
		}
	};
	ACPPResourceMaster* Crystal = World->SpawnActor<ACPPResourceMaster>(M_CrystalClass, FullTransform, Parameters);
	if (not IsValid(Crystal))
	{
		RTSFunctionLibrary::ReportError(TEXT("Radixite pool could not spawn its crystal: ") + GetNameSafe(GetOwner()));
		return nullptr;
	}
	State.Crystal = Crystal;
	State.bIsRegrowPending = false;
	State.GrowStartTime = bIsRegrowth ? World->GetTimeSeconds() : 0.f;

	UResourceComponent* Resource = Crystal->GetResourceComponent();
	if (IsValid(Resource))
	{
		if (not bIsRegrowth)
		{
			State.FirstAmount = Resource->GetOriginalTotalAmount();
		}
		else if (State.FirstAmount > 0)
		{
			// The Blueprint rolls a new amount on every spawn; a spot regrows a fixed share of its first crystal.
			Resource->SetExactAmount(FMath::Max(1, FMath::RoundToInt(State.FirstAmount * M_Regrowth.RegrowAmountShare)));
		}
	}
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		BindCrystal(SlotIndex, *Crystal);
	}

	if (bIsRegrowth && M_Regrowth.GrowSeconds > 0.f)
	{
		Crystal->SetActorScale3D(FVector(StartScale));
		FTimerDelegate GrowDelegate;
		GrowDelegate.BindUObject(this, &URadixitePoolCrystalsComponent::TickGrow, SlotIndex);
		World->GetTimerManager().SetTimer(State.GrowTimer, GrowDelegate, RadixitePoolCrystalsPrivate::GrowTickSeconds,
		                                  true);
	}
	return Crystal;
}

void URadixitePoolCrystalsComponent::BindCrystal(const int32 SlotIndex, ACPPResourceMaster& Crystal)
{
	Crystal.OnDestroyed.AddUniqueDynamic(this, &URadixitePoolCrystalsComponent::OnCrystalDestroyed);
	if (UResourceComponent* Resource = Crystal.GetResourceComponent())
	{
		Resource->OnAmountChanged.AddUObject(this, &URadixitePoolCrystalsComponent::OnCrystalAmountChanged, SlotIndex);
	}
}

void URadixitePoolCrystalsComponent::OnCrystalAmountChanged(const int32 SlotIndex)
{
	const ACPPResourceMaster* Crystal = GetCrystalInSlot(SlotIndex);
	const UResourceComponent* Resource = IsValid(Crystal) ? Crystal->GetResourceComponent() : nullptr;
	if (not IsValid(Resource))
	{
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds)
	{
		NoteSlot(SlotIndex, Resource->GetTotalAmount());
	}
	if (not Resource->StillContainsResources())
	{
		ScheduleRegrow(SlotIndex);
	}
}

void URadixitePoolCrystalsComponent::OnCrystalDestroyed(AActor* DestroyedActor)
{
	const int32 SlotIndex = GetSlotIndexOfCrystal(DestroyedActor);
	if (SlotIndex != INDEX_NONE)
	{
		if (FRTSPlayerStates::NetworkWorlds)
		{
			NoteSlot(SlotIndex, FRTSNetPoolSlot::Destroyed);
		}
		ScheduleRegrow(SlotIndex);
	}
}

void URadixitePoolCrystalsComponent::ScheduleRegrow(const int32 SlotIndex)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not GetIsValidSlotIndex(SlotIndex) || not M_Regrowth.bRegrow)
	{
		return;
	}
	FRadixitePoolSlotState& State = M_SlotStates[SlotIndex];
	if (State.bIsRegrowPending)
	{
		return;
	}
	if (M_Regrowth.MaxRegrowthsPerSlot > 0 && State.RegrowthCount >= M_Regrowth.MaxRegrowthsPerSlot)
	{
		return;
	}
	State.bIsRegrowPending = true;
	FTimerDelegate RegrowDelegate;
	RegrowDelegate.BindUObject(this, &URadixitePoolCrystalsComponent::TryRegrow, SlotIndex);
	World->GetTimerManager().SetTimer(State.RegrowTimer, RegrowDelegate, M_Regrowth.RegrowDelaySeconds, false);
}

void URadixitePoolCrystalsComponent::TryRegrow(const int32 SlotIndex)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not GetIsValidSlotIndex(SlotIndex))
	{
		return;
	}
	FRadixitePoolSlotState& State = M_SlotStates[SlotIndex];
	if (GetIsSlotBlocked(SlotIndex))
	{
		FTimerDelegate RetryDelegate;
		RetryDelegate.BindUObject(this, &URadixitePoolCrystalsComponent::TryRegrow, SlotIndex);
		World->GetTimerManager().SetTimer(State.RegrowTimer, RetryDelegate, M_Regrowth.BlockedRetrySeconds, false);
		return;
	}
	RemoveCrystal(SlotIndex);
	++State.RegrowthCount;
	PlayRegrowFx(State.WorldLocation);
	if (SpawnCrystal(SlotIndex, true))
	{
		OnCrystalAmountChanged(SlotIndex);
	}
	else
	{
		if (FRTSPlayerStates::NetworkWorlds)
		{
			NoteSlot(SlotIndex, FRTSNetPoolSlot::Destroyed);
		}
	}
}

void URadixitePoolCrystalsComponent::RemoveCrystal(const int32 SlotIndex)
{
	FRadixitePoolSlotState& State = M_SlotStates[SlotIndex];
	GetWorld()->GetTimerManager().ClearTimer(State.GrowTimer);
	// The emptied crystal may still stand as a stump: the new crystal takes its place.
	if (ACPPResourceMaster* OldCrystal = State.Crystal.Get())
	{
		OldCrystal->OnDestroyed.RemoveDynamic(this, &URadixitePoolCrystalsComponent::OnCrystalDestroyed);
		if (UResourceComponent* OldResource = OldCrystal->GetResourceComponent())
		{
			OldResource->OnAmountChanged.RemoveAll(this);
		}
		OldCrystal->Destroy();
	}
	State.Crystal = nullptr;
}

void URadixitePoolCrystalsComponent::NoteSlot(const int32 SlotIndex, const int32 Amount) const
{
	FRTSNetHostRuntimeActors* const Watch = FRTSNetHostRuntimeActors::Find(GetWorld());
	if (not Watch || not IsValid(GetOwner()) || not GetIsValidSlotIndex(SlotIndex))
	{
		return;
	}
	const FRadixitePoolSlotState& State = M_SlotStates[SlotIndex];
	FRTSNetPoolSlot Slot;
	Slot.Index = SlotIndex;
	Slot.Generation = State.RegrowthCount;
	Slot.Amount = Amount;
	Watch->GetPools().Note(FRTSNetWorldRules::MakeMapActorKey(*GetOwner()), Slot, State.GrowStartTime);
}

void URadixitePoolCrystalsComponent::ApplyHostSlot(const FRTSNetPoolSlot& Slot, const double HostSeconds)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not GetIsValidSlotIndex(Slot.Index))
	{
		return;
	}
	FRadixitePoolSlotState& State = M_SlotStates[Slot.Index];
	if (Slot.Generation < State.RegrowthCount || (M_Regrowth.MaxRegrowthsPerSlot > 0
		&& Slot.Generation > M_Regrowth.MaxRegrowthsPerSlot))
	{
		return;
	}
	if (Slot.Amount == FRTSNetPoolSlot::Destroyed)
	{
		RemoveCrystal(Slot.Index);
		State.RegrowthCount = Slot.Generation;
		return;
	}
	if (Slot.Generation != State.RegrowthCount || not State.Crystal.IsValid())
	{
		RemoveCrystal(Slot.Index);
		State.RegrowthCount = Slot.Generation;
		constexpr double SecondsPerMillisecond = 0.001;
		const double Age = FMath::Max(0.0, HostSeconds - Slot.StartMs * SecondsPerMillisecond);
		if (Age < M_Regrowth.GrowSeconds && Slot.Generation > 0)
		{
			PlayRegrowFx(State.WorldLocation);
		}
		SpawnCrystal(Slot.Index, Slot.Generation > 0);
		if (Slot.Generation > 0 && M_Regrowth.GrowSeconds > 0.f)
		{
			State.GrowStartTime = static_cast<float>(GetWorld()->GetTimeSeconds() - Age);
			TickGrow(Slot.Index);
		}
	}
	if (ACPPResourceMaster* const Crystal = State.Crystal.Get())
	{
		Crystal->ApplyPoolAmount(Slot.Amount);
	}
}

void URadixitePoolCrystalsComponent::GetActorsOnSlot(const int32 SlotIndex, TArray<AActor*>& OutActors) const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || M_Regrowth.BlockingRadius <= 0.f || not GetIsValidSlotIndex(SlotIndex))
	{
		return;
	}
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RadixitePoolSlotBlocked), false);
	Params.AddIgnoredActor(GetOwner());
	World->OverlapMultiByObjectType(Overlaps, M_SlotStates[SlotIndex].WorldLocation, FQuat::Identity,
	                                FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
	                                FCollisionShape::MakeSphere(M_Regrowth.BlockingRadius), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		// Crystals (an emptied stump included) and the ground never block a regrowth.
		if (not IsValid(Actor) || Actor->IsActorBeingDestroyed() || Actor->IsA<ACPPResourceMaster>()
			|| Actor->IsA<ALandscapeProxy>())
		{
			continue;
		}
		OutActors.AddUnique(Actor);
	}
}

bool URadixitePoolCrystalsComponent::GetIsSlotBlocked(const int32 SlotIndex) const
{
	TArray<AActor*> ActorsOnSlot;
	GetActorsOnSlot(SlotIndex, ActorsOnSlot);
	const FRadixitePoolSlotState& State = M_SlotStates[SlotIndex];
	for (const AActor* Actor : ActorsOnSlot)
	{
		// Map props that stood there when the pool began play do not block; anything that came since (units,
		// wrecks, buildings, field defences) does.
		if (not State.ActorsAtStart.Contains(Actor))
		{
			return true;
		}
	}
	return false;
}

void URadixitePoolCrystalsComponent::TickGrow(const int32 SlotIndex)
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not GetIsValidSlotIndex(SlotIndex))
	{
		return;
	}
	FRadixitePoolSlotState& State = M_SlotStates[SlotIndex];
	ACPPResourceMaster* Crystal = State.Crystal.Get();
	const float Alpha = M_Regrowth.GrowSeconds > 0.f
		                    ? FMath::Clamp((World->GetTimeSeconds() - State.GrowStartTime) / M_Regrowth.GrowSeconds,
		                                   0.f, 1.f)
		                    : 1.f;
	if (not IsValid(Crystal) || Crystal->IsActorBeingDestroyed())
	{
		World->GetTimerManager().ClearTimer(State.GrowTimer);
		return;
	}
	const float StartScale = State.FullScale * M_Regrowth.GrowStartScale;
	const float Eased = FMath::InterpEaseOut(0.f, 1.f, Alpha, 2.f);
	Crystal->SetActorScale3D(FVector(FMath::Lerp(StartScale, State.FullScale, Eased)));
	if (Alpha >= 1.f)
	{
		World->GetTimerManager().ClearTimer(State.GrowTimer);
		if (UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			NavigationSystem->UpdateActorAndComponentsInNavOctree(*Crystal);
		}
	}
}

void URadixitePoolCrystalsComponent::PlayRegrowFx(const FVector& Location) const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	if (IsValid(M_Regrowth.RegrowFx))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, M_Regrowth.RegrowFx, Location);
	}
	if (IsValid(M_Regrowth.RegrowSound))
	{
		UGameplayStatics::PlaySoundAtLocation(World, M_Regrowth.RegrowSound, Location);
	}
}

bool URadixitePoolCrystalsComponent::GetIsValidSlotIndex(const int32 SlotIndex) const
{
	return M_SlotStates.IsValidIndex(SlotIndex);
}

int32 URadixitePoolCrystalsComponent::GetSlotIndexOfCrystal(const AActor* Crystal) const
{
	if (Crystal == nullptr)
	{
		return INDEX_NONE;
	}
	for (int32 SlotIndex = 0; SlotIndex < M_SlotStates.Num(); ++SlotIndex)
	{
		if (M_SlotStates[SlotIndex].Crystal.Get(true) == Crystal)
		{
			return SlotIndex;
		}
	}
	return INDEX_NONE;
}
