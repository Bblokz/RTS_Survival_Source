// Copyright (C) Bas Blokzijl - All rights reserved.

// Sections of a field-mode wall that come off as pieces of the wall itself (FWallSectionFallSettings).

#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinSectionSet.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "UObject/Package.h"
#include "WallSectionFallSubsystem.h"

namespace WallHoleSectionFallConstants
{
	constexpr float SquareMetre = 10000.f;
	// Trace this far beyond both faces when looking for wall behind a texel, cm.
	constexpr float MasonryReach = 15.f;
	// A stump up to this height does not count as standing wall, cm.
	constexpr float StumpHeight = 70.f;
	constexpr float WhollyFallenShare = 0.08f;
	constexpr float KillFactor = 10.f;
	// The break line of a dying wall: a long wave as a share of its height and two short ones in cm; radians per cm.
	constexpr float BreakWave = 0.08f;
	constexpr float BreakWavePerCm = 0.0067f;
	constexpr float BreakJag = 26.f;
	constexpr float BreakJagPerCm = 0.0231f;
	constexpr float BreakChip = 11.f;
	constexpr float BreakChipPerCm = 0.071f;
	// About this share of a ruin's side is wall.
	constexpr float RuinWallShare = 0.6f;
}

bool UWallHoleDamageComponent::GetDoSectionsFall() const
{
	return GetIsFieldMode() && IsValid(SectionFall.Look) && M_Field.GetIsInitialised() && IsValid(M_WallMesh);
}

void UWallHoleDamageComponent::PrepareSectionFalls()
{
	if (bM_KnowsMasonry || not GetDoSectionsFall())
	{
		return;
	}
	bM_KnowsMasonry = true;
	FWallHoleFieldSpanRule Rule;
	Rule.SpreadPerHeight = SectionFall.SpanSpread;
	Rule.MinPierWidth = SectionFall.MinPierWidth;
	Rule.MinArea = FMath::Max(SectionFall.MinArea, SectionFall.MinSpanArea) * WallHoleSectionFallConstants::SquareMetre;
	M_Field.SetSpanRule(Rule);
	UWallSectionFallSubsystem* const Falls = GetWorld()->GetSubsystem<UWallSectionFallSubsystem>();
	if (not IsValid(Falls))
	{
		return;
	}
	const auto GetSpan = [this](const int32 Texel, FVector& OutFrom, FVector& OutTo)
	{
		const FVector2D Point = M_Field.GetTexelPoint(Texel);
		FVector Normal;
		OutFrom = M_Field.GetMeshPoint(Point.X, Point.Y, 1.f, Normal) + Normal * WallHoleSectionFallConstants::MasonryReach;
		OutTo = M_Field.GetMeshPoint(Point.X, Point.Y, -1.f, Normal) - Normal * WallHoleSectionFallConstants::MasonryReach;
	};
	M_Field.SetMasonry(Falls->FindMasonry(*M_WallMesh, M_Field.GetColumnCount(), M_Field.GetRowCount(), GetSpan));
}

bool UWallHoleDamageComponent::GetIsSection(const FWallHoleField& Before, const TConstArrayView<int32> Texels) const
{
	return GetDoSectionsFall()
		&& Before.GetMasonryArea(Texels) >= SectionFall.MinArea * WallHoleSectionFallConstants::SquareMetre;
}

TArray<UMaterialInterface*> UWallHoleDamageComponent::MakePieceMaterials(const FWallHoleFieldChunk& Piece) const
{
	TArray<UMaterialInterface*> Materials;
	const TObjectPtr<UMaterialInterface>* const AnyDamaged = DamagedMaterials.FindByPredicate(
		[](const TObjectPtr<UMaterialInterface>& Material) { return IsValid(Material); });
	UTexture2D* const Mask = FWallHoleField::MakeTexture(Piece.Texels, Piece.Width, Piece.Height);
	// Slots without holes (the rubble at the foot) stay with the wall: a mask with everything removed hides them here.
	constexpr int32 NothingSize = 2;
	TArray<FColor> Nothing;
	Nothing.Init(FColor(MAX_uint8, MAX_uint8, MAX_uint8, 0), NothingSize * NothingSize);
	UTexture2D* const NothingMask = FWallHoleField::MakeTexture(Nothing, NothingSize, NothingSize);
	if (AnyDamaged == nullptr || not IsValid(Mask) || not IsValid(NothingMask))
	{
		return Materials;
	}
	const int32 Slots = M_WallMesh->GetNumMaterials();
	for (int32 Slot = 0; Slot < Slots; ++Slot)
	{
		const bool bHasHoles = DamagedMaterials.IsValidIndex(Slot) && IsValid(DamagedMaterials[Slot]);
		UMaterialInstanceDynamic* const Material = UMaterialInstanceDynamic::Create(
			bHasHoles ? DamagedMaterials[Slot].Get() : AnyDamaged->Get(), GetTransientPackage());
		SetFieldMaterialParameters(Material);
		Material->SetTextureParameterValue(WallHoleFieldConstants::TextureParameter, bHasHoles ? Mask : NothingMask);
		Material->SetVectorParameterValue(WallHoleFieldConstants::MapParameter, Piece.Map);
		Materials.Add(Material);
	}
	return Materials;
}

bool UWallHoleDamageComponent::StartSectionFall(const FWallHoleField& Before, const TConstArrayView<int32> Texels,
                                                const EWallFallKind Kind, const FVector& WorldDirection, const float RubbleShare)
{
	using namespace WallHoleSectionFallConstants;
	UWallSectionFallSubsystem* const Falls = GetWorld()->GetSubsystem<UWallSectionFallSubsystem>();
	if (Texels.IsEmpty() || not IsValid(Falls))
	{
		return false;
	}
	const float Area = Before.GetMasonryArea(Texels);
	const int32 Wanted = FMath::Clamp(FMath::RoundToInt32(Area / (SectionFall.PieceArea * SquareMetre)), 1, FMath::Max(1, SectionFall.MaxPieces));
	FWallSectionFallRequest Request;
	// The same section breaks the same way on every machine.
	const FVector2D First = Before.GetTexelPoint(Texels[0]);
	Request.Seed = static_cast<int32>(HashCombine(GetTypeHash(FIntVector(GetOwner()->GetActorLocation())),
	                                              GetTypeHash(FIntPoint(FMath::RoundToInt32(First.X), FMath::RoundToInt32(First.Y)))));
	TArray<FWallHoleFieldChunk> Pieces;
	const int32 Share = UWallSectionFallSubsystem::GetPieceShare(Wanted, Falls->GetFreePieces());
	if (Share > 0)
	{
		Before.CutChunks(Texels, Share, Request.Seed, Pieces);
	}
	for (const FWallHoleFieldChunk& Piece : Pieces)
	{
		TArray<UMaterialInterface*> Materials = MakePieceMaterials(Piece);
		if (Materials.IsEmpty())
		{
			continue;
		}
		Request.Pieces.Add(Piece.Bounds);
		Request.Areas.Add(Piece.Area);
		Request.Materials.Add(MoveTemp(Materials));
	}
	if (Request.Pieces.IsEmpty())
	{
		// Too much falls at once: dust, noise and rubble hide that this section has no pieces.
		FBox Section(ForceInit);
		for (const int32 Texel : Texels)
		{
			const FVector2D Point = Before.GetTexelPoint(Texel);
			FVector Front;
			Section += M_WallMesh->GetComponentTransform().TransformPosition(
				Before.GetMeshPoint(static_cast<float>(Point.X), static_cast<float>(Point.Y), 0.f, Front));
		}
		Falls->PlayCollapse(*GetOwner(), *SectionFall.Look, Section, Area / SquareMetre);
		return true;
	}
	Request.Kind = Kind;
	Request.Wall = M_WallMesh;
	Request.Look = SectionFall.Look;
	Request.RubbleShare = RubbleShare;
	// Walls fall over their face; a hull pushes the way it drives.
	const FVector2D Middle = Before.GetTexelPoint(Texels[Texels.Num() / 2]);
	const FVector Exit = GetFieldExitNormal(static_cast<float>(Middle.X), WorldDirection);
	Request.Direction = Kind == EWallFallKind::Pushed || Exit.IsNearlyZero() ? WorldDirection : Exit;
	Request.Direction = Request.Direction.GetSafeNormal2D();
	if (Request.Direction.IsNearlyZero())
	{
		FVector Front;
		(void)Before.GetMeshPoint(static_cast<float>(Middle.X), static_cast<float>(Middle.Y), 0.f, Front);
		Request.Direction = M_WallMesh->GetComponentTransform().TransformVectorNoScale(Front).GetSafeNormal2D();
	}
	Falls->StartFall(Request);
	return true;
}

bool UWallHoleDamageComponent::StartBreachFall(const FWallHoleField& Before, const FWallHoleFieldBreach& Breach)
{
	// A breach leaves rubble of its own as well.
	constexpr float RubbleBesideBreach = 0.4f;
	const TArray<int32> Texels = M_Field.FindNewlyBreached(Before);
	if (not GetIsSection(Before, Texels))
	{
		return false;
	}
	const bool bIsWholeRun = Breach.UMin <= 0.f && Breach.UMax >= M_Field.GetPathLength();
	const EWallFallKind Kind = Breach.TopCollapse <= 0.f ? EWallFallKind::Pushed
	                           : bIsWholeRun ? EWallFallKind::Toppled : EWallFallKind::Overhead;
	return StartSectionFall(Before, Texels, Kind, M_LastShotDirection, RubbleBesideBreach);
}

void UWallHoleDamageComponent::DieWhenWhollyFallen()
{
	using namespace WallHoleSectionFallConstants;
	if (not bM_HasFallenSections || FRTSNetRole::GetIsConnectedClient(*this)
		|| M_Field.GetStandingMasonryShare(StumpHeight) > WhollyFallenShare)
	{
		return;
	}
	// Not inside the hit that did it: the owner is still in the middle of its own TakeDamage.
	const TWeakObjectPtr<ADestructableEnvActor> Wall = Cast<ADestructableEnvActor>(GetOwner());
	const float Damage = FMath::Max(M_MaxOwnerHealth, 1.f) * KillFactor;
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Wall, Damage]()
	{
		if (Wall.IsValid() && Wall->IsUnitAlive())
		{
			Wall->ApplyCrushBreachDamage(Damage);
		}
	}));
}

bool UWallHoleDamageComponent::FallOnOwnerDeath()
{
	using namespace WallHoleSectionFallConstants;
	if (not GetDoSectionsFall())
	{
		return false;
	}
	if (bM_HasFallenOnDeath)
	{
		return true;
	}
	bM_HasFallenOnDeath = true;
	PrepareSectionFalls();
	const float Bottom = M_Field.GetZMin();
	const float Height = M_Field.GetZMax() - Bottom;
	const float Phase = (GetTypeHash(FIntVector(GetOwner()->GetActorLocation())) % 628) / 100.f;
	const auto GetBreakLine = [this, Bottom, Height, Phase](const float U)
	{
		const float Wave = BreakWave * Height * FMath::Sin(U * BreakWavePerCm + Phase) + BreakJag * FMath::Sin(U * BreakJagPerCm + Phase * 2.f)
			+ BreakChip * FMath::Sin(U * BreakChipPerCm + Phase * 3.f);
		return Bottom + FMath::Max(StumpHeight, Height * (1.f - SectionFall.DeathFallShare) + Wave);
	};
	const TArray<int32> Texels = SectionFall.DeathFallShare > 0.f ? M_Field.FindStandingAbove(GetBreakLine) : TArray<int32>();
	if (not GetIsSection(M_Field, Texels))
	{
		return true;
	}
	(void)StartSectionFall(M_Field, Texels, EWallFallKind::Toppled, M_LastShotDirection, 1.f);
	M_Field.RemoveSection(Texels);
	bM_HasFallenSections = true;
	SwapToDamagedMaterials();
	WriteMask();
	return true;
}

void UWallHoleDamageComponent::PlaySlotWallCollapse() const
{
	using namespace WallHoleSectionFallConstants;
	UWallSectionFallSubsystem* const Falls = GetWorld()->GetSubsystem<UWallSectionFallSubsystem>();
	if (GetIsFieldMode() || not IsValid(SectionFall.Look) || not IsValid(Falls) || not IsValid(M_WallMesh))
	{
		return;
	}
	const FBox Box = M_WallMesh->Bounds.GetBox();
	const FVector Size = Box.GetSize();
	const float Area = static_cast<float>(FMath::Max(Size.X, Size.Y) * Size.Z) * RuinWallShare / SquareMetre;
	Falls->PlayCollapse(*GetOwner(), *SectionFall.Look, Box, Area);
}
