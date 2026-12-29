// Copyright (C) Bas Blokzijl - All rights reserved.

// The change from one house mesh to sections: meshes, holes and navigation.

#include "RuinSectionComponent.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "NavAreas/NavArea_Null.h"
#include "ProfilingDebugging/ScopedTimers.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallDamageShared.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RuinFallSubsystem.h"
#include "RuinLookWarmUp.h"
#include "RuinSectionSet.h"
#include "TimerManager.h"

namespace RuinSectionLookConstants
{
	// Custom data of the house every section shares: 0-7 (tint, coat) and 35 (coat). 8-34 are holes.
	constexpr int32 FirstHoleData = WallHoleMask::FirstGridPrimitiveDataIndex;
	constexpr int32 LastHoleData = WallHoleMask::FirstHolePrimitiveDataIndex + WallHoleMask::MaxHoles * WallHoleMask::FloatsPerHole - 1;
	constexpr int32 LastSharedData = 35;
	// The state record on the wire holds this many holes next to the sections.
	constexpr int32 MaxHouseHoles = 96;
	constexpr float GrowShare = 0.7f;
	constexpr float MinNavSize = 10.f;
	// The house stays visible so long at most while its sections cannot be drawn yet.
	constexpr double MaxHoldSeconds = 1.;
	constexpr float LookAgainSeconds = 0.04f;
}

void URuinSectionComponent::Split(const bool bSilent)
{
	if (bM_IsSplit || not GetIsValidHouseMesh())
	{
		return;
	}
	double Unused = 0.;
	URuinFallSubsystem* const Clock = GetFalls();
	const FScopedDurationTimer Part(Clock != nullptr ? Clock->GetPartSeconds(ERuinCost::Split) : Unused);
	bM_IsSplit = true;
	if (URuinFallSubsystem* const Falls = GetFalls())
	{
		Falls->RevealBackWall(*GetOwner());
	}
	M_SectionMeshes.SetNum(M_Model.Num());
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		M_SectionMeshes[Section] = M_Model.GetIsStanding(Section) ? MakeSectionMesh(Section) : nullptr;
	}
	FindHangers();
	if (IsValid(M_HoleComponent))
	{
		for (const FWallHole& Hole : M_HoleComponent->GetHolesAsSent())
		{
			M_Holes.Add(FRuinHole{Hole.Centre, Hole.Radius}.GetRounded());
		}
		ForgetHolesOfFallenWalls();
	}
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		WriteHoles(Section);
	}
	M_HouseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_SplitSeconds = FPlatformTime::Seconds();
	ShowSectionsWhenReady();
	URuinFallSubsystem* const Falls = GetFalls();
	if (Falls != nullptr && not bSilent)
	{
		Falls->OnRuinSplit.Broadcast(*GetOwner());
	}
}

void URuinSectionComponent::ShowSectionsWhenReady()
{
	using namespace RuinSectionLookConstants;
	UWorld* const World = GetWorld();
	if (World == nullptr || not IsValid(M_HouseMesh))
	{
		return;
	}
	const URuinFallSubsystem* const Falls = GetFalls();
	bool bIsWaiting = false;
	for (const UStaticMeshComponent* const Mesh : M_SectionMeshes)
	{
		// Ask for all of them, not only up to the first that is missing.
		bIsWaiting |= IsValid(Mesh) && (Mesh->IsPSOPrecaching() || (Falls != nullptr && not Falls->GetIsLookReadyOrAsk(*Mesh)));
	}
	const bool bShowsSections = not bIsWaiting || FPlatformTime::Seconds() - M_SplitSeconds > MaxHoldSeconds;
	for (UStaticMeshComponent* const Mesh : M_SectionMeshes)
	{
		if (IsValid(Mesh))
		{
			Mesh->SetVisibility(bShowsSections);
		}
	}
	M_HouseMesh->SetVisibility(not bShowsSections);
	if (not bShowsSections)
	{
		World->GetTimerManager().SetTimer(M_ShowTimer, this, &URuinSectionComponent::ShowSectionsWhenReady, LookAgainSeconds, false);
	}
}

UStaticMeshComponent* URuinSectionComponent::MakeSectionMesh(const int32 Section)
{
	UStaticMesh* const SectionMesh = GetRow(Section).Mesh;
	if (not IsValid(SectionMesh))
	{
		return nullptr;
	}
	UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(SectionMesh);
	CopyLook(*Mesh);
	Mesh->SetupAttachment(M_HouseMesh);
	Mesh->RegisterComponent();
	return Mesh;
}

void URuinSectionComponent::CopyLook(UStaticMeshComponent& Mesh) const
{
	using namespace RuinSectionLookConstants;
	Mesh.SetCollisionObjectType(M_HouseMesh->GetCollisionObjectType());
	Mesh.SetCollisionResponseToChannels(M_HouseMesh->GetCollisionResponseToChannels());
	Mesh.SetCollisionEnabled(M_HouseMesh->GetCollisionEnabled());
	Mesh.SetGenerateOverlapEvents(false);
	Mesh.SetCanEverAffectNavigation(false);
	Mesh.CanCharacterStepUpOn = M_HouseMesh->CanCharacterStepUpOn;
	Mesh.SetCastShadow(M_HouseMesh->CastShadow);
	Mesh.SetReceivesDecals(M_HouseMesh->bReceivesDecals);
	Mesh.LightingChannels = M_HouseMesh->LightingChannels;
	Mesh.LDMaxDrawDistance = M_HouseMesh->LDMaxDrawDistance;
	const TArray<float>& Data = M_HouseMesh->GetCustomPrimitiveData().Data;
	for (int32 Index = 0; Index < FMath::Min(Data.Num(), LastSharedData + 1); ++Index)
	{
		if (Index < FirstHoleData || Index > LastHoleData)
		{
			Mesh.SetCustomPrimitiveDataFloat(Index, Data[Index]);
		}
	}
	// Masked hole materials go on with the first hole; until then the section wears what the house wore.
	for (int32 Slot = 0; Slot < Mesh.GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* const Worn = GetWornMaterial(Slot);
		if (IsValid(Worn) && Worn != Mesh.GetMaterial(Slot))
		{
			Mesh.SetMaterial(Slot, Worn);
		}
	}
}

UMaterialInterface* URuinSectionComponent::GetWornMaterial(const int32 Slot) const
{
	UMaterialInterface* const Worn = M_HouseMesh->GetMaterial(Slot);
	const bool bIsHoleMaterial = IsValid(M_HoleComponent) && M_HoleComponent->GetDamagedMaterials().IsValidIndex(Slot)
		&& M_HoleComponent->GetDamagedMaterials()[Slot] == Worn;
	return IsValid(Worn) && not bIsHoleMaterial ? Worn : nullptr;
}

void URuinSectionComponent::CollectLooks(TArray<FRuinLook>& OutLooks) const
{
	if (not GetIsUsable() || not GetIsValidHouseMesh())
	{
		return;
	}
	TArray<UStaticMesh*> Meshes;
	for (const FRuinSectionRow& Row : SectionSet->Sections)
	{
		Meshes.Add(Row.Mesh);
		for (const FRuinChunkRow& Chunk : Row.Chunks)
		{
			Meshes.Add(Chunk.Mesh);
		}
	}
	const TArray<TObjectPtr<UMaterialInterface>> Damaged = IsValid(M_HoleComponent)
		                                                      ? M_HoleComponent->GetDamagedMaterials()
		                                                      : TArray<TObjectPtr<UMaterialInterface>>();
	for (UStaticMesh* const Mesh : Meshes)
	{
		if (not IsValid(Mesh))
		{
			continue;
		}
		FRuinLook Whole;
		Whole.Mesh = Mesh;
		Whole.bCastsShadow = M_HouseMesh->CastShadow;
		Whole.bIsMirrored = GetHouseTransform().GetDeterminant() < 0.;
		FRuinLook Holed = Whole;
		for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			Whole.Materials.Add(GetWornMaterial(Slot));
			const bool bHasHoles = Damaged.IsValidIndex(Slot) && IsValid(Damaged[Slot]);
			Holed.Materials.Add(bHasHoles ? Damaged[Slot] : Whole.Materials.Last());
		}
		OutLooks.Add(MoveTemp(Whole));
		OutLooks.Add(MoveTemp(Holed));
	}
}

void URuinSectionComponent::RegisterAt(UStaticMeshComponent& Mesh, USceneComponent& Parent, const FTransform& World)
{
	Mesh.SetupAttachment(&Parent);
	Mesh.SetWorldTransform(World);
	Mesh.RegisterComponent();
}

void URuinSectionComponent::MakeChunkMeshes(const int32 Section, const TArray<UStaticMesh*>& Meshes, const TArray<FTransform>& Places,
                                            TArray<TObjectPtr<UStaticMeshComponent>>& OutMeshes) const
{
	const UStaticMeshComponent* const Worn = GetSectionMesh(Section);
	for (int32 Piece = 0; Piece < FMath::Min(Meshes.Num(), Places.Num()); ++Piece)
	{
		UStaticMeshComponent* const Mesh = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Meshes[Piece]);
		CopyLook(*Mesh);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		for (int32 Slot = 0; Worn != nullptr && Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			Mesh->SetMaterial(Slot, Worn->GetMaterial(Slot));
		}
		// Holes and coat are written in house space, which the chunk shares.
		const TArray<float> Data = Worn != nullptr ? Worn->GetCustomPrimitiveData().Data : TArray<float>();
		for (int32 Index = 0; Index < Data.Num(); ++Index)
		{
			Mesh->SetCustomPrimitiveDataFloat(Index, Data[Index]);
		}
		RegisterAt(*Mesh, *M_HouseMesh, Places[Piece]);
		OutMeshes.Add(Mesh);
	}
}

// ---------------------------------------------------------------- holes

bool URuinSectionComponent::GetTouches(const FRuinHole& Hole, const int32 Section) const
{
	return GetRow(Section).GetBounds().ComputeSquaredDistanceToPoint(Hole.Centre) < FMath::Square(Hole.Radius);
}

void URuinSectionComponent::ForgetHolesOfFallenWalls()
{
	M_Holes.RemoveAll([this](const FRuinHole& Hole) { return not GetIsOnStandingWall(Hole); });
}

void URuinSectionComponent::AddHole(const FRuinHole& NewHole)
{
	using namespace RuinSectionLookConstants;
	// Host and guest go on with the numbers that are sent, or a hole at the edge of a wall counts for one of them only.
	const FRuinHole Hole = NewHole.GetRounded();
	FRuinHole Changed;
	const float MaxRadius = IsValid(M_HoleComponent) ? M_HoleComponent->GetHoleSettings().MaxHoleRadius : Hole.Radius;
	const int32 Struck = FindNearestStanding(GetHouseTransform().TransformPosition(Hole.Centre));
	int32 Nearest = INDEX_NONE;
	double NearestDistance = TNumericLimits<double>::Max();
	int32 OnStruck = 0;
	for (int32 Index = 0; Index < M_Holes.Num(); ++Index)
	{
		const double Distance = FVector::Dist(M_Holes[Index].Centre, Hole.Centre);
		const bool bOnStruck = Struck != INDEX_NONE && GetTouches(M_Holes[Index], Struck);
		OnStruck += bOnStruck ? 1 : 0;
		if (bOnStruck && Distance < NearestDistance)
		{
			Nearest = Index;
			NearestDistance = Distance;
		}
	}
	const bool bIsFull = OnStruck >= WallHoleMask::MaxHoles || M_Holes.Num() >= MaxHouseHoles;
	const bool bIsInside = Nearest != INDEX_NONE && NearestDistance < M_Holes[Nearest].Radius;
	if (Nearest != INDEX_NONE && (bIsFull || bIsInside))
	{
		FRuinHole& Grown = M_Holes[Nearest];
		const float Wanted = static_cast<float>(NearestDistance) + GrowShare * Hole.Radius;
		Grown.Radius = FMath::Clamp(Wanted, Grown.Radius, FMath::Max(MaxRadius, Grown.Radius));
		Grown = Grown.GetRounded();
		Changed = Grown;
	}
	else if (M_Holes.Num() < MaxHouseHoles && GetIsOnStandingWall(Hole))
	{
		M_Holes.Add(Hole);
		Changed = Hole;
	}
	for (int32 Section = 0; Section < M_Model.Num(); ++Section)
	{
		// A falling wall keeps the holes it went down with.
		if (M_Model.GetIsWallStanding(Section) && GetTouches(Changed, Section))
		{
			WriteHoles(Section);
		}
	}
}

void URuinSectionComponent::WriteHoles(const int32 Section) const
{
	using namespace WallHoleMask;
	UStaticMeshComponent* const Mesh = GetSectionMesh(Section);
	if (Mesh == nullptr || not IsValid(M_HoleComponent) || GetRow(Section).GetIsHeap())
	{
		return;
	}
	TArray<FRuinHole> Mine = M_Holes.FilterByPredicate([this, Section](const FRuinHole& Hole) { return GetTouches(Hole, Section); });
	if (Mine.IsEmpty())
	{
		return;
	}
	Mine.StableSort([](const FRuinHole& A, const FRuinHole& B) { return A.Radius > B.Radius; });
	const TArray<TObjectPtr<UMaterialInterface>>& Damaged = M_HoleComponent->GetDamagedMaterials();
	for (int32 Slot = 0; Slot < FMath::Min(Damaged.Num(), Mesh->GetNumMaterials()); ++Slot)
	{
		if (IsValid(Damaged[Slot]) && Mesh->GetMaterial(Slot) != Damaged[Slot])
		{
			Mesh->SetMaterial(Slot, Damaged[Slot]);
		}
	}
	for (int32 Word = 0; Word < MaxGridFloats; ++Word)
	{
		Mesh->SetCustomPrimitiveDataFloat(FirstGridPrimitiveDataIndex + Word, 0.f);
	}
	for (int32 Index = 0; Index < MaxHoles; ++Index)
	{
		const FRuinHole Hole = Mine.IsValidIndex(Index) ? Mine[Index] : FRuinHole();
		Mesh->SetCustomPrimitiveDataVector4(FirstHolePrimitiveDataIndex + Index * FloatsPerHole,
		                                    FVector4(Hole.Centre.X, Hole.Centre.Y, Hole.Centre.Z, Hole.Radius));
	}
}

void URuinSectionComponent::ThrowHoleDebris(const FVector& WorldPoint, const float Radius, const FVector& Shot) const
{
	if (not IsValid(M_HoleComponent) || not IsValid(Settings))
	{
		return;
	}
	const TArray<TObjectPtr<UStaticMesh>>& Meshes = M_HoleComponent->GetDebrisMeshes();
	constexpr float AreaPerPiece = 4500.f;
	constexpr int32 MaxPieces = 10;
	const int32 Count = Meshes.IsEmpty() ? 0 : FMath::Clamp(FMath::RoundToInt32(UE_PI * Radius * Radius / AreaPerPiece), 2, MaxPieces);
	TArray<FWallDebrisPiece> Pieces;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Pieces.Add(FWallDebrisPiece{WorldPoint + FMath::VRand() * Radius * 0.6f, FMath::FRandRange(0.5f, 1.f), FMath::RandHelper(Meshes.Num())});
	}
	WallDamageShared::ThrowDebrisPieces(*GetOwner(), Settings->DebrisSystem, Meshes, Pieces, GetHouseTransform().GetRotation(),
	                                    WorldPoint, Shot, 1.f, -Shot);
}

// ---------------------------------------------------------------- navigation

void URuinSectionComponent::SplitNavigation()
{
	if (bM_IsNavigationSplit)
	{
		return;
	}
	bM_IsNavigationSplit = true;
	TInlineComponentArray<UBoxComponent*> Boxes(GetOwner());
	for (UBoxComponent* const Old : Boxes)
	{
		if (not Old->CanEverAffectNavigation() || not Old->bDynamicObstacle)
		{
			continue;
		}
		const FTransform ToHouse = Old->GetComponentTransform().GetRelativeTransform(GetHouseTransform());
		const FBox OldBox = FBox(-Old->GetUnscaledBoxExtent(), Old->GetUnscaledBoxExtent()).TransformBy(ToHouse);
		for (int32 Section = 0; Section < M_Model.Num(); ++Section)
		{
			const FRuinSectionRow& Row = GetRow(Section);
			const int32 Count = M_Landed.Contains(Section) ? 0 : FMath::Min(Row.NavMin.Num(), Row.NavMax.Num());
			for (int32 Index = 0; Index < Count; ++Index)
			{
				// Never more than what was blocked before: nobody is shut in.
				AddNavBox(Section, OldBox.Overlap(FBox(Row.NavMin[Index], Row.NavMax[Index])));
			}
		}
		if (URuinFallSubsystem* const Falls = GetFalls())
		{
			Falls->RemoveMapNavBox(Old->GetComponentLocation());
		}
		Old->DestroyComponent();
	}
}

void URuinSectionComponent::AddNavBox(const int32 Section, const FBox& LocalBox)
{
	if (not LocalBox.IsValid || LocalBox.GetSize().GetMin() < RuinSectionLookConstants::MinNavSize)
	{
		return;
	}
	UBoxComponent* const Box = NewObject<UBoxComponent>(GetOwner(), NAME_None, RF_Transient);
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetBoxExtent(LocalBox.GetExtent(), false);
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->SetGenerateOverlapEvents(false);
	Box->SetCanEverAffectNavigation(true);
	Box->bDynamicObstacle = true;
	Box->SetAreaClassOverride(UNavArea_Null::StaticClass());
	Box->SetVisibility(false);
	Box->SetupAttachment(M_HouseMesh);
	Box->SetRelativeLocation(LocalBox.GetCenter());
	Box->RegisterComponent();
	M_NavBoxes.Add(Box);
	M_NavBoxSections.Add(Section);
}

void URuinSectionComponent::RemoveNavigation(const int32 Section)
{
	if (not GetRow(Section).NavMin.IsEmpty())
	{
		SplitNavigation();
	}
	for (int32 Index = M_NavBoxes.Num() - 1; Index >= 0; --Index)
	{
		if (M_NavBoxSections[Index] != Section)
		{
			continue;
		}
		if (IsValid(M_NavBoxes[Index]))
		{
			if (URuinFallSubsystem* const Falls = GetFalls())
			{
				Falls->OpenCourtsBeside(*M_NavBoxes[Index]);
			}
			M_NavBoxes[Index]->DestroyComponent();
		}
		M_NavBoxes.RemoveAtSwap(Index);
		M_NavBoxSections.RemoveAtSwap(Index);
	}
}
