// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ResourceDepletionComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "RTS_Survival/Collapse/CollapseFXParameters.h"
#include "RTS_Survival/Collapse/FRTS_Collapse/FRTS_Collapse.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallDamageShared.h"
#include "RTS_Survival/Resources/Resource.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelDebris.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace ResourceDepletionPrivate
{
	// Thresholds stay inside (0, 1): a chunk never breaks before the first harvest nor survives the last above the stump.
	constexpr float MinThreshold = 0.002f;
	constexpr float MaxThreshold = 0.998f;
	// The stump never breaks from harvesting; it only goes with the collapse.
	constexpr float StumpThreshold = 2.f;
	constexpr float MinChunkWeight = 1.f;
}

UResourceDepletionComponent::UResourceDepletionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UResourceDepletionComponent::BeginPlay()
{
	Super::BeginPlay();
	const ACPPResourceMaster* const ResourceOwner = Cast<ACPPResourceMaster>(GetOwner());
	M_Resource = IsValid(ResourceOwner) ? ResourceOwner->GetResourceComponent() : nullptr;
	if (not M_Resource.IsValid())
	{
		RTSFunctionLibrary::ReportError("ResourceDepletionComponent needs an ACPPResourceMaster owner with a resource"
			"\n component: " + GetNameSafe(GetOwner()));
		return;
	}
	M_AmountChangedHandle = M_Resource->OnAmountChanged.AddUObject(this, &UResourceDepletionComponent::OnAmountChanged);
	// The owner's Blueprint BeginPlay may still set meshes or the amount; gather the chunks once it has run.
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		EnsureInitialised();
	}));
}

void UResourceDepletionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (M_Resource.IsValid())
	{
		M_Resource->OnAmountChanged.Remove(M_AmountChangedHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void UResourceDepletionComponent::RefreshDepletion()
{
	OnAmountChanged();
}

bool UResourceDepletionComponent::EnsureInitialised()
{
	if (bM_IsInitialised)
	{
		return not M_Chunks.IsEmpty();
	}
	if (not GetIsValidResource())
	{
		return false;
	}
	bM_IsInitialised = true;
	M_LoadedDebrisSystem = LoadObject<UNiagaraSystem>(nullptr, AddOnArmorPanelDebris::SystemPath);
	GatherChunkMeshes();
	BuildThresholds();
	// A resource that starts part harvested shows it at once, without debris.
	ApplyHarvestedShare(1.f - M_Resource->GetFractionLeft(), false);
	return not M_Chunks.IsEmpty();
}

void UResourceDepletionComponent::GatherChunkMeshes()
{
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(GetOwner());
	for (UStaticMeshComponent* const EachComponent : MeshComponents)
	{
		UStaticMesh* const Mesh = IsValid(EachComponent) ? EachComponent->GetStaticMesh() : nullptr;
		UWallChunkLayout* const Layout = IsValid(Mesh) ? Mesh->GetAssetUserData<UWallChunkLayout>() : nullptr;
		if (not IsValid(Layout) || Layout->GetChunks().IsEmpty() || not EachComponent->IsVisible())
		{
			continue;
		}
		const int32 StateIndex = M_MeshStates.AddDefaulted();
		M_MeshStates[StateIndex].Component = EachComponent;
		M_MeshStates[StateIndex].Layout = Layout;
		const int32 ChunkCount = FMath::Min(Layout->GetChunks().Num(), WallChunkMask::MaxChunksPerMesh);
		for (int32 ChunkIndex = 0; ChunkIndex < ChunkCount; ++ChunkIndex)
		{
			FDepletionChunk& Chunk = M_Chunks.AddDefaulted_GetRef();
			Chunk.MeshState = StateIndex;
			Chunk.ChunkIndex = ChunkIndex;
			// The chunk's surface area scales with the mesh; it stands in for the chunk's share of the material.
			const float MeshScale = static_cast<float>(EachComponent->GetComponentScale().GetAbsMax());
			Chunk.Weight = FMath::Max(ResourceDepletionPrivate::MinChunkWeight,
			                          Layout->GetChunks()[ChunkIndex].Area * MeshScale * MeshScale);
		}
	}
}

void UResourceDepletionComponent::BuildThresholds()
{
	using namespace ResourceDepletionPrivate;
	if (M_Chunks.IsEmpty())
	{
		return;
	}
	// Stable per actor: the same field breaks the same way every time it is seen.
	FRandomStream Stream(GetTypeHash(GetOwner()->GetActorLocation().GridSnap(10.0)));
	TArray<float> Heights;
	float MinHeight = TNumericLimits<float>::Max();
	float MaxHeight = TNumericLimits<float>::Lowest();
	for (const FDepletionChunk& Chunk : M_Chunks)
	{
		const float Height = static_cast<float>(GetChunkWorldCentre(Chunk).Z);
		Heights.Add(Height);
		MinHeight = FMath::Min(MinHeight, Height);
		MaxHeight = FMath::Max(MaxHeight, Height);
	}
	const float HeightJitter = (MaxHeight - MinHeight) * Settings.OrderHeightJitter;
	TArray<int32> Order;
	TArray<float> OrderHeights;
	for (int32 Index = 0; Index < M_Chunks.Num(); ++Index)
	{
		Order.Add(Index);
		OrderHeights.Add(Heights[Index] + Stream.FRandRange(-HeightJitter, HeightJitter));
	}
	// Lowest first, to cut off the stump by weight.
	Order.Sort([&OrderHeights](const int32 A, const int32 B) { return OrderHeights[A] < OrderHeights[B]; });
	float TotalWeight = 0.f;
	for (const FDepletionChunk& Chunk : M_Chunks)
	{
		TotalWeight += Chunk.Weight;
	}
	float StumpWeight = 0.f;
	int32 FirstBreakable = 0;
	// At least one chunk above the stump, so something always breaks.
	while (FirstBreakable < Order.Num() - 1
		&& StumpWeight + M_Chunks[Order[FirstBreakable]].Weight <= TotalWeight * Settings.StumpShare)
	{
		FDepletionChunk& Stump = M_Chunks[Order[FirstBreakable]];
		Stump.bIsStump = true;
		Stump.Threshold = StumpThreshold;
		StumpWeight += Stump.Weight;
		++FirstBreakable;
	}
	// Top down over the breakable chunks: cumulative weight share from the top, jittered by the chunk's own share.
	const float BreakableWeight = FMath::Max(TotalWeight - StumpWeight, MinChunkWeight);
	float WeightAbove = 0.f;
	for (int32 OrderIndex = Order.Num() - 1; OrderIndex >= FirstBreakable; --OrderIndex)
	{
		FDepletionChunk& Chunk = M_Chunks[Order[OrderIndex]];
		const float Share = Chunk.Weight / BreakableWeight;
		const float Middle = (WeightAbove + Chunk.Weight * 0.5f) / BreakableWeight;
		Chunk.Threshold = FMath::Clamp(Middle + Stream.FRandRange(-0.5f, 0.5f) * Share * Settings.ThresholdJitter,
		                               MinThreshold, MaxThreshold);
		WeightAbove += Chunk.Weight;
	}
}

void UResourceDepletionComponent::OnAmountChanged()
{
	if (bM_HasCollapsedStump || not EnsureInitialised() || not GetIsValidResource())
	{
		return;
	}
	ApplyHarvestedShare(1.f - M_Resource->GetFractionLeft(), true);
}

bool UResourceDepletionComponent::TryHandleEmptyInsteadOfBlueprint()
{
	if (not Settings.bHandleEmptyInsteadOfBlueprint || not EnsureInitialised())
	{
		return false;
	}
	if (bM_HasCollapsedStump)
	{
		// Emptied before (an empty resource may be harvested again): the stump is gone, nothing to repeat.
		return true;
	}
	CollapseStanding(FCollapseDuration());
	FRTS_Collapse::PlayCollapseEffects(Settings.EmptyCollapseFX, GetWorld(), GetOwner()->GetActorLocation());
	if (Settings.bDestroyOwnerWhenEmpty)
	{
		GetOwner()->SetLifeSpan(Settings.DestroyDelayAfterCollapse);
	}
	return true;
}

void UResourceDepletionComponent::CollapseStandingChunkMeshes()
{
	if (bM_HasCollapsedStump || not EnsureInitialised())
	{
		return;
	}
	CollapseStanding(FCollapseDuration());
}

bool UResourceDepletionComponent::GetIsChunkMesh(const UStaticMeshComponent* Component)
{
	if (not IsValid(Component) || not EnsureInitialised())
	{
		return false;
	}
	return M_MeshStates.ContainsByPredicate([Component](const FChunkMeshState& State)
	{
		return State.Component.Get() == Component;
	});
}

void UResourceDepletionComponent::CollapseStanding(const FCollapseDuration& CollapseDuration)
{
	// CollapseChunkMeshesUnder only flips flags on the states; the array itself does not change while iterating.
	for (int32 StateIndex = 0; StateIndex < M_MeshStates.Num(); ++StateIndex)
	{
		UStaticMeshComponent* const Component = M_MeshStates[StateIndex].Component.Get();
		if (IsValid(Component) && not M_MeshStates[StateIndex].bCollapsed)
		{
			CollapseChunkMeshesUnder(Component, CollapseDuration, nullptr);
		}
	}
}

bool UResourceDepletionComponent::GetHasChunkMeshUnder(const UMeshComponent* MeshToCollapse) const
{
	return M_MeshStates.ContainsByPredicate([MeshToCollapse](const FChunkMeshState& State)
	{
		const UStaticMeshComponent* const Component = State.Component.Get();
		return IsValid(Component) && (Component == MeshToCollapse || Component->IsAttachedTo(MeshToCollapse));
	});
}

void UResourceDepletionComponent::ApplyHarvestedShare(const float HarvestedShare, const bool bThrowDebris)
{
	TArray<int32> Broken;
	bool bChanged = false;
	for (int32 Index = 0; Index < M_Chunks.Num(); ++Index)
	{
		FDepletionChunk& Chunk = M_Chunks[Index];
		if (not M_MeshStates.IsValidIndex(Chunk.MeshState) || M_MeshStates[Chunk.MeshState].bCollapsed)
		{
			continue;
		}
		const bool bShouldHide = HarvestedShare >= Chunk.Threshold;
		if (bShouldHide == Chunk.bIsHidden)
		{
			continue;
		}
		// Regrowth (an amount that rises again) brings back the chunks whose threshold is above the share again.
		SetChunkHidden(Chunk, bShouldHide);
		bChanged = true;
		if (bShouldHide)
		{
			Broken.Add(Index);
		}
	}
	if (not bChanged)
	{
		return;
	}
	for (FChunkMeshState& State : M_MeshStates)
	{
		if (not State.bCollapsed)
		{
			SwapToDamagedMaterials(State);
			WriteMask(State);
		}
	}
	if (not bThrowDebris || Broken.IsEmpty())
	{
		return;
	}
	ThrowChunks(Broken, Settings.BreakDebrisSpeedScale);
	FVector Highest = GetChunkWorldCentre(M_Chunks[Broken[0]]);
	for (const int32 Index : Broken)
	{
		const FVector Centre = GetChunkWorldCentre(M_Chunks[Index]);
		Highest = Centre.Z > Highest.Z ? Centre : Highest;
	}
	PlayBreakEffects(Highest);
}

bool UResourceDepletionComponent::TryCollapseMesh(UMeshComponent* MeshToCollapse,
                                                  const FCollapseDuration& CollapseDuration,
                                                  const FCollapseFX& CollapseFX)
{
	if (not IsValid(MeshToCollapse) || not EnsureInitialised() || not GetHasChunkMeshUnder(MeshToCollapse))
	{
		return false;
	}
	// A Blueprint collapsing part of the resource mid-harvest (a tower side at 90%) keeps it standing: its chunks
	// already break top down with the harvest, and throwing the whole part at once would make the resource jump.
	if (not CollapseDuration.bDestroyOwningActorAfterCollapse && M_Resource->GetTotalAmount() > 0)
	{
		return true;
	}
	CollapseChunkMeshesUnder(MeshToCollapse, CollapseDuration, &CollapseFX);
	return true;
}

void UResourceDepletionComponent::CollapseChunkMeshesUnder(const UMeshComponent* MeshToCollapse,
                                                           const FCollapseDuration& CollapseDuration,
                                                           const FCollapseFX* BlueprintCollapseFX)
{
	// The mesh itself and every chunk mesh attached under it (resource attachments) go together.
	TArray<int32> StatesUnder;
	TArray<int32> CollapsingStates;
	for (int32 StateIndex = 0; StateIndex < M_MeshStates.Num(); ++StateIndex)
	{
		const UStaticMeshComponent* const Component = M_MeshStates[StateIndex].Component.Get();
		if (not IsValid(Component) || (Component != MeshToCollapse && not Component->IsAttachedTo(MeshToCollapse)))
		{
			continue;
		}
		StatesUnder.Add(StateIndex);
		if (not M_MeshStates[StateIndex].bCollapsed)
		{
			CollapsingStates.Add(StateIndex);
		}
	}
	TArray<int32> Standing;
	for (int32 Index = 0; Index < M_Chunks.Num(); ++Index)
	{
		if (CollapsingStates.Contains(M_Chunks[Index].MeshState) && not M_Chunks[Index].bIsHidden)
		{
			Standing.Add(Index);
		}
	}
	ThrowChunks(Standing, Settings.CollapseDebrisSpeedScale);
	for (const int32 StateIndex : CollapsingStates)
	{
		FChunkMeshState& State = M_MeshStates[StateIndex];
		State.bCollapsed = true;
		UStaticMeshComponent* const Component = State.Component.Get();
		Component->SetVisibility(false);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	PlayBlueprintCollapseFXOnce(StatesUnder, BlueprintCollapseFX, MeshToCollapse->GetComponentLocation());
	bM_HasCollapsedStump = not M_MeshStates.ContainsByPredicate([](const FChunkMeshState& State)
	{
		return not State.bCollapsed;
	});
	// Not again: a Blueprint whose empty event runs on every cut below 1% would keep pushing the destroy back.
	if (CollapseDuration.bDestroyOwningActorAfterCollapse && GetOwner()->GetLifeSpan() <= 0.f)
	{
		GetOwner()->SetLifeSpan(Settings.DestroyDelayAfterCollapse);
	}
}

void UResourceDepletionComponent::PlayBlueprintCollapseFXOnce(TConstArrayView<int32> StatesUnder,
                                                              const FCollapseFX* BlueprintCollapseFX,
                                                              const FVector& Location)
{
	if (BlueprintCollapseFX == nullptr)
	{
		return;
	}
	bool bAnyNotPlayed = false;
	for (const int32 StateIndex : StatesUnder)
	{
		bAnyNotPlayed |= not M_MeshStates[StateIndex].bPlayedCollapseFX;
		M_MeshStates[StateIndex].bPlayedCollapseFX = true;
	}
	if (bAnyNotPlayed)
	{
		FRTS_Collapse::PlayCollapseEffects(*BlueprintCollapseFX, GetWorld(), Location);
	}
}

void UResourceDepletionComponent::SetChunkHidden(FDepletionChunk& Chunk, const bool bHidden)
{
	FChunkMeshState& State = M_MeshStates[Chunk.MeshState];
	const int32 Word = Chunk.ChunkIndex / WallChunkMask::ChunksPerMaskFloat;
	const uint32 Bit = 1u << (Chunk.ChunkIndex % WallChunkMask::ChunksPerMaskFloat);
	State.HiddenWords[Word] = bHidden ? State.HiddenWords[Word] | Bit : State.HiddenWords[Word] & ~Bit;
	Chunk.bIsHidden = bHidden;
}

void UResourceDepletionComponent::WriteMask(const FChunkMeshState& State) const
{
	UStaticMeshComponent* const Component = State.Component.Get();
	if (not IsValid(Component))
	{
		return;
	}
	for (int32 Word = 0; Word < WallChunkMask::MaxMaskFloats; ++Word)
	{
		Component->SetCustomPrimitiveDataFloat(WallChunkMask::FirstMaskPrimitiveDataIndex + Word,
		                                       static_cast<float>(State.HiddenWords[Word]));
	}
}

void UResourceDepletionComponent::SwapToDamagedMaterials(FChunkMeshState& State) const
{
	// Intact resources keep their opaque materials; masked ones lose early-Z, so swap on the first break only.
	UStaticMeshComponent* const Component = State.Component.Get();
	const UWallChunkLayout* const Layout = State.Layout.Get();
	if (State.bShowsDamaged || not IsValid(Component) || not IsValid(Layout))
	{
		return;
	}
	bool bAnyHidden = false;
	for (const uint32 Word : State.HiddenWords)
	{
		bAnyHidden = bAnyHidden || Word != 0;
	}
	if (not bAnyHidden)
	{
		return;
	}
	State.bShowsDamaged = true;
	const TArray<TObjectPtr<UMaterialInterface>>& Damaged = Layout->GetDamagedSlotMaterials();
	for (int32 SlotIndex = 0; SlotIndex < Damaged.Num(); ++SlotIndex)
	{
		if (IsValid(Damaged[SlotIndex]))
		{
			State.IntactMaterials.SetNum(FMath::Max(State.IntactMaterials.Num(), SlotIndex + 1));
			State.IntactMaterials[SlotIndex] = Component->GetMaterial(SlotIndex);
			Component->SetMaterial(SlotIndex, Damaged[SlotIndex]);
		}
	}
}

void UResourceDepletionComponent::ThrowChunks(const TConstArrayView<int32> ChunkIndices, const float SpeedScale) const
{
	if (ChunkIndices.IsEmpty() || not IsValid(M_LoadedDebrisSystem))
	{
		return;
	}
	// One small burst per chunk: each flies out from the resource's middle, away from where it sat.
	const FVector Middle = GetOwner()->GetComponentsBoundingBox().GetCenter();
	for (const int32 Index : ChunkIndices)
	{
		const FDepletionChunk& Chunk = M_Chunks[Index];
		const FChunkMeshState& State = M_MeshStates[Chunk.MeshState];
		const UStaticMeshComponent* const Component = State.Component.Get();
		const UWallChunkLayout* const Layout = State.Layout.Get();
		if (not IsValid(Component) || not IsValid(Layout) || not Layout->GetChunks().IsValidIndex(Chunk.ChunkIndex))
		{
			continue;
		}
		const FWallChunk& LayoutChunk = Layout->GetChunks()[Chunk.ChunkIndex];
		FWallDebrisPiece Piece;
		Piece.WorldCentre = GetChunkWorldCentre(Chunk);
		Piece.Scale = static_cast<float>(Component->GetComponentScale().GetAbsMax()) * LayoutChunk.DebrisScale;
		Piece.MeshIndex = LayoutChunk.DebrisPiece;
		FVector Outward = Piece.WorldCentre - Middle;
		Outward.Z = 0.0;
		Outward = Outward.GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
		WallDamageShared::ThrowDebrisPieces(*GetOwner(), M_LoadedDebrisSystem, Layout->GetDebrisPieces(),
		                                    MakeArrayView(&Piece, 1), Component->GetComponentQuat(), Piece.WorldCentre,
		                                    FVector::ZeroVector, SpeedScale, Outward);
	}
}

void UResourceDepletionComponent::PlayBreakEffects(const FVector& WorldLocation) const
{
	if (IsValid(Settings.BreakSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, Settings.BreakSound, WorldLocation);
	}
	if (IsValid(Settings.BreakSystem))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), Settings.BreakSystem, WorldLocation);
	}
}

FVector UResourceDepletionComponent::GetChunkWorldCentre(const FDepletionChunk& Chunk) const
{
	const FChunkMeshState& State = M_MeshStates[Chunk.MeshState];
	const UStaticMeshComponent* const Component = State.Component.Get();
	const UWallChunkLayout* const Layout = State.Layout.Get();
	if (not IsValid(Component) || not IsValid(Layout) || not Layout->GetChunks().IsValidIndex(Chunk.ChunkIndex))
	{
		return GetOwner()->GetActorLocation();
	}
	return Component->GetComponentTransform().TransformPosition(Layout->GetChunks()[Chunk.ChunkIndex].MeshSpaceCentre);
}

int32 UResourceDepletionComponent::GetStumpChunkCount() const
{
	return M_Chunks.FilterByPredicate([](const FDepletionChunk& Chunk) { return Chunk.bIsStump; }).Num();
}

int32 UResourceDepletionComponent::GetHiddenChunkCount() const
{
	return M_Chunks.FilterByPredicate([](const FDepletionChunk& Chunk) { return Chunk.bIsHidden; }).Num();
}

int32 UResourceDepletionComponent::GetCollapsedMeshCount() const
{
	return M_MeshStates.FilterByPredicate([](const FChunkMeshState& State) { return State.bCollapsed; }).Num();
}

float UResourceDepletionComponent::GetBrokenWeightShare() const
{
	float Breakable = 0.f;
	float Broken = 0.f;
	for (const FDepletionChunk& Chunk : M_Chunks)
	{
		if (Chunk.bIsStump)
		{
			continue;
		}
		Breakable += Chunk.Weight;
		Broken += Chunk.bIsHidden ? Chunk.Weight : 0.f;
	}
	return Breakable > 0.f ? Broken / Breakable : 0.f;
}

bool UResourceDepletionComponent::GetIsValidResource() const
{
	if (M_Resource.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("ResourceDepletionComponent has no resource component on " + GetNameSafe(GetOwner()));
	return false;
}
