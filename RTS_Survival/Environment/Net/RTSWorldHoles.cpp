// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Environment/Net/RTSWorldCodecs.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallDamageShared.h"

namespace RTSWorldHoles
{
	constexpr int32 PageSize = 150;
	constexpr int32 HoleBytes = 5;
	constexpr int32 CellBytes = 8;
	constexpr int32 SlotBits = 10;
	constexpr int32 FieldBits = 12;
	constexpr uint8 ReplaceFlag = 8;
	constexpr uint8 SlotMask = 7;
	constexpr int32 ComponentShift = 4;
	constexpr double RadiusScale = 4.;

	TInlineComponentArray<UWallHoleDamageComponent*> OrderedParts(const AActor* Owner)
	{
		TInlineComponentArray<UWallHoleDamageComponent*> Parts(Owner);
		Parts.Sort([](const UWallHoleDamageComponent& Left, const UWallHoleDamageComponent& Right)
		{
			return Left.GetFName().LexicalLess(Right.GetFName());
		});
		return Parts;
	}

	uint64 Pack(const double Value, const double Start, const double Width, const int32 Bits)
	{
		const double Share = FMath::Clamp((Value - Start) / FMath::Max(Width, UE_SMALL_NUMBER * 1.0), 0., 1.);
		return uint64(FMath::RoundToInt32(Share * ((1 << Bits) - 1)));
	}

	double Unpack(const uint64 Value, const double Start, const double Width, const int32 Bits)
	{
		const int32 Maximum = (1 << Bits) - 1;
		return Start + Width * double(Value & Maximum) / Maximum;
	}
}

void UWallHoleDamageComponent::NetPackHole(TArray<uint8>& Bytes, const FWallHole& Hole) const
{
	using namespace RTSWorldHoles;
	uint64 Packed = 0;
	if (GetIsFieldMode())
	{
		Packed = Pack(Hole.U, 0, M_Field.GetPathLength(), FieldBits);
		Packed |= Pack(Hole.Z, M_Field.GetZMin(), M_Field.GetZMax() - M_Field.GetZMin(), FieldBits) << FieldBits;
		// The back radius is deterministic from thickness. Keep the struck face and sub-cm front radius.
		Packed |= uint64(FMath::Clamp(FMath::RoundToInt32(Hole.Radius * RadiusScale), 1, 32767)) << 24;
		Packed |= uint64(Hole.bIsFrontSide) << 39;
	}
	else
	{
		const FVector Size = M_MeshBounds.GetSize();
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Packed |= Pack(Hole.Centre[Axis], M_MeshBounds.Min[Axis] - Size[Axis], 3 * Size[Axis], SlotBits)
				<< (SlotBits * Axis);
		}
		Packed |= Pack(Hole.Radius, 0, HoleSettings.MaxHoleRadius, SlotBits) << 30;
	}
	for (int32 Offset = 0; Offset < HoleBytes; ++Offset)
	{
		Bytes.Add(uint8(Packed >> (Offset * 8)));
	}
}

FWallHole UWallHoleDamageComponent::NetReadHole(const TConstArrayView<uint8> Bytes) const
{
	using namespace RTSWorldHoles;
	uint64 Packed = 0;
	for (int32 Offset = 0; Offset < HoleBytes; ++Offset)
	{
		Packed |= uint64(Bytes[Offset]) << (Offset * 8);
	}
	FWallHole Hole;
	if (GetIsFieldMode())
	{
		Hole.U = Unpack(Packed, 0, M_Field.GetPathLength(), FieldBits);
		Hole.Z = Unpack(Packed >> FieldBits, M_Field.GetZMin(), M_Field.GetZMax() - M_Field.GetZMin(), FieldBits);
		Hole.Radius = float((Packed >> 24) & 32767) / RadiusScale;
		Hole.bIsFrontSide = (Packed >> 39) != 0;
		FVector Normal;
		Hole.Centre = M_Field.GetMeshPoint(Hole.U, Hole.Z, Hole.bIsFrontSide ? 1.f : -1.f, Normal);
		return Hole;
	}
	const FVector Size = M_MeshBounds.GetSize();
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		Hole.Centre[Axis] = Unpack(Packed >> (SlotBits * Axis), M_MeshBounds.Min[Axis] - Size[Axis],
		                           3 * Size[Axis], SlotBits);
	}
	Hole.Radius = Unpack(Packed >> 30, 0, HoleSettings.MaxHoleRadius, SlotBits);
	return Hole;
}

TArray<FWallHole> UWallHoleDamageComponent::GetHolesAsSent() const
{
	TArray<FWallHole> Sent;
	for (const FWallHole& Hole : M_Holes)
	{
		TArray<uint8> Bytes;
		NetPackHole(Bytes, Hole);
		Sent.Add(NetReadHole(Bytes));
	}
	return Sent;
}

void UWallHoleDamageComponent::NetNoteHoles(const int32 ChangedIndex, const FVector& Direction, const bool bReplaced)
{
	using namespace RTSWorldHoles;
	using namespace RTSWorldEvent;
	const auto Components = OrderedParts(GetOwner());
	if (Components.IsEmpty())
	{
		return;
	}
	const bool bMulti = Components.Num() > 1;
	const bool bOverflow = not bMulti && ChangedIndex >= PageSize;
	const int32 First = bOverflow ? PageSize : 0;
	TArray<uint8> State;
	TArray<uint8> Delta;
	for (const auto* const Component : Components)
	{
		const auto& Holes = Component->M_Holes;
		const int32 End = bMulti ? Holes.Num() : FMath::Min(First + PageSize, Holes.Num());
		State.Add(uint8(End - First));
		if (not Component->GetIsFieldMode())
		{
			State.Append(Mask(WallHoleMask::MaxGridCells, [Component](const int32 Index)
			{
				return Component->GetIsCellHidden(Index);
			}));
		}
		for (int32 Index = First; Index < End; ++Index)
		{
			Component->NetPackHole(State, Holes[Index]);
		}
	}
	// Multipart slot masks reserve the high nibble for the component. Larger layouts use the whole record.
	const int32 Part = Components.IndexOfByKey(this);
	const bool bCanAddress = not bMulti || (not GetIsFieldMode() && Part >= 0 && Part < (1 << ComponentShift));
	if (bCanAddress && M_Holes.IsValidIndex(ChangedIndex))
	{
		const int32 Address = bMulti ? Part << ComponentShift : 0;
		const int32 Flags = bReplaced ? ReplaceFlag : 0;
		Delta.Add(uint8(Address | Flags | (ChangedIndex - First)));
		NetPackHole(Delta, M_Holes[ChangedIndex]);
		Delta.Add(FRotator::CompressAxisToByte(Direction.Rotation().Yaw));
	}
	auto& Version = bOverflow ? M_NetOverflowVersion : Components[0]->M_NetBreakVersion;
	Publish(*GetOwner(), bOverflow ? EFacet::MoreHoles : EFacet::Holes, Version, State, Delta);
	if (ChangedIndex == INDEX_NONE && M_NetOverflowVersion != 0)
	{
		TArray<uint8> Tail;
		Tail.Add(uint8(FMath::Max(0, M_Holes.Num() - PageSize)));
		for (int32 Index = PageSize; Index < M_Holes.Num(); ++Index)
		{
			NetPackHole(Tail, M_Holes[Index]);
		}
		Publish(*GetOwner(), EFacet::MoreHoles, M_NetOverflowVersion, Tail);
	}
}

void UWallHoleDamageComponent::NetCopy_ApplyHoles(const TConstArrayView<uint8> Bytes, const bool bDelta,
                                                const bool bEffects, const bool bOverflow)
{
	using namespace RTSWorldHoles;
	const auto Components = OrderedParts(GetOwner());
	const int32 First = bOverflow ? PageSize : 0;
	if (Bytes.IsEmpty() || Components.IsEmpty())
	{
		return;
	}
	if (bDelta)
	{
		const int32 Part = Components.Num() > 1 ? Bytes[0] >> ComponentShift : 0;
		if (Bytes.Num() != HoleBytes + 2 || not Components.IsValidIndex(Part))
		{
			return;
		}
		auto* const Component = Components[Part];
		if (not Component->GetIsValidWallMesh())
		{
			return;
		}
		Component->EnsureWallShapeIsCurrent();
		const bool bField = Component->GetIsFieldMode();
		const int32 Index = First + (bField ? Bytes[0] : Bytes[0] & SlotMask);
		Component->NetPlayHole(Index, Component->NetReadHole(Bytes.RightChop(1)), Bytes.Last(),
		                       not bField && (Bytes[0] & ReplaceFlag), bEffects);
		if (RTSWorldEvent::IsSmoke())
		{
			Component->NetNoteHoles(Index, FVector::ZeroVector);
		}
		return;
	}
	int32 Offset = 0;
	for (auto* const Component : Components)
	{
		if (not Component->NetReadPage(Bytes, Offset, bOverflow))
		{
			return;
		}
	}
	if (RTSWorldEvent::IsSmoke())
	{
		M_NetOverflowVersion = bOverflow || M_Holes.Num() > PageSize ? 1 : 0;
		NetNoteHoles(INDEX_NONE, FVector::ZeroVector);
	}
}

bool UWallHoleDamageComponent::NetReadPage(const TConstArrayView<uint8> Bytes, int32& Offset, const bool bOverflow)
{
	using namespace RTSWorldHoles;
	if (not Bytes.IsValidIndex(Offset) || not GetIsValidWallMesh())
	{
		return false;
	}
	EnsureWallShapeIsCurrent();
	const int32 Count = Bytes[Offset++];
	const int32 Cells = GetIsFieldMode() ? 0 : CellBytes;
	if (Offset + Cells + Count * HoleBytes > Bytes.Num())
	{
		return false;
	}
	if (Cells)
	{
		NetReadCells(Bytes.Slice(Offset, Cells));
		Offset += Cells;
	}
	const int32 First = bOverflow ? PageSize : 0;
	const bool bKeepTail = not bOverflow && Count == PageSize && M_Holes.Num() > PageSize;
	if (not bKeepTail && (not bOverflow || Count > 0 || M_Holes.Num() > PageSize))
	{
		M_Holes.SetNum(First + Count);
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		M_Holes[First + Index] = NetReadHole(Bytes.RightChop(Offset));
		Offset += HoleBytes;
	}
	NetRefreshMask();
	return true;
}

void UWallHoleDamageComponent::NetReadCells(const TConstArrayView<uint8> Bytes)
{
	using namespace WallHoleMask;
	M_CellOrder.Reset();
	FMemory::Memzero(M_CellWords);
	for (int32 Index = 0; Index < MaxGridCells; ++Index)
	{
		if (RTSWorldEvent::Test(Bytes, Index))
		{
			M_CellOrder.Add(Index);
			M_CellWords[Index / CellsPerGridFloat] |= 1u << (Index % CellsPerGridFloat);
		}
	}
}

void UWallHoleDamageComponent::NetRefreshMask()
{
	RebuildField();
	SwapToDamagedMaterials();
	WriteMask();
	if (M_Holes.IsEmpty() && M_CellOrder.IsEmpty() && M_Breaches.IsEmpty())
	{
		RestoreIntactMaterials();
	}
}

void UWallHoleDamageComponent::NetPlayHole(const int32 Index, const FWallHole& Hole, const uint8 Yaw,
                                         const bool bReplaced, const bool bEffects)
{
	TArray<FWallDebrisPiece> Pieces;
	if (bReplaced && M_Holes.Num() == WallHoleMask::MaxHoles)
	{
		FreeOldestSlot(Pieces);
	}
	const float Previous = M_Holes.IsValidIndex(Index) ? M_Holes[Index].Radius : 0.f;
	M_LastShotDirection = RTSWorldEvent::Direction(Yaw);
	const FTransform Transform = M_WallMesh->GetComponentTransform();
	if (bEffects && GetIsFieldMode())
	{
		AddFieldRingPieces(Hole.U, Hole.Z, Hole.bIsFrontSide, Previous, Hole.Radius, Pieces);
	}
	else if (bEffects)
	{
		AddHolePieces(Hole.Centre, Previous, Hole.Radius, MakePieceAnchor(Hole.Centre, Transform, M_LastShotDirection), Pieces);
	}
	if (not M_Holes.IsValidIndex(Index))
	{
		M_Holes.SetNum(Index + 1);
	}
	M_Holes[Index] = Hole;
	if (GetHasGrid() && Hole.Radius >= GridSettings.CellSize * GridSettings.CellBreakRadiusShare)
	{
		HideCell(GetCellIndexAt(Hole.Centre), Pieces);
	}
	if (GetIsFieldMode())
	{
		// An enlarging hole is additive, just as on the host. Only snapshots need a full field rebuild.
		M_Field.AddHole(MakeFieldHole(Hole), Hole.bIsFrontSide);
		(void)RemoveFieldIslands(bEffects ? &Pieces : nullptr);
	}
	SwapToDamagedMaterials();
	WriteMask();
	if (bEffects)
	{
		const FVector Exit = GetIsFieldMode() ? GetFieldExitNormal(Hole.U, M_LastShotDirection) : FVector::ZeroVector;
		WallDamageShared::ThrowDebrisPieces(*GetOwner(), M_LoadedDebrisSystem, DebrisMeshes, Pieces,
		                                    Transform.GetRotation(), Transform.TransformPosition(Hole.Centre),
		                                    M_LastShotDirection, 1.f, Exit);
	}
}
