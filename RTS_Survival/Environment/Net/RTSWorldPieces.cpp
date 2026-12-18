// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSWorldCodecs.h"
#include "RTS_Survival/Environment/Splines/ProceduralDestructibleSpline/ProceduralDestructibleSplineSpawner.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallChunkDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/ApartmentDestruction/ApartmentDestructibleActor.h"
#include "RTS_Survival/Environment/Splines/DestructibleSpline/DestructibleSplineActor.h"
#include "RTS_Survival/Environment/BellTower/BellTower.h"
#include "RTS_Survival/Environment/DestructableEnvActor/InstancedDestructables/InstancedDestrucablesEnvActor.h"
#include "RTS_Survival/Environment/FrozenLake/FrozenLakeIceSubsystem.h"

namespace RTSWorldPieces
{
	constexpr double PushStep = 16.;
	constexpr double IceStep = 25.;
	constexpr double RadiusStep = 5.;
	constexpr int32 IceBytes = 5;

	bool ReadIndex(const RTSWorldEvent::FBytes Bytes, int32& Offset, int32& Index, const bool bDelta)
	{
		constexpr int32 PayloadBits = 7;
		constexpr uint8 Continue = 128;
		if (bDelta && (Offset != 0 || Bytes.Num() != int32(sizeof(uint32))))
		{
			return false;
		}
		uint64 Value = bDelta ? 0 : Index;
		int32 Shift = 0;
		while (Bytes.IsValidIndex(Offset) && Shift < 32)
		{
			const uint8 Byte = Bytes[Offset++];
			Value += uint64(bDelta ? Byte : Byte & (Continue - 1)) << Shift;
			Shift += bDelta ? 8 : PayloadBits;
			if (Value > MAX_int32)
			{
				return false;
			}
			if (bDelta ? Offset == Bytes.Num() : (Byte & Continue) == 0)
			{
				Index = int32(Value);
				return true;
			}
		}
		return false;
	}

	void AppendDisc(TArray<uint8>& State, const FFrozenLakeIceDisc& Hole)
	{
		RTSWorldEvent::Write16(State, RTSWorldEvent::Signed(Hole.Centre.X / IceStep));
		RTSWorldEvent::Write16(State, RTSWorldEvent::Signed(Hole.Centre.Y / IceStep));
		State.Add(uint8(FMath::Clamp(FMath::RoundToInt32(Hole.Radius / RadiusStep), 1, 255)));
	}

	FFrozenLakeIceDisc ReadDisc(const RTSWorldEvent::FBytes Bytes)
	{
		constexpr int32 Offset = 0;
		FFrozenLakeIceDisc Disc;
		Disc.Centre = FVector2D(int16(RTSWorldEvent::Read16(Bytes, Offset)),
		                        int16(RTSWorldEvent::Read16(Bytes, Offset + 2))) * IceStep;
		Disc.Radius = Bytes[Offset + 4] * RadiusStep;
		return Disc;
	}

	void AppendIndex(TArray<uint8>& Bytes, uint32 Distance)
	{
		while (Distance >= 128)
		{
			Bytes.Add(uint8(Distance) | 128);
			Distance >>= 7;
		}
		Bytes.Add(uint8(Distance));
	}
}

void UWallChunkDamageComponent::NetNoteChunks(const TArray<int32>& NewlyHidden)
{
	using namespace RTSWorldEvent;
	const auto State = Mask(100, [this](const int32 Index)
	{
		return M_Chunks.IsValidIndex(Index) && GetIsChunkHidden(Index);
	});
	TArray<uint8> Delta;
	if (NewlyHidden.IsEmpty())
	{
		Publish(*GetOwner(), EFacet::ChunkMask, M_NetBreakVersion, State);
		return;
	}
	for (int32 First = 0; First < NewlyHidden.Num(); First += MaxChunkDelta)
	{
		const int32 End = FMath::Min(First + MaxChunkDelta, NewlyHidden.Num());
		Delta.Reset();
		Delta.Add(uint8(End - First));
		for (int32 Current = First; Current < End; ++Current)
		{
			Delta.Add(uint8(NewlyHidden[Current]));
		}
		if (End == NewlyHidden.Num())
		{
			Publish(*GetOwner(), EFacet::ChunkMask, M_NetBreakVersion, State, Delta);
			return;
		}
		// A snapshot for this version must exclude the pieces in later events of the same hit.
		TArray<uint8> Partial = State;
		for (int32 Current = End; Current < NewlyHidden.Num(); ++Current)
		{
			const int32 Index = NewlyHidden[Current];
			if (Index >= 0 && Partial.IsValidIndex(Index / 8))
			{
				Partial[Index / 8] &= ~(1 << (Index % 8));
			}
		}
		Publish(*GetOwner(), EFacet::ChunkMask, M_NetBreakVersion, Partial, Delta);
	}
}

void UWallChunkDamageComponent::NetCopy_ApplyBreak(const TConstArrayView<uint8> Bytes, const bool bDelta,
                                                const bool bEffects)
{
	if (Bytes.IsEmpty() || not EnsureLayoutIsCurrent() || not GetIsValidChunkMesh())
	{
		return;
	}
	TArray<int32> Added;
	if (not bDelta)
	{
		M_HiddenOrder.Reset();
		for (int32 Index = 0; Index < M_Chunks.Num(); ++Index)
		{
			SetChunkVisible(Index);
			if (RTSWorldEvent::Test(Bytes, Index))
			{
				SetChunkHidden(Index);
			}
		}
	}
	else
	{
		for (const uint8 Index : Bytes.RightChop(1))
		{
			if (M_Chunks.IsValidIndex(Index) && not GetIsChunkHidden(Index))
			{
				SetChunkHidden(Index);
				Added.Add(Index);
			}
		}
	}
	SwapToDamagedMaterials();
	WriteHiddenChunkMask();
	if (M_HiddenChunkCount == 0)
	{
		RestoreIntactMaterials();
	}
	if (RTSWorldEvent::IsSmoke())
	{
		NetNoteChunks(TArray<int32>());
	}
	if (bEffects && not Added.IsEmpty())
	{
		const FVector Hit = M_ChunkMesh->GetComponentTransform().TransformPosition(M_Chunks[Added[0]].MeshSpaceCentre);
		ThrowChunkDebris(Added, Hit, (Hit - M_ChunkMesh->Bounds.Origin).GetSafeNormal(), 1.f);
	}
}

void AApartmentDestructibleActor::NetNoteSlot(const int32 SlotIndex, const FVector& PushVelocity)
{
	using namespace RTSWorldEvent;
	const auto State = Mask(M_Slots.Num(), [this](const int32 Index)
	{
		return M_Slots[Index].bBroken;
	});
	TArray<uint8> Delta;
	Write16(Delta, SlotIndex);
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		Delta.Add(uint8(FMath::Clamp(FMath::RoundToInt32(PushVelocity[Axis] / RTSWorldPieces::PushStep), -127, 127)));
	}
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		Write16(Delta, Signed(M_Slots[SlotIndex].RestLocation[Axis]));
	}
	Publish(*this, EFacet::Slots, M_NetBreakVersion, State, Delta);
}

void AApartmentDestructibleActor::NetCopy_ApplyBreak(const TConstArrayView<uint8> Bytes, const bool bDelta,
                                                   const bool bEffects)
{
	if (not GetIsValidGeometryCollection())
	{
		return;
	}
	if (bDelta && Bytes.Num() == 11)
	{
		const int32 Index = RTSWorldEvent::Read16(Bytes);
		if (M_Slots.IsValidIndex(Index) && not M_Slots[Index].bBroken)
		{
			const FVector Push = FVector(int8(Bytes[2]), int8(Bytes[3]), int8(Bytes[4]));
			BreakSlot(Index, bEffects ? Push * RTSWorldPieces::PushStep : FVector::ZeroVector);
		}
	}
	else if (not bDelta)
	{
		for (int32 Index = 0; Index < M_Slots.Num(); ++Index)
		{
			if (RTSWorldEvent::Test(Bytes, Index) && not M_Slots[Index].bBroken)
			{
				BreakSlot(Index, FVector::ZeroVector);
			}
		}
	}
	RefreshCoverSocketsIfNeeded();
	if (RTSWorldEvent::IsSmoke())
	{
		RTSWorldEvent::Report(*this, ERTSNetFacet::Slots, RTSWorldEvent::Mask(M_Slots.Num(), [this](const int32 Index)
		{
			return M_Slots[Index].bBroken;
		}));
	}
}

void ADestructibleSplineActor::DestroySegment(const int32 SegmentIndex)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		CollapseSegment(SegmentIndex, nullptr);
	}
}

void ADestructibleSplineActor::NetNoteSegment(const int32 SegmentIndex, const AActor* Crusher)
{
	using namespace RTSWorldEvent;
	const auto State = Mask(M_Segments.Num(), [this](const int32 Index)
	{
		return M_Segments[Index].bIsCollapsing;
	});
	TArray<uint8> Delta;
	Write16(Delta, SegmentIndex);
	Delta.Add(IsValid(Crusher) ? FRotator::CompressAxisToByte(Crusher->GetVelocity().Rotation().Yaw) : 0);
	AActor* const Parent = GetOwner();
	if (IsValid(Parent) && not FRTSNetMapIds::Find(*this))
	{
		auto* const Spawner = Parent->FindComponentByClass<UProceduralDestructibleSplineSpawner>();
		if (IsValid(Spawner) && Spawner->NetNoteSegment(*this, State, Delta))
		{
			return;
		}
	}
	Publish(*this, EFacet::Segments, M_NetBreakVersion, State, Delta);
}

void ADestructibleSplineActor::NetCopy_ApplyBreak(const TConstArrayView<uint8> Bytes, const bool bDelta,
                                                const bool bEffects)
{
	if (bDelta && Bytes.Num() != 3)
	{
		return;
	}
	const int32 First = bDelta ? RTSWorldEvent::Read16(Bytes) : 0;
	const int32 End = bDelta ? FMath::Min(First + 1, M_Segments.Num()) : M_Segments.Num();
	for (int32 Index = First; Index < End; ++Index)
	{
		if (M_Segments[Index].bIsCollapsing || (not bDelta && not RTSWorldEvent::Test(Bytes, Index)))
		{
			continue;
		}
		if (bEffects)
		{
			CollapseSegment(Index, nullptr);
			break;
		}
		M_Segments[Index].bIsCollapsing = true;
		RemovePieceComponent(M_Segments[Index]);
		M_RemainingPieces = FMath::Max(0, M_RemainingPieces - 1);
	}
	if (IsValid(this) && RTSWorldEvent::IsSmoke())
	{
		NetNoteSegment(First, nullptr);
	}
}

void ABellTower::NetCopy_ApplyBreak(const TConstArrayView<uint8> Bytes, const bool bDelta, const bool bEffects)
{
	while (Bytes.Num() == 1 && M_DamageStagesReached < Bytes[0] && DamageStages.IsValidIndex(M_DamageStagesReached))
	{
		const int32 Index = M_DamageStagesReached++;
		DropStagePieces(DamageStages[Index], bEffects);
	}
	const uint8 State[] = {uint8(M_DamageStagesReached)};
	RTSWorldEvent::Report(*this, ERTSNetFacet::Stage, State);
}

void AInstancedDestrucablesEnvActor::NetNoteInstance(const int32 Index) const
{
	if (Index != INDEX_NONE && M_NetDestroyed.Contains(Index))
	{
		return;
	}
	if (Index != INDEX_NONE)
	{
		M_NetDestroyed.Add(Index);
	}
	M_NetDestroyed.Sort();
	int32 Previous = 0;
	TArray<uint8> State;
	for (const int32 Destroyed : M_NetDestroyed)
	{
		RTSWorldPieces::AppendIndex(State, Destroyed - Previous);
		Previous = Destroyed;
	}
	TArray<uint8> Delta;
	RTSWorldEvent::Write16(Delta, Index);
	RTSWorldEvent::Write16(Delta, Index >> 16);
	RTSWorldEvent::Publish(*this, ERTSNetFacet::Instances, M_NetBreakVersion, State, Delta);
}

void AInstancedDestrucablesEnvActor::NetCopy_ApplyBreak(const TConstArrayView<uint8> Bytes, const bool bDelta,
                                                      const bool bEffects)
{
	if (not IsValid(InstancedMeshComponent))
	{
		return;
	}
	int32 Index = 0;
	int32 Offset = 0;
	while (RTSWorldPieces::ReadIndex(Bytes, Offset, Index, bDelta))
	{
		if (Index < InstancedMeshComponent->GetInstanceCount() && not M_NetDestroyed.Contains(Index))
		{
			M_NetDestroyed.Add(Index);
			OnInstanceDestroyed(Index, bEffects);
		}
	}
	if (RTSWorldEvent::IsSmoke())
	{
		NetNoteInstance(INDEX_NONE);
	}
}

void UFrozenLakeIceSubsystem::NetNoteIceHole()
{
	using namespace RTSWorldPieces;
	const auto* const Surface = GetIceSurface();
	if (not IsValid(Surface) || not IsValid(Surface->GetOwner()))
	{
		return;
	}
	TArray<uint8> State;
	for (const FFrozenLakeIceDisc& Hole : M_Holes)
	{
		AppendDisc(State, Hole);
	}
	RTSWorldEvent::Publish(*Surface->GetOwner(), ERTSNetFacet::IceHoles, M_NetBreakVersion, State,
	                       MakeArrayView(State).Right(IceBytes));
}

void UFrozenLakeIceSubsystem::NetCopy_ApplyBreak(const TConstArrayView<uint8> Bytes, const bool bDelta,
                                               const bool bEffects)
{
	using namespace RTSWorldPieces;
	for (int32 Offset = 0; Offset + IceBytes <= Bytes.Num(); Offset += IceBytes)
	{
		const auto Disc = ReadDisc(Bytes.Slice(Offset, IceBytes));
		if (M_Holes.ContainsByPredicate([Disc](const FFrozenLakeIceDisc& Existing)
		{
			return Existing.Centre == Disc.Centre && Existing.Radius == Disc.Radius;
		}))
		{
			continue;
		}
		M_Holes.Add(Disc);
		SpawnHoleActor(Disc.Centre, Disc.Radius);
		bM_IsStateMaskDirty = true;
	}
	if (RTSWorldEvent::IsSmoke())
	{
		NetNoteIceHole();
	}
}
