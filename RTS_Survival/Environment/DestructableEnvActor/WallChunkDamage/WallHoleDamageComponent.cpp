// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
#include "RTS_Survival/Environment/Net/RTSWorldEvent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/SlateWrapperTypes.h"
#include "GameFramework/Actor.h"
#include "GameFramework/DamageType.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"
#include "PhysicsEngine/BodySetup.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/MasterObjects/HealthBase/HPActorObjectsMaster.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/AddOnArmorPanels/AddOnArmorPanelDebris.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
DEFINE_LOG_CATEGORY_STATIC(LogWallHoleDamage, Log, All);
namespace WallHoleDamageConstants
{
	// A Voronoi chunk fills about this share of its bounding box; used to estimate a debris mesh's face area.
	constexpr float DebrisMeshFillShare = 0.7f;
	// Wall cut loose from the ground falls; pieces bigger than this (cm2) throw debris, up to this radius (cm).
	constexpr float MinIslandAreaForDebris = 400.f;
	constexpr int32 MaxBreachPiecesWithSection = 8;
	constexpr float MaxIslandDebrisRadius = 120.f;
	constexpr float MinPieceScale = 0.15f;
	constexpr float MaxPieceScale = 1.2f;
	constexpr float MinPieceScaleJitter = 0.75f;
	constexpr float MaxPieceScaleJitter = 1.1f;
	// Collapse pieces sit on a grid jittered by this share of the spacing.
	constexpr float CollapseJitterShare = 0.3f;
	// A grown hole must gain at least this much radius to count as damage.
	constexpr float MinRadiusGain = 1.f;
	// A hit inside a hole grows it by at least this share of the hit's own radius, so every hit visibly bites.
	constexpr float MinGrowShareOfHit = 0.25f;
	// A hit on a hole already at MaxHoleRadius still chips its rim: pieces from the outer band of this share.
	constexpr float CappedRimInnerShare = 0.8f;
	// Closed shapes: pieces start this far around the struck point (share of the hole radius) and this far outside it.
	constexpr float AnchoredPieceSpreadShare = 0.6f;
	constexpr float AnchoredPieceSurfaceOffset = 8.f;
	// Pieces sampled per side of a knocked-out cell.
	constexpr int32 CellPiecesPerSide = 2;
	constexpr float SquareCentimetresPerSquareMetre = 10000.f;
	// Field mode: a point this close to the centre line takes its face from the shot instead of its offset.
	constexpr float FieldFaceOffsetTolerance = 1.f;
	// Field mode: a hit this share of its own radius (or more) inside an opening's rim flies through it.
	constexpr float FieldPassThroughRimShare = 0.85f;
	// Breach debris: candidate spacing as a share of one piece's side, and the most pieces one breach step throws.
	constexpr float BreachPieceSpacingShare = 1.2f;
	constexpr int32 MaxBreachPiecesPerStep = 60;
	// Shells through walls: a shot closer to the face than this cosine would run inside the wall, so it never passes.
	constexpr float MinPassThroughNormalCos = 0.3f;
	// The faces are tested this share of the half thickness out from the centre plane, inside the concrete.
	constexpr float PassThroughFaceSampleShare = 0.7f;
	// Breach debris candidates sit on a grid jittered by this share of the spacing.
	constexpr float PieceJitterShare = 0.3f;
}
UWallHoleDamageComponent::UWallHoleDamageComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	M_DebrisSystem = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(AddOnArmorPanelDebris::SystemPath));
}
void UWallHoleDamageComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_FindWallMesh();
	if (not GetIsValidWallMesh())
	{
		return;
	}
	CacheWallShape();
	if (GetIsFieldMode())
	{
		InitField();
	}
	BeginPlay_CacheDebrisAreas();
	BeginPlay_BindOwnerDeath();
	BeginPlay_BindOwnerHealing();
	if (const ADestructableEnvActor* const DestructibleOwner = Cast<ADestructableEnvActor>(GetOwner()))
	{
		NoteOwnerHealth(DestructibleOwner->GetCurrentHealth());
	}
	M_LoadedDebrisSystem = M_DebrisSystem.LoadSynchronous();
	(void)GetIsValidDebrisSystem();
	WriteMask();
}
void UWallHoleDamageComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ADestructableEnvActor* const DestructibleOwner = Cast<ADestructableEnvActor>(GetOwner()))
	{
		DestructibleOwner->GetWallPresentationDelegate().Remove(M_OwnerDiedHandle);
	}
	else if (AHPActorObjectsMaster* const BuildingOwner = Cast<AHPActorObjectsMaster>(GetOwner()))
	{
		BuildingOwner->OnUnitDies.Remove(M_OwnerDiedHandle);
	}
	else if (ANomadicVehicle* const NomadicOwner = Cast<ANomadicVehicle>(GetOwner()))
	{
		NomadicOwner->OnUnitDies.Remove(M_OwnerDiedHandle);
	}
	M_OwnerDiedHandle.Reset();
	if (M_OwnerHealth.IsValid())
	{
		M_OwnerHealth->GetOnHealthHealed().Remove(M_OwnerHealedHandle);
	}
	M_OwnerHealedHandle.Reset();
	Super::EndPlay(EndPlayReason);
}
void UWallHoleDamageComponent::BeginPlay_BindOwnerHealing()
{
	UHealthComponent* const OwnerHealth = GetOwner()->FindComponentByClass<UHealthComponent>();
	// Environment walls without a health component never heal.
	if (not IsValid(OwnerHealth))
	{
		return;
	}
	M_OwnerHealth = OwnerHealth;
	M_OwnerHealedHandle = OwnerHealth->GetOnHealthHealed().AddUObject(
		this, &UWallHoleDamageComponent::OnOwnerHealthHealed);
}
void UWallHoleDamageComponent::OnOwnerHealthHealed(const float HealthAfter, const float MaxHealth)
{
	OnOwnerHealed(HealthAfter, MaxHealth);
}
void UWallHoleDamageComponent::BeginPlay_FindWallMesh()
{
	TInlineComponentArray<UStaticMeshComponent*> MeshComponents(GetOwner());
	for (UStaticMeshComponent* const MeshComponent : MeshComponents)
	{
		if (IsValid(MeshComponent) && MeshComponent->GetFName() == WallMeshComponentName)
		{
			M_WallMesh = MeshComponent;
			return;
		}
	}
	RTSFunctionLibrary::ReportError(TEXT("UWallHoleDamageComponent: no static mesh component named ")
		+ WallMeshComponentName.ToString() + TEXT(" on ") + GetNameSafe(GetOwner()));
}
void UWallHoleDamageComponent::EnsureWallShapeIsCurrent()
{
	if (M_WallMesh->GetStaticMesh() == M_CachedShapeMesh.Get())
	{
		return;
	}
	// Damage on the old mesh does not map onto the new one.
	M_Holes.Reset();
	M_CellOrder.Reset();
	M_Breaches.Reset();
	FMemory::Memzero(M_CellWords);
	CacheWallShape();
	if (GetIsFieldMode())
	{
		// The new mesh unrolls to another size: a new texture and new dynamic materials on the next damage.
		RestoreIntactMaterials();
		M_FieldTexture = nullptr;
		M_FieldMaterials.Reset();
		InitField();
	}
	WriteMask();
}
void UWallHoleDamageComponent::CacheWallShape()
{
	const UStaticMesh* const Mesh = M_WallMesh->GetStaticMesh();
	M_CachedShapeMesh = Mesh;
	if (not IsValid(Mesh))
	{
		return;
	}
	M_MeshBounds = Mesh->GetBoundingBox();
	if (not GetHasGrid())
	{
		return;
	}
	const FVector Size = M_MeshBounds.GetSize();
	const double AlongSize = GridSettings.GridAxis == EWallHoleGridAxis::AlongY ? Size.Y : Size.X;
	const float CellSize = FMath::Max(GridSettings.CellSize, 1.f);
	// Same rule as the material: round(size / cell), the last column and row take the remainder.
	M_Columns = FMath::Max(1, FMath::RoundToInt32(AlongSize / CellSize));
	M_Rows = FMath::Max(1, FMath::RoundToInt32(Size.Z / CellSize));
	if (M_Columns * M_Rows > WallHoleMask::MaxGridCells)
	{
		RTSFunctionLibrary::ReportError(FString::Printf(
			TEXT("UWallHoleDamageComponent: %s needs %d x %d cells, at most %d fit the mask; raise CellSize."),
			*GetNameSafe(Mesh), M_Columns, M_Rows, WallHoleMask::MaxGridCells));
		M_Rows = FMath::Max(1, WallHoleMask::MaxGridCells / M_Columns);
	}
}
void UWallHoleDamageComponent::BeginPlay_CacheDebrisAreas()
{
	M_DebrisMeshAreas.Reset();
	for (const TObjectPtr<UStaticMesh>& DebrisMesh : DebrisMeshes)
	{
		const FVector Size = IsValid(DebrisMesh) ? DebrisMesh->GetBoundingBox().GetSize() : FVector::ZeroVector;
		M_DebrisMeshAreas.Add(static_cast<float>(Size.X * Size.Z) * WallHoleDamageConstants::DebrisMeshFillShare);
	}
}
void UWallHoleDamageComponent::BeginPlay_BindOwnerDeath()
{
	if (not CollapseSettings.bCollapseIntoChunksOnDeath)
	{
		// The owner's death broadcasts before its Blueprint death runs (ADestructableEnvActor::OnUnitDies).
		if (ADestructableEnvActor* const DestructibleOwner = Cast<ADestructableEnvActor>(GetOwner()))
		{
			M_OwnerDiedHandle = DestructibleOwner->GetWallPresentationDelegate().AddUObject(
				this, &UWallHoleDamageComponent::OnDestructibleOwnerDied_KeepOwnDeath);
		}
		return;
	}
	if (ADestructableEnvActor* const DestructibleOwner = Cast<ADestructableEnvActor>(GetOwner()))
	{
		M_OwnerDiedHandle = DestructibleOwner->GetWallPresentationDelegate().AddUObject(
			this, &UWallHoleDamageComponent::OnDestructibleOwnerDied);
		return;
	}
	if (AHPActorObjectsMaster* const BuildingOwner = Cast<AHPActorObjectsMaster>(GetOwner()))
	{
		M_OwnerDiedHandle = BuildingOwner->OnUnitDies.AddUObject(this, &UWallHoleDamageComponent::OnBuildingOwnerDied);
		return;
	}
	if (ANomadicVehicle* const NomadicOwner = Cast<ANomadicVehicle>(GetOwner()))
	{
		// Broadcast before the Blueprint death event, which may destroy the actor at once.
		M_OwnerDiedHandle = NomadicOwner->OnUnitDies.AddUObject(this, &UWallHoleDamageComponent::OnNomadicOwnerDied);
	}
}
void UWallHoleDamageComponent::OnOwnerDamaged(const float DamageAmount, const FDamageEvent& DamageEvent,
                                              const AActor* DamageCauser, const float HealthBefore,
                                              const float HealthAfter)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (bM_HasCollapsed || DamageAmount <= 0.f || not GetIsValidWallMesh() || GetIsOwnerInTransition())
	{
		return;
	}
	NoteOwnerHealth(HealthBefore);
	FVector WorldHit;
	FVector ShotDirection;
	bool bIsDirectHit = false;
	if (not WallDamageShared::ResolveHitLocation(DamageEvent, DamageCauser, WorldHit, ShotDirection, bIsDirectHit))
	{
		return;
	}
	M_LastShotDirection = ShotDirection.IsNearlyZero() ? M_LastShotDirection : ShotDirection;
	// The wall dies from this hit: the collapse throws everything.
	if (HealthAfter <= 0.f)
	{
		return;
	}
	EnsureWallShapeIsCurrent();
	const FVector MeshSpaceHit = M_WallMesh->GetComponentTransform().InverseTransformPosition(WorldHit);
	// Splash outside the wall makes a smaller hole.
	const float OutsideDistance = FMath::Sqrt(static_cast<float>(M_MeshBounds.ComputeSquaredDistanceToPoint(MeshSpaceHit)));
	const float HoleRadius = WallDamageShared::ResolveHoleRadius(HoleSettings, DamageAmount, DamageCauser, OutsideDistance);
	const float HealthFractionAfter = M_MaxOwnerHealth > 0.f ? HealthAfter / M_MaxOwnerHealth : 1.f;
	const float Removed = ApplyHit(WorldHit, ShotDirection, HoleRadius, GetAllowedRemovedArea(HealthFractionAfter));
	UE_LOG(LogWallHoleDamage, Verbose, TEXT("RTS_WALL_HOLES hit %s radius=%.0f direct=%d removed=%.2f m2 holes=%d cells=%d by=%s of=%s direction=%s"),
	       *GetNameSafe(GetOwner()), HoleRadius, bIsDirectHit ? 1 : 0,
	       Removed / WallHoleDamageConstants::SquareCentimetresPerSquareMetre, M_Holes.Num(), GetHiddenCellCount(),
	       *GetNameSafe(DamageCauser), *GetNameSafe(IsValid(DamageCauser) ? DamageCauser->GetOwner() : nullptr),
	       *M_LastShotDirection.ToCompactString());
}
void UWallHoleDamageComponent::OnOwnerHealed(const float HealthAfter, const float MaxHealth)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (bM_HasCollapsed || not GetIsValidWallMesh())
	{
		return;
	}
	SetOwnerMaxHealth(MaxHealth);
	const float AllowedArea = GetAllowedRemovedArea(M_MaxOwnerHealth > 0.f ? HealthAfter / M_MaxOwnerHealth : 1.f);
	bool bChanged = false;
	// Newest damage closes first: holes, then the cells they were baked into.
	while (GetRemovedAreaEstimate() > AllowedArea
		&& (not M_Holes.IsEmpty() || not M_CellOrder.IsEmpty() || not M_Breaches.IsEmpty()))
	{
		bChanged = true;
		if (not M_Holes.IsEmpty())
		{
			M_Holes.Pop(EAllowShrinking::No);
			RebuildField();
			continue;
		}
		if (not M_Breaches.IsEmpty())
		{
			M_Breaches.Pop(EAllowShrinking::No);
			RebuildField();
			continue;
		}
		const int32 CellIndex = M_CellOrder.Pop(EAllowShrinking::No);
		M_CellWords[CellIndex / WallHoleMask::CellsPerGridFloat] &= ~(1u << (CellIndex % WallHoleMask::CellsPerGridFloat));
	}
	if (not bChanged)
	{
		return;
	}
	WriteMask();
	if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
	{
		NetNoteHoles(INDEX_NONE, FVector::ZeroVector);
		NetNoteBreach(INDEX_NONE, FVector::ZeroVector);
	}
	// Fully repaired: back to the opaque materials, so an intact wall pays nothing for the mask again.
	if (M_Holes.IsEmpty() && M_CellOrder.IsEmpty() && M_Breaches.IsEmpty())
	{
		RestoreIntactMaterials();
	}
}

void UWallHoleDamageComponent::ClearAllDamage()
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || bM_HasCollapsed || not GetIsValidWallMesh())
	{
		return;
	}
	if (M_Holes.IsEmpty() && M_CellOrder.IsEmpty() && M_Breaches.IsEmpty())
	{
		return;
	}
	M_Holes.Reset();
	M_CellOrder.Reset();
	M_Breaches.Reset();
	FMemory::Memzero(M_CellWords);
	RebuildField();
	WriteMask();
	if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
	{
		NetNoteHoles(INDEX_NONE, FVector::ZeroVector);
		NetNoteBreach(INDEX_NONE, FVector::ZeroVector);
	}
	RestoreIntactMaterials();
}

void UWallHoleDamageComponent::NoteIncomingShot(const FDamageEvent& DamageEvent, const AActor* DamageCauser)
{
	FVector WorldHit;
	FVector ShotDirection;
	bool bIsDirectHit = false;
	if (not WallDamageShared::ResolveHitLocation(DamageEvent, DamageCauser, WorldHit, ShotDirection, bIsDirectHit)
		|| ShotDirection.IsNearlyZero())
	{
		return;
	}
	M_LastShotDirection = ShotDirection;
}

float UWallHoleDamageComponent::Debug_FireTestHit(const FVector WorldLocation, const FVector ShotDirection,
                                                  const float CalibreMm)
{
	if (FRTSNetRole::GetIsConnectedClient(*this) || bM_HasCollapsed || not GetIsValidWallMesh())
	{
		return 0.f;
	}
	M_LastShotDirection = ShotDirection.GetSafeNormal();
	const float Radius = WallDamageShared::ResolveHoleRadiusFromCalibre(HoleSettings, CalibreMm, 0.f);
	// No health cap: the test drives the wall directly.
	const float Removed = ApplyHit(WorldLocation, M_LastShotDirection, Radius, TNumericLimits<float>::Max());
	UE_LOG(LogWallHoleDamage, Display, TEXT("RTS_WALL_HOLES test hit %s calibre=%.0f removed=%.2f m2 holes=%d cells=%d"),
	       *GetNameSafe(GetOwner()), CalibreMm, Removed / WallHoleDamageConstants::SquareCentimetresPerSquareMetre,
	       M_Holes.Num(), GetHiddenCellCount());
	return Removed / WallHoleDamageConstants::SquareCentimetresPerSquareMetre;
}
float UWallHoleDamageComponent::ApplyHit(const FVector& WorldHit, const FVector& ShotDirection, const float HoleRadius,
                                         const float AllowedArea)
{
	EnsureWallShapeIsCurrent();
	PrepareSectionFalls();
	const FTransform MeshTransform = M_WallMesh->GetComponentTransform();
	const FVector MeshSpaceHit = MeshTransform.InverseTransformPosition(WorldHit);
	// Tank breaches already cost health; they do not use up the shell hole budget.
	constexpr bool bIncludeBreaches = false;
	const float AvailableArea = AllowedArea - GetRemovedAreaEstimate(bIncludeBreaches);
	// Splash past the wall reaches nothing.
	if (HoleRadius <= 0.f || AvailableArea <= 0.f
		|| M_MeshBounds.ComputeSquaredDistanceToPoint(MeshSpaceHit) > FMath::Square(HoleRadius))
	{
		return 0.f;
	}
	const float CappedRadius = FMath::Min(HoleRadius, FMath::Sqrt(AvailableArea / UE_PI));
	if (CappedRadius < GridSettings.MinHoleRadius)
	{
		return 0.f;
	}
	// A splash hole sits on the wall's surface nearest the explosion.
	const FVector SurfacePoint = M_MeshBounds.GetClosestPointTo(MeshSpaceHit);
	const FVector HoleCentre = GetOutsetHoleCentre(SurfacePoint, MeshTransform, ShotDirection, CappedRadius);
	// Bounds of open shapes enclose air: a shell bursting on a pit's gun lies inside them but cuts nothing.
	if (not GetDoesHoleTouchWallMesh(HoleCentre, CappedRadius))
	{
		UE_LOG(LogWallHoleDamage, Verbose, TEXT("RTS_WALL_HOLES skip %s: hole sphere clear of the mesh at %s r=%.0f"),
		       *GetNameSafe(GetOwner()), *HoleCentre.ToCompactString(), CappedRadius);
		return 0.f;
	}
	TArray<FWallDebrisPiece> Pieces;
	if (GetIsFieldMode())
	{
		FVector ExitNormal = FVector::ZeroVector;
		float FieldRemoved = CutFieldHole(SurfacePoint, ShotDirection, CappedRadius, Pieces, ExitNormal);
		FieldRemoved += RemoveFieldIslands(&Pieces);
		if (FieldRemoved > 0.f)
		{
			SwapToDamagedMaterials();
			WriteMask();
		}
		WallDamageShared::ThrowDebrisPieces(*GetOwner(), M_LoadedDebrisSystem, DebrisMeshes, Pieces,
		                                    MeshTransform.GetRotation(), WorldHit, ShotDirection, 1.f, ExitNormal);
		DieWhenWhollyFallen();
		return FieldRemoved;
	}
	const FWallHolePieceAnchor Anchor = MakePieceAnchor(SurfacePoint, MeshTransform, ShotDirection);
	const float Removed = CutHole(HoleCentre, CappedRadius, Anchor, Pieces);
	if (Removed > 0.f)
	{
		SwapToDamagedMaterials();
		WriteMask();
	}
	// A capped hole removes nothing new but still chips pieces off its rim.
	const FVector OutwardDirection = Anchor.GetIsSet()
		                                 ? MeshTransform.TransformVectorNoScale(Anchor.Outward).GetSafeNormal()
		                                 : FVector::ZeroVector;
	WallDamageShared::ThrowDebrisPieces(*GetOwner(), M_LoadedDebrisSystem, DebrisMeshes, Pieces,
	                                    MeshTransform.GetRotation(), WorldHit, ShotDirection, 1.f, OutwardDirection);
	return Removed;
}
bool UWallHoleDamageComponent::GetDoesHoleTouchWallMesh(const FVector& MeshSpaceCentre, const float Radius) const
{
	// Without query collision there is nothing to test against; such meshes keep every hole.
	if (not M_WallMesh->IsQueryCollisionEnabled())
	{
		return true;
	}
	const FBodyInstance* const BodyInstance = M_WallMesh->GetBodyInstance();
	if (BodyInstance == nullptr)
	{
		return true;
	}
	const FTransform MeshTransform = M_WallMesh->GetComponentTransform();
	const FVector WorldCentre = MeshTransform.TransformPosition(MeshSpaceCentre);
	const float WorldRadius = Radius * static_cast<float>(MeshTransform.GetMaximumAxisScale());
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(WorldRadius);
	constexpr bool bTestComplexCollision = true;
	// Simple shapes first (hulls, or the trimesh of complex-as-simple meshes); meshes with only complex collision
	// still get their holes through the triangle test.
	return BodyInstance->OverlapTest(WorldCentre, FQuat::Identity, Sphere)
		|| BodyInstance->OverlapTest(WorldCentre, FQuat::Identity, Sphere, nullptr, bTestComplexCollision);
}
FVector UWallHoleDamageComponent::GetOutsetHoleCentre(const FVector& SurfacePoint, const FTransform& MeshTransform,
                                                     const FVector& ShotDirection, const float Radius) const
{
	if (GridSettings.HoleCentreOutsetShare <= 0.f || ShotDirection.IsNearlyZero())
	{
		return SurfacePoint;
	}
	const FVector MeshSpaceShotDirection = MeshTransform.InverseTransformVectorNoScale(ShotDirection).GetSafeNormal();
	return SurfacePoint - MeshSpaceShotDirection * Radius * GridSettings.HoleCentreOutsetShare;
}
FWallHolePieceAnchor UWallHoleDamageComponent::MakePieceAnchor(const FVector& SurfacePoint,
                                                               const FTransform& MeshTransform,
                                                               const FVector& ShotDirection) const
{
	FWallHolePieceAnchor Anchor;
	if (GetHasGrid())
	{
		return Anchor;
	}
	// Out of the shape: away from its vertical axis, and back toward the shooter.
	FVector Radial = SurfacePoint - M_MeshBounds.GetCenter();
	Radial.Z = 0.0;
	Radial = Radial.GetSafeNormal();
	const FVector TowardShooter = -MeshTransform.InverseTransformVectorNoScale(ShotDirection).GetSafeNormal();
	FVector Outward = (Radial + TowardShooter).GetSafeNormal();
	if (Outward.IsNearlyZero())
	{
		Outward = TowardShooter.IsNearlyZero() ? Radial : TowardShooter;
	}
	Anchor.SurfacePoint = SurfacePoint;
	Anchor.Outward = Outward.IsNearlyZero() ? FVector::UpVector : Outward;
	return Anchor;
}
float UWallHoleDamageComponent::CutHole(const FVector& MeshPoint, const float Radius, const FWallHolePieceAnchor& Anchor,
                                        TArray<FWallDebrisPiece>& OutPieces)
{
	using namespace WallHoleDamageConstants;
	const float CellBreakRadius = GridSettings.CellSize * GridSettings.CellBreakRadiusShare;
	// A hit inside an existing hole widens it instead of taking a slot.
	for (FWallHole& Hole : M_Holes)
	{
		const float Distance = static_cast<float>(FVector::Distance(MeshPoint, Hole.Centre));
		if (Distance >= Hole.Radius)
		{
			continue;
		}
		const float OldRadius = Hole.Radius;
		const float NewRadius = FMath::Min(HoleSettings.MaxHoleRadius,
		                                   FMath::Max3(OldRadius, Distance + Radius * GridSettings.GrowRadiusShare,
		                                               OldRadius + Radius * MinGrowShareOfHit));
		if (NewRadius < OldRadius + MinRadiusGain)
		{
			AddHolePieces(Hole.Centre, OldRadius * CappedRimInnerShare, OldRadius, Anchor, OutPieces);
			return 0.f;
		}
		Hole.Radius = NewRadius;
		AddHolePieces(Hole.Centre, OldRadius, NewRadius, Anchor, OutPieces);
		float Removed = UE_PI * (FMath::Square(NewRadius) - FMath::Square(OldRadius));
		if (GetHasGrid() && NewRadius >= CellBreakRadius)
		{
			Removed += HideCell(GetCellIndexAt(Hole.Centre), OutPieces);
		}
		if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
		{
			NetNoteHoles(int32(&Hole - M_Holes.GetData()), M_LastShotDirection);
		}
		return Removed;
	}
	float Removed = 0.f;
	const bool bReplaced = M_Holes.Num() >= WallHoleMask::MaxHoles;
	if (bReplaced)
	{
		Removed += FreeOldestSlot(OutPieces);
	}
	FWallHole& NewHole = M_Holes.AddDefaulted_GetRef();
	NewHole.Centre = MeshPoint;
	NewHole.Radius = Radius;
	AddHolePieces(MeshPoint, 0.f, Radius, Anchor, OutPieces);
	Removed += UE_PI * FMath::Square(Radius);
	// A big shell takes out the whole cell it hit, not only a round hole.
	if (GetHasGrid() && Radius >= CellBreakRadius)
	{
		Removed += HideCell(GetCellIndexAt(MeshPoint), OutPieces);
	}
	if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
	{
		NetNoteHoles(M_Holes.Num() - 1, M_LastShotDirection, bReplaced);
	}
	return Removed;
}
float UWallHoleDamageComponent::FreeOldestSlot(TArray<FWallDebrisPiece>& OutPieces)
{
	if (GetHasGrid())
	{
		return BakeOldestHoleIntoCells(OutPieces);
	}
	MergeOldestHoleIntoNearest();
	return 0.f;
}
float UWallHoleDamageComponent::BakeOldestHoleIntoCells(TArray<FWallDebrisPiece>& OutPieces)
{
	if (M_Holes.IsEmpty())
	{
		return 0.f;
	}
	// The oldest hole gives up its slot: it becomes the cells it covers, so the wall keeps the damage.
	const FWallHole Oldest = M_Holes[0];
	const FVector2D OldestOnGrid = GetGridPoint(Oldest.Centre);
	const float Reach = Oldest.Radius + GridSettings.CellSize * GridSettings.BakeReachShare;
	float Removed = HideCell(GetCellIndexAt(Oldest.Centre), OutPieces);
	for (int32 CellIndex = 0; CellIndex < M_Columns * M_Rows; ++CellIndex)
	{
		FVector2D CellMin;
		FVector2D CellMax;
		GetCellRect(CellIndex, CellMin, CellMax);
		if (FVector2D::Distance((CellMin + CellMax) * 0.5, OldestOnGrid) <= Reach)
		{
			Removed += HideCell(CellIndex, OutPieces);
		}
	}
	M_Holes.RemoveAt(0);
	return Removed;
}
void UWallHoleDamageComponent::MergeOldestHoleIntoNearest()
{
	if (M_Holes.Num() < 2)
	{
		return;
	}
	// No grid to bake into: the oldest hole joins its nearest neighbour as one sphere around both.
	const FWallHole Oldest = M_Holes[0];
	int32 NearestIndex = 1;
	for (int32 HoleIndex = 2; HoleIndex < M_Holes.Num(); ++HoleIndex)
	{
		if (FVector::DistSquared(M_Holes[HoleIndex].Centre, Oldest.Centre)
			< FVector::DistSquared(M_Holes[NearestIndex].Centre, Oldest.Centre))
		{
			NearestIndex = HoleIndex;
		}
	}
	FWallHole& Nearest = M_Holes[NearestIndex];
	const float Distance = static_cast<float>(FVector::Distance(Nearest.Centre, Oldest.Centre));
	const float EnclosingRadius = FMath::Max3(Oldest.Radius, Nearest.Radius,
	                                          (Distance + Oldest.Radius + Nearest.Radius) * 0.5f);
	const float NewRadius = FMath::Min(EnclosingRadius, HoleSettings.MaxHoleRadius);
	if (Distance > UE_KINDA_SMALL_NUMBER && NewRadius > Nearest.Radius)
	{
		const FVector TowardOldest = (Oldest.Centre - Nearest.Centre) / Distance;
		Nearest.Centre += TowardOldest * FMath::Min(Distance, NewRadius - Nearest.Radius);
	}
	Nearest.Radius = FMath::Max(Nearest.Radius, NewRadius);
	M_Holes.RemoveAt(0);
}
float UWallHoleDamageComponent::HideCell(const int32 CellIndex, TArray<FWallDebrisPiece>& OutPieces)
{
	if (CellIndex < 0 || CellIndex >= M_Columns * M_Rows || GetIsCellHidden(CellIndex))
	{
		return 0.f;
	}
	FVector2D CellMin;
	FVector2D CellMax;
	GetCellRect(CellIndex, CellMin, CellMax);
	const float CellArea = static_cast<float>((CellMax.X - CellMin.X) * (CellMax.Y - CellMin.Y));
	// Debris only for the parts of the cell that were still standing.
	constexpr int32 PiecesPerSide = WallHoleDamageConstants::CellPiecesPerSide;
	for (int32 SampleIndex = 0; SampleIndex < PiecesPerSide * PiecesPerSide; ++SampleIndex)
	{
		const double U = (SampleIndex % PiecesPerSide + 0.5) / PiecesPerSide;
		const double V = (SampleIndex / PiecesPerSide + 0.5) / PiecesPerSide;
		const FVector Sample = GetMeshPointFromGrid(FVector2D(FMath::Lerp(CellMin.X, CellMax.X, U),
		                                                      FMath::Lerp(CellMin.Y, CellMax.Y, V)));
		if (not GetIsMeshPointRemoved(Sample))
		{
			AddPiece(Sample, CellArea / (PiecesPerSide * PiecesPerSide), OutPieces);
		}
	}
	M_CellWords[CellIndex / WallHoleMask::CellsPerGridFloat] |= 1u << (CellIndex % WallHoleMask::CellsPerGridFloat);
	M_CellOrder.Add(CellIndex);
	return CellArea;
}
void UWallHoleDamageComponent::AddHolePieces(const FVector& Centre, const float InnerRadius, const float OuterRadius,
                                             const FWallHolePieceAnchor& Anchor,
                                             TArray<FWallDebrisPiece>& OutPieces) const
{
	using namespace WallHoleDamageConstants;
	const float RingArea = UE_PI * (FMath::Square(OuterRadius) - FMath::Square(InnerRadius));
	const int32 PieceCount = FMath::Clamp(FMath::RoundToInt32(RingArea / FMath::Max(GridSettings.AreaPerDebrisPiece, 1.f)),
	                                      1, GridSettings.MaxPiecesPerHit);
	for (int32 PieceIndex = 0; PieceIndex < PieceCount; ++PieceIndex)
	{
		AddPiece(GetHolePieceStart(Centre, InnerRadius, OuterRadius, Anchor), RingArea / PieceCount, OutPieces);
	}
}
FVector UWallHoleDamageComponent::GetHolePieceStart(const FVector& Centre, const float InnerRadius,
                                                    const float OuterRadius, const FWallHolePieceAnchor& Anchor) const
{
	using namespace WallHoleDamageConstants;
	if (Anchor.GetIsSet())
	{
		// On the struck surface around the hit, just outside it, so the piece is seen leaving the shape.
		const FVector Tangent = FVector::VectorPlaneProject(FMath::VRand(), Anchor.Outward).GetSafeNormal();
		return Anchor.SurfacePoint + Tangent * FMath::FRandRange(0.f, OuterRadius * AnchoredPieceSpreadShare)
			+ Anchor.Outward * AnchoredPieceSurfaceOffset;
	}
	// Somewhere in the removed shell, kept inside the wall's bounds.
	const float Distance = FMath::Sqrt(FMath::FRandRange(FMath::Square(InnerRadius), FMath::Square(OuterRadius)));
	return M_MeshBounds.GetClosestPointTo(Centre + FMath::VRand() * Distance);
}
void UWallHoleDamageComponent::AddPiece(const FVector& MeshPoint, const float PieceArea,
                                        TArray<FWallDebrisPiece>& OutPieces) const
{
	using namespace WallHoleDamageConstants;
	if (DebrisMeshes.IsEmpty() || M_DebrisMeshAreas.Num() != DebrisMeshes.Num())
	{
		return;
	}
	const FTransform MeshTransform = M_WallMesh->GetComponentTransform();
	FWallDebrisPiece& Piece = OutPieces.AddDefaulted_GetRef();
	Piece.MeshIndex = FMath::RandRange(0, DebrisMeshes.Num() - 1);
	Piece.WorldCentre = MeshTransform.TransformPosition(MeshPoint);
	const float MeshArea = FMath::Max(M_DebrisMeshAreas[Piece.MeshIndex], 1.f);
	const float Scale = FMath::Sqrt(PieceArea / MeshArea) * FMath::FRandRange(MinPieceScaleJitter, MaxPieceScaleJitter);
	Piece.Scale = FMath::Clamp(Scale, MinPieceScale, MaxPieceScale) * static_cast<float>(MeshTransform.GetMaximumAxisScale());
}
FVector2D UWallHoleDamageComponent::GetGridPoint(const FVector& MeshPoint) const
{
	const double Along = GridSettings.GridAxis == EWallHoleGridAxis::AlongY ? MeshPoint.Y : MeshPoint.X;
	return FVector2D(Along, MeshPoint.Z);
}
FVector UWallHoleDamageComponent::GetMeshPointFromGrid(const FVector2D& GridPoint) const
{
	const FVector Centre = M_MeshBounds.GetCenter();
	return GridSettings.GridAxis == EWallHoleGridAxis::AlongY
		       ? FVector(Centre.X, GridPoint.X, GridPoint.Y)
		       : FVector(GridPoint.X, Centre.Y, GridPoint.Y);
}
int32 UWallHoleDamageComponent::GetCellIndexAt(const FVector& MeshPoint) const
{
	const FVector2D GridPoint = GetGridPoint(MeshPoint);
	const FVector2D GridMin = GetGridPoint(M_MeshBounds.Min);
	const int32 Column = FMath::Clamp(FMath::FloorToInt32((GridPoint.X - GridMin.X) / GridSettings.CellSize),
	                                  0, M_Columns - 1);
	const int32 Row = FMath::Clamp(FMath::FloorToInt32((GridPoint.Y - GridMin.Y) / GridSettings.CellSize),
	                               0, M_Rows - 1);
	return Column + Row * M_Columns;
}
void UWallHoleDamageComponent::GetCellRect(const int32 CellIndex, FVector2D& OutMin, FVector2D& OutMax) const
{
	const int32 Column = CellIndex % M_Columns;
	const int32 Row = CellIndex / M_Columns;
	const FVector2D GridMin = GetGridPoint(M_MeshBounds.Min);
	const FVector2D GridMax = GetGridPoint(M_MeshBounds.Max);
	OutMin = GridMin + FVector2D(Column, Row) * GridSettings.CellSize;
	OutMax.X = Column == M_Columns - 1 ? GridMax.X : OutMin.X + GridSettings.CellSize;
	OutMax.Y = Row == M_Rows - 1 ? GridMax.Y : OutMin.Y + GridSettings.CellSize;
}
bool UWallHoleDamageComponent::GetIsCellHidden(const int32 CellIndex) const
{
	return (M_CellWords[CellIndex / WallHoleMask::CellsPerGridFloat]
		& (1u << (CellIndex % WallHoleMask::CellsPerGridFloat))) != 0;
}
int32 UWallHoleDamageComponent::GetHiddenCellCount() const
{
	int32 Count = 0;
	for (const uint32 Word : M_CellWords)
	{
		Count += FMath::CountBits(Word);
	}
	return Count;
}

bool UWallHoleDamageComponent::GetIsMeshPointRemoved(const FVector& MeshPoint) const
{
	if (GetIsFieldMode())
	{
		float U = 0.f;
		float Offset = 0.f;
		M_Field.ProjectToPath(MeshPoint, U, Offset);
		return M_Field.GetIsRemoved(U, static_cast<float>(MeshPoint.Z), Offset >= 0.f);
	}
	if (GetHasGrid() && GetIsCellHidden(GetCellIndexAt(MeshPoint)))
	{
		return true;
	}
	for (const FWallHole& Hole : M_Holes)
	{
		if (FVector::DistSquared(MeshPoint, Hole.Centre) < FMath::Square(Hole.Radius))
		{
			return true;
		}
	}
	return false;
}

bool UWallHoleDamageComponent::GetFlatWallFaceAt(const FVector& MeshPoint, FVector& OutMeshFaceNormal,
                                                 float& OutThickness, float& OutCentreOffset) const
{
	if (GetIsFieldMode())
	{
		if (not M_Field.GetIsInitialised())
		{
			return false;
		}
		float U = 0.f;
		M_Field.ProjectToPath(MeshPoint, U, OutCentreOffset);
		(void)M_Field.GetMeshPoint(U, static_cast<float>(MeshPoint.Z), 0.f, OutMeshFaceNormal);
		OutThickness = M_Field.GetThickness();
		return OutThickness > 0.f;
	}
	if (not GetHasGrid() || not M_MeshBounds.IsValid)
	{
		return false;
	}
	// The grid runs along one axis: the wall faces the other horizontal one.
	const bool bRunsAlongY = GridSettings.GridAxis == EWallHoleGridAxis::AlongY;
	OutMeshFaceNormal = bRunsAlongY ? FVector::XAxisVector : FVector::YAxisVector;
	const FVector Size = M_MeshBounds.GetSize();
	OutThickness = static_cast<float>(bRunsAlongY ? Size.X : Size.Y);
	OutCentreOffset = static_cast<float>(FVector::DotProduct(MeshPoint - M_MeshBounds.GetCenter(), OutMeshFaceNormal));
	return OutThickness > 0.f;
}

bool UWallHoleDamageComponent::GetIsOpenThroughAt(const FVector& WorldPoint, const FVector& WorldDirection) const
{
	using namespace WallHoleDamageConstants;
	if (not bLetShellsPassThrough || not IsValid(M_WallMesh))
	{
		return false;
	}
	// Nothing is left standing to stop the shell.
	if (bM_HasCollapsed)
	{
		return true;
	}
	const FTransform MeshTransform = M_WallMesh->GetComponentTransform();
	const FVector MeshPoint = MeshTransform.InverseTransformPosition(WorldPoint);
	const FVector MeshDirection = MeshTransform.InverseTransformVector(WorldDirection).GetSafeNormal();
	FVector FaceNormal;
	float Thickness = 0.f;
	float CentreOffset = 0.f;
	if (MeshDirection.IsNearlyZero() || not GetFlatWallFaceAt(MeshPoint, FaceNormal, Thickness, CentreOffset))
	{
		return false;
	}
	const float DirectionAlongNormal = static_cast<float>(FVector::DotProduct(MeshDirection, FaceNormal));
	if (FMath::Abs(DirectionAlongNormal) < MinPassThroughNormalCos)
	{
		return false;
	}
	// Where the shell's path is inside each face, measured from the centre plane: the collision may be thicker than
	// the wall the mask draws (sandbags), so the hit point itself does not tell which face it is on.
	const float FaceSampleOffset = Thickness * 0.5f * PassThroughFaceSampleShare;
	for (const float SampleOffset : {FaceSampleOffset, -FaceSampleOffset})
	{
		const float AlongPath = (SampleOffset - CentreOffset) / DirectionAlongNormal;
		if (not GetIsMeshPointRemoved(MeshPoint + MeshDirection * AlongPath))
		{
			return false;
		}
	}
	return not GetDoesPathCrossOtherLeg(MeshPoint, MeshDirection);
}

bool UWallHoleDamageComponent::GetDoesPathCrossOtherLeg(const FVector& MeshPoint, const FVector& MeshDirection) const
{
	if (not GetIsFieldMode() || M_Field.GetSegmentCount() < 2)
	{
		return false;
	}
	const FVector2D Point(MeshPoint.X, MeshPoint.Y);
	const FVector2D Direction(MeshDirection.X, MeshDirection.Y);
	// The struck leg: the segment nearest the hit (same rule as ProjectToPath).
	int32 StruckSegment = 0;
	double BestDistanceSquared = TNumericLimits<double>::Max();
	for (int32 SegmentIndex = 0; SegmentIndex < M_Field.GetSegmentCount(); ++SegmentIndex)
	{
		FVector2D Start;
		FVector2D End;
		float UStart = 0.f;
		float UEnd = 0.f;
		M_Field.GetSegment(SegmentIndex, Start, End, UStart, UEnd);
		const FVector2D Closest = FMath::ClosestPointOnSegment2D(Point, Start, End);
		const double DistanceSquared = FVector2D::DistSquared(Point, Closest);
		if (DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			StruckSegment = SegmentIndex;
		}
	}
	for (int32 SegmentIndex = 0; SegmentIndex < M_Field.GetSegmentCount(); ++SegmentIndex)
	{
		if (SegmentIndex == StruckSegment)
		{
			continue;
		}
		FVector2D Start;
		FVector2D End;
		float UStart = 0.f;
		float UEnd = 0.f;
		M_Field.GetSegment(SegmentIndex, Start, End, UStart, UEnd);
		const FVector2D Leg = End - Start;
		const double Denominator = FVector2D::CrossProduct(Direction, Leg);
		if (FMath::Abs(Denominator) < UE_KINDA_SMALL_NUMBER)
		{
			continue;
		}
		// Point + Direction * AlongPath = Start + Leg * AlongLeg.
		const FVector2D ToStart = Start - Point;
		const double AlongPath = FVector2D::CrossProduct(ToStart, Leg) / Denominator;
		const double AlongLeg = FVector2D::CrossProduct(ToStart, Direction) / Denominator;
		const double CrossingZ = MeshPoint.Z + MeshDirection.Z * AlongPath;
		if (AlongPath > 0.0 && AlongLeg >= 0.0 && AlongLeg <= 1.0
			&& CrossingZ >= M_Field.GetZMin() && CrossingZ <= M_Field.GetZMax())
		{
			return true;
		}
	}
	return false;
}

float UWallHoleDamageComponent::GetRemovedAreaEstimate(const bool bIncludeBreaches) const
{
	// The field counts what is really gone: overlapping holes and breaches are not counted twice.
	if (GetIsFieldMode() && M_Field.GetIsInitialised())
	{
		return M_Field.GetRemovedArea(bIncludeBreaches);
	}
	float Area = 0.f;
	for (const int32 CellIndex : M_CellOrder)
	{
		FVector2D CellMin;
		FVector2D CellMax;
		GetCellRect(CellIndex, CellMin, CellMax);
		Area += static_cast<float>((CellMax.X - CellMin.X) * (CellMax.Y - CellMin.Y));
	}
	for (const FWallHole& Hole : M_Holes)
	{
		Area += UE_PI * FMath::Square(Hole.Radius);
	}
	return Area;
}

float UWallHoleDamageComponent::GetFaceArea() const
{
	if (GetIsFieldMode() && M_Field.GetIsInitialised())
	{
		return M_Field.GetFaceArea();
	}
	const FVector Size = M_MeshBounds.GetSize();
	if (GridSettings.GridAxis == EWallHoleGridAxis::AlongX)
	{
		return static_cast<float>(Size.X * Size.Z);
	}
	if (GridSettings.GridAxis == EWallHoleGridAxis::AlongY)
	{
		return static_cast<float>(Size.Y * Size.Z);
	}
	// A tower or block: one side of each axis.
	return static_cast<float>((Size.X + Size.Y) * Size.Z);
}

float UWallHoleDamageComponent::GetAllowedRemovedArea(const float HealthFractionAfter) const
{
	const float LostHealth01 = 1.f - FMath::Clamp(HealthFractionAfter, 0.f, 1.f);
	return LostHealth01 * HoleSettings.MaxHiddenShareWhileAlive * GetFaceArea();
}

void UWallHoleDamageComponent::WriteMask()
{
	using namespace WallHoleMask;
	if (not GetIsValidWallMesh())
	{
		return;
	}
	if (GetIsFieldMode())
	{
		// The texture exists once the first damage swapped the field materials in; an intact wall has none.
		if (IsValid(M_FieldTexture))
		{
			M_Field.Upload(M_FieldTexture);
		}
		OnFieldChanged.Broadcast();
		return;
	}
	for (int32 Word = 0; Word < MaxGridFloats; ++Word)
	{
		M_WallMesh->SetCustomPrimitiveDataFloat(FirstGridPrimitiveDataIndex + Word, static_cast<float>(M_CellWords[Word]));
	}
	for (int32 HoleIndex = 0; HoleIndex < MaxHoles; ++HoleIndex)
	{
		const bool bIsUsed = M_Holes.IsValidIndex(HoleIndex);
		const FVector Centre = bIsUsed ? M_Holes[HoleIndex].Centre : FVector::ZeroVector;
		const int32 First = FirstHolePrimitiveDataIndex + HoleIndex * FloatsPerHole;
		M_WallMesh->SetCustomPrimitiveDataFloat(First, static_cast<float>(Centre.X));
		M_WallMesh->SetCustomPrimitiveDataFloat(First + 1, static_cast<float>(Centre.Y));
		M_WallMesh->SetCustomPrimitiveDataFloat(First + 2, static_cast<float>(Centre.Z));
		// Radius 0 switches the slot off in the material.
		M_WallMesh->SetCustomPrimitiveDataFloat(First + 3, bIsUsed ? M_Holes[HoleIndex].Radius : 0.f);
	}
}

void UWallHoleDamageComponent::SwapToDamagedMaterials()
{
	// Intact walls keep their opaque materials; masked surfaces lose early-Z in the depth and shadow passes.
	// Checked on every hole, not once: building expansions put their own materials back when construction or
	// unpacking finishes.
	if (not GetIsValidWallMesh() || (MayShowHoles.IsBound() && not MayShowHoles.Execute()))
	{
		return;
	}
	if (GetIsFieldMode())
	{
		SwapToFieldMaterials();
		return;
	}
	M_IntactMaterials.SetNum(FMath::Max(M_IntactMaterials.Num(), DamagedMaterials.Num()));
	for (int32 SlotIndex = 0; SlotIndex < DamagedMaterials.Num(); ++SlotIndex)
	{
		UMaterialInterface* const Damaged = DamagedMaterials[SlotIndex];
		if (IsValid(Damaged) && M_WallMesh->GetMaterial(SlotIndex) != Damaged)
		{
			M_IntactMaterials[SlotIndex] = M_WallMesh->GetMaterial(SlotIndex);
			M_WallMesh->SetMaterial(SlotIndex, Damaged);
		}
	}
}

void UWallHoleDamageComponent::ShowHoles()
{
	if (not bM_HasCollapsed && GetHoleCount() + GetBreachCount() > 0)
	{
		SwapToDamagedMaterials();
	}
}

void UWallHoleDamageComponent::RestoreIntactMaterials()
{
	if (not GetIsValidWallMesh())
	{
		return;
	}
	for (int32 SlotIndex = 0; SlotIndex < M_IntactMaterials.Num(); ++SlotIndex)
	{
		UMaterialInterface* const Intact = M_IntactMaterials[SlotIndex];
		const UMaterialInterface* const ShownDamaged = GetIsFieldMode()
			                                                ? (M_FieldMaterials.IsValidIndex(SlotIndex)
				                                                   ? M_FieldMaterials[SlotIndex].Get()
				                                                   : nullptr)
			                                                : (DamagedMaterials.IsValidIndex(SlotIndex)
				                                                   ? DamagedMaterials[SlotIndex].Get()
				                                                   : nullptr);
		const bool bShowsDamaged = ShownDamaged != nullptr && M_WallMesh->GetMaterial(SlotIndex) == ShownDamaged;
		// A slot the owner re-skinned since (construction, unpacking) keeps its new material.
		if (IsValid(Intact) && bShowsDamaged)
		{
			M_WallMesh->SetMaterial(SlotIndex, Intact);
		}
	}
	M_IntactMaterials.Reset();
}

void UWallHoleDamageComponent::GetCollapseSampleBoxes(TArray<FBox>& OutBoxes, TArray<float>& OutWeights) const
{
	OutBoxes.Reset();
	OutWeights.Reset();
	const UStaticMesh* const Mesh = M_WallMesh->GetStaticMesh();
	const UBodySetup* const BodySetup = IsValid(Mesh) ? Mesh->GetBodySetup() : nullptr;
	if (IsValid(BodySetup))
	{
		for (const FKBoxElem& BoxElem : BodySetup->AggGeom.BoxElems)
		{
			OutBoxes.Add(BoxElem.CalcAABB(FTransform::Identity, 1.f));
		}
		for (const FKConvexElem& ConvexElem : BodySetup->AggGeom.ConvexElems)
		{
			OutBoxes.Add(ConvexElem.ElemBox);
		}
	}
	// Only boxes inside the render bounds; none at all means the bounds themselves.
	OutBoxes.RemoveAll([this](const FBox& Box) { return not Box.IsValid || not Box.Intersect(M_MeshBounds); });
	if (OutBoxes.IsEmpty())
	{
		OutBoxes.Add(M_MeshBounds);
	}
	for (FBox& Box : OutBoxes)
	{
		Box = Box.Overlap(M_MeshBounds);
		const FVector Size = Box.GetSize();
		OutWeights.Add(static_cast<float>(FMath::Max((Size.X + Size.Y) * Size.Z, 1.0)));
	}
}

bool UWallHoleDamageComponent::GetIsOwnerInTransition() const
{
	if (const ANomadicVehicle* const NomadicOwner = Cast<ANomadicVehicle>(GetOwner()))
	{
		return NomadicOwner->GetNomadicStatus() != ENomadStatus::Building;
	}
	const ABuildingExpansion* const BuildingOwner = Cast<ABuildingExpansion>(GetOwner());
	if (not IsValid(BuildingOwner))
	{
		return false;
	}
	// These states show construction or placement materials and meshes; holes would replace them. Placed expansions
	// that never ran construction keep their other states and do get holes.
	switch (BuildingOwner->GetBuildingExpansionStatus())
	{
	case EBuildingExpansionStatus::BXS_LookingForPlacement:
	case EBuildingExpansionStatus::BXS_BeingBuild:
	case EBuildingExpansionStatus::BXS_BeingPackedUp:
	case EBuildingExpansionStatus::BXS_LookingForUnpackingLocation:
	case EBuildingExpansionStatus::BXS_BeingUnpacked:
		return true;
	default:
		return false;
	}
}

void UWallHoleDamageComponent::OnDestructibleOwnerDied()
{
	CollapseIntoPieces(true);
}

void UWallHoleDamageComponent::OnDestructibleOwnerDied_KeepOwnDeath()
{
	// The breach component may have been told first; it falls once.
	if (FallOnOwnerDeath() || bM_KeepDamageOnOwnerDeath)
	{
		return;
	}
	PlaySlotWallCollapse();
	RestoreIntactMaterials();
}

void UWallHoleDamageComponent::OnBuildingOwnerDied()
{
	CollapseIntoPieces(false);
}

void UWallHoleDamageComponent::OnNomadicOwnerDied()
{
	const ANomadicVehicle* const NomadicOwner = Cast<ANomadicVehicle>(GetOwner());
	if (not IsValid(NomadicOwner) || NomadicOwner->GetIsBeingSold() || GetIsOwnerInTransition())
	{
		return;
	}
	CollapseIntoPieces(false);
}

void UWallHoleDamageComponent::CollapseIntoPieces(const bool bHideAndDestroyOwner)
{
	using namespace WallHoleDamageConstants;
	if (bM_HasCollapsed || not GetIsValidWallMesh())
	{
		return;
	}
	bM_HasCollapsed = true;
	EnsureWallShapeIsCurrent();
	const float Spacing = FMath::Max(GridSettings.CollapsePieceSpacing, 1.f);
	const int32 PieceBudget = FMath::Clamp(FMath::RoundToInt32(GetFaceArea() / FMath::Square(Spacing)), 1,
	                                       FMath::Max(GridSettings.MaxCollapsePieces, 1));
	const float PieceArea = GetFaceArea() / PieceBudget;
	TArray<FWallDebrisPiece> Pieces;
	TArray<FBox> SampleBoxes;
	TArray<float> SampleWeights;
	if (GetIsFieldMode())
	{
		AddFieldCollapsePieces(PieceBudget, PieceArea, Pieces);
	}
	GetCollapseSampleBoxes(SampleBoxes, SampleWeights);
	float TotalWeight = 0.f;
	for (const float Weight : SampleWeights)
	{
		TotalWeight += Weight;
	}
	const int32 BoxSampleCount = GetIsFieldMode() ? 0 : PieceBudget;
	for (int32 SampleIndex = 0; SampleIndex < BoxSampleCount; ++SampleIndex)
	{
		// Walls: a jittered spread over the face; other shapes: inside a collision element, by its side area.
		float Pick = FMath::FRand() * TotalWeight;
		int32 BoxIndex = 0;
		while (BoxIndex < SampleBoxes.Num() - 1 && Pick > SampleWeights[BoxIndex])
		{
			Pick -= SampleWeights[BoxIndex];
			++BoxIndex;
		}
		const FBox& Box = SampleBoxes[BoxIndex];
		const FVector Random(FMath::FRand(), FMath::FRand(), FMath::FRand());
		FVector Sample = Box.Min + Random * Box.GetSize();
		if (GetHasGrid())
		{
			const FVector2D GridMin = GetGridPoint(M_MeshBounds.Min);
			const FVector2D GridSize = GetGridPoint(M_MeshBounds.Max) - GridMin;
			const int32 Columns = FMath::Max(1, FMath::RoundToInt32(FMath::Sqrt(PieceBudget * GridSize.X / FMath::Max(GridSize.Y, 1.0))));
			const int32 Rows = FMath::Max(1, FMath::DivideAndRoundUp(PieceBudget, Columns));
			const float Jitter = Spacing * CollapseJitterShare;
			Sample = GetMeshPointFromGrid(GridMin + FVector2D(
				(SampleIndex % Columns + 0.5) * GridSize.X / Columns + FMath::FRandRange(-Jitter, Jitter),
				(SampleIndex / Columns % Rows + 0.5) * GridSize.Y / Rows + FMath::FRandRange(-Jitter, Jitter)));
		}
		if (not GetIsMeshPointRemoved(Sample))
		{
			AddPiece(Sample, PieceArea, Pieces);
		}
	}
	const FTransform MeshTransform = M_WallMesh->GetComponentTransform();
	const FVector Centre = M_WallMesh->Bounds.Origin;
	WallDamageShared::ThrowDebrisPieces(*GetOwner(), M_LoadedDebrisSystem, DebrisMeshes, Pieces,
	                                    MeshTransform.GetRotation(), Centre, M_LastShotDirection,
	                                    CollapseSettings.DeathSpeedScale);
	UE_LOG(LogWallHoleDamage, Display, TEXT("RTS_WALL_HOLES collapse %s threw=%d hide=%d"), *GetNameSafe(GetOwner()),
	       Pieces.Num(), bHideAndDestroyOwner ? 1 : 0);
	if (not bHideAndDestroyOwner)
	{
		return;
	}
	// Nothing of the wall is left to draw or to hit.
	M_WallMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_WallMesh->SetVisibility(false, false);
	WallDamageShared::PlayCollapseSound(*GetOwner(), CollapseSettings, Centre);
	GetOwner()->SetLifeSpan(FMath::Max(CollapseSettings.DestroyOwnerDelaySeconds, UE_KINDA_SMALL_NUMBER));
}

// ---------------------------------------------------------------------------------------------------------------------
// Field mode: any number of holes and tank breaches in a CPU-written texture of the unrolled wall (WallHoleField.h).
// ---------------------------------------------------------------------------------------------------------------------

bool UWallHoleDamageComponent::GetIsWorldPointInBreach(const FVector& WorldPoint) const
{
	if (not GetIsFieldMode() || M_Breaches.IsEmpty() || not M_Field.GetIsInitialised() || not IsValid(M_WallMesh))
	{
		return false;
	}
	float U = 0.f;
	float Offset = 0.f;
	const FVector MeshPoint = M_WallMesh->GetComponentTransform().InverseTransformPosition(WorldPoint);
	M_Field.ProjectToPath(MeshPoint, U, Offset);
	return M_Field.GetIsInBreach(U, static_cast<float>(MeshPoint.Z));
}

float UWallHoleDamageComponent::GetRemovedFaceShare() const
{
	const float FaceArea = GetFaceArea();
	return FaceArea > 0.f ? FMath::Clamp(GetRemovedAreaEstimate() / FaceArea, 0.f, 1.f) : 0.f;
}

void UWallHoleDamageComponent::InitField()
{
	const FVector Size = M_MeshBounds.GetSize();
	const FVector Centre = M_MeshBounds.GetCenter();
	TArray<FVector2D> PathPoints = FieldSettings.WallPathPoints;
	// No authored centre line: a straight wall along the long side of its bounds.
	if (PathPoints.Num() < 2)
	{
		PathPoints.Reset();
		const bool bRunsAlongX = Size.X >= Size.Y;
		PathPoints.Add(bRunsAlongX ? FVector2D(M_MeshBounds.Min.X, Centre.Y) : FVector2D(Centre.X, M_MeshBounds.Min.Y));
		PathPoints.Add(bRunsAlongX ? FVector2D(M_MeshBounds.Max.X, Centre.Y) : FVector2D(Centre.X, M_MeshBounds.Max.Y));
	}
	const float Thickness = FieldSettings.WallThickness > 0.f
		                        ? FieldSettings.WallThickness
		                        : static_cast<float>(FMath::Min(Size.X, Size.Y));
	M_Field.Init(PathPoints, Thickness, static_cast<float>(M_MeshBounds.Min.Z), static_cast<float>(M_MeshBounds.Max.Z),
	             FieldSettings.TexelSize, FieldSettings.MaxTexels);
	M_Field.SetMasonry(nullptr);
	bM_KnowsMasonry = false;
	bM_HasFallenSections = false;
}

float UWallHoleDamageComponent::CutFieldHole(const FVector& MeshSurfacePoint, const FVector& ShotDirection,
                                             const float Radius, TArray<FWallDebrisPiece>& OutPieces,
                                             FVector& OutExitNormal)
{
	using namespace WallHoleDamageConstants;
	float U = 0.f;
	float Offset = 0.f;
	M_Field.ProjectToPath(MeshSurfacePoint, U, Offset);
	const float Z = static_cast<float>(MeshSurfacePoint.Z);
	OutExitNormal = GetFieldExitNormal(U, ShotDirection);
	// The struck face: the side of the centre line the hit lies on, else the side the shell came from.
	bool bIsFrontSide = Offset >= 0.f;
	if (FMath::Abs(Offset) < FieldFaceOffsetTolerance && not OutExitNormal.IsNearlyZero())
	{
		FVector FrontNormal;
		(void)M_Field.GetMeshPoint(U, Z, 0.f, FrontNormal);
		const FVector WorldFront = M_WallMesh->GetComponentTransform().TransformVectorNoScale(FrontNormal);
		bIsFrontSide = FVector::DotProduct(WorldFront, ShotDirection) < 0.0;
	}
	// The collision has no gap where a tank broke through: a shell "hitting" the breach flies through it.
	if (M_Field.GetIsInBreach(U, Z))
	{
		return 0.f;
	}
	const float AreaBefore = M_Field.GetRemovedArea();
	const int32 StruckHole = FindFieldHoleAt(U, Z, bIsFrontSide);
	if (StruckHole != INDEX_NONE)
	{
		// The collision has no holes: a hit "inside" a hole is a shell through the opening. Deep inside, it widens that
		// hole a little; near the rim it bites its own circle out of the edge, so a cluster of hits leaves a ragged
		// opening instead of one inflated round hole.
		const FWallHole& Hole = M_Holes[StruckHole];
		const float FaceRadius = Hole.bIsFrontSide == bIsFrontSide ? Hole.Radius : M_Field.GetThroughRadius(Hole.Radius);
		const float RimGap = FaceRadius - FMath::Sqrt(FMath::Square(U - Hole.U) + FMath::Square(Z - Hole.Z));
		if (RimGap >= Radius * FieldPassThroughRimShare)
		{
			// Aimed fire lands on the same spots: a shell through the opening still clips its edge and widens it a
			// little, so a wall under fire keeps visibly losing concrete where it is hit.
			GrowFieldHole(StruckHole, Hole.Radius + Radius * MinGrowShareOfHit, OutPieces);
			return FMath::Max(0.f, M_Field.GetRemovedArea() - AreaBefore);
		}
	}
	if (M_Holes.Num() >= FieldSettings.MaxHoles)
	{
		// Very many holes: the nearest one takes the hit instead of a new hole.
		const int32 NearestHole = FindNearestFieldHole(U, Z, bIsFrontSide);
		if (NearestHole != INDEX_NONE)
		{
			GrowFieldHole(NearestHole, M_Holes[NearestHole].Radius + Radius * MinGrowShareOfHit, OutPieces);
		}
	}
	else
	{
		FWallHole& NewHole = M_Holes.AddDefaulted_GetRef();
		NewHole.Centre = MeshSurfacePoint;
		NewHole.Radius = Radius;
		NewHole.U = U;
		NewHole.Z = Z;
		NewHole.bIsFrontSide = bIsFrontSide;
		// Debris first: it only comes from wall that is still standing (a rim bite overlaps the old opening).
		AddFieldRingPieces(U, Z, bIsFrontSide, 0.f, Radius, OutPieces);
		M_Field.AddHole(MakeFieldHole(NewHole), bIsFrontSide);
		if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
		{
			NetNoteHoles(M_Holes.Num() - 1, M_LastShotDirection);
		}
	}
	return FMath::Max(0.f, M_Field.GetRemovedArea() - AreaBefore);
}

int32 UWallHoleDamageComponent::FindFieldHoleAt(const float U, const float Z, const bool bIsFrontSide) const
{
	for (int32 HoleIndex = 0; HoleIndex < M_Holes.Num(); ++HoleIndex)
	{
		const FWallHole& Hole = M_Holes[HoleIndex];
		// On the other face a hole is only as wide as the part that went through.
		const float FaceRadius = Hole.bIsFrontSide == bIsFrontSide ? Hole.Radius : M_Field.GetThroughRadius(Hole.Radius);
		if (FMath::Square(U - Hole.U) + FMath::Square(Z - Hole.Z) < FMath::Square(FaceRadius))
		{
			return HoleIndex;
		}
	}
	return INDEX_NONE;
}

int32 UWallHoleDamageComponent::FindNearestFieldHole(const float U, const float Z, const bool bIsFrontSide) const
{
	int32 NearestHole = INDEX_NONE;
	float NearestRimDistance = TNumericLimits<float>::Max();
	for (int32 HoleIndex = 0; HoleIndex < M_Holes.Num(); ++HoleIndex)
	{
		const FWallHole& Hole = M_Holes[HoleIndex];
		if (Hole.bIsFrontSide != bIsFrontSide && M_Field.GetThroughRadius(Hole.Radius) <= 0.f)
		{
			continue;
		}
		const float RimDistance = FMath::Sqrt(FMath::Square(U - Hole.U) + FMath::Square(Z - Hole.Z)) - Hole.Radius;
		if (RimDistance < NearestRimDistance)
		{
			NearestRimDistance = RimDistance;
			NearestHole = HoleIndex;
		}
	}
	return NearestHole;
}

void UWallHoleDamageComponent::GrowFieldHole(const int32 HoleIndex, const float NewRadius,
                                             TArray<FWallDebrisPiece>& OutPieces)
{
	FWallHole& Hole = M_Holes[HoleIndex];
	const float OldRadius = Hole.Radius;
	Hole.Radius = FMath::Clamp(NewRadius, OldRadius, FMath::Max(OldRadius, HoleSettings.MaxHoleRadius));
	if (Hole.Radius <= OldRadius)
	{
		return;
	}
	AddFieldRingPieces(Hole.U, Hole.Z, Hole.bIsFrontSide, OldRadius, Hole.Radius, OutPieces);
	// The field keeps the maximum per texel, so the wider hole is written over the old one.
	M_Field.AddHole(MakeFieldHole(Hole), Hole.bIsFrontSide);
	if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
	{
		NetNoteHoles(HoleIndex, M_LastShotDirection);
	}
}

FWallHoleFieldHole UWallHoleDamageComponent::MakeFieldHole(const FWallHole& Hole) const
{
	FWallHoleFieldHole FieldHole;
	FieldHole.U = Hole.U;
	FieldHole.Z = Hole.Z;
	FieldHole.FrontRadius = Hole.Radius;
	FieldHole.BackRadius = M_Field.GetThroughRadius(Hole.Radius);
	return FieldHole;
}

void UWallHoleDamageComponent::AddFieldRingPieces(const float U, const float Z, const bool bIsFrontSide,
                                                  const float InnerRadius, const float OuterRadius,
                                                  TArray<FWallDebrisPiece>& OutPieces) const
{
	const float RingArea = UE_PI * (FMath::Square(OuterRadius) - FMath::Square(InnerRadius));
	const int32 PieceCount = FMath::Clamp(FMath::RoundToInt32(RingArea / FMath::Max(GridSettings.AreaPerDebrisPiece, 1.f)),
	                                      1, GridSettings.MaxPiecesPerHit);
	const float FaceSide = bIsFrontSide ? 1.f : -1.f;
	for (int32 PieceIndex = 0; PieceIndex < PieceCount; ++PieceIndex)
	{
		const float Angle = FMath::FRandRange(0.f, UE_TWO_PI);
		const float Distance = FMath::Sqrt(FMath::FRandRange(FMath::Square(InnerRadius), FMath::Square(OuterRadius)));
		const float PieceU = FMath::Clamp(U + Distance * FMath::Cos(Angle), 0.f, M_Field.GetPathLength());
		const float PieceZ = FMath::Clamp(Z + Distance * FMath::Sin(Angle), M_Field.GetZMin(), M_Field.GetZMax());
		if (M_Field.GetIsRemoved(PieceU, PieceZ, bIsFrontSide))
		{
			continue;
		}
		FVector FaceNormal;
		AddPiece(M_Field.GetMeshPoint(PieceU, PieceZ, FaceSide, FaceNormal), RingArea / PieceCount, OutPieces);
	}
}

void UWallHoleDamageComponent::RebuildField()
{
	if (not GetIsFieldMode() || not M_Field.GetIsInitialised())
	{
		return;
	}
	PrepareSectionFalls();
	bM_HasFallenSections = false;
	M_Field.Clear();
	for (const FWallHole& Hole : M_Holes)
	{
		M_Field.AddHole(MakeFieldHole(Hole), Hole.bIsFrontSide);
	}
	for (const FWallHoleFieldBreach& Breach : M_Breaches)
	{
		M_Field.AddBreach(Breach);
	}
	// The islands are not stored: they follow from the holes and breaches again.
	(void)RemoveFieldIslands(nullptr);
}

float UWallHoleDamageComponent::RemoveFieldIslands(TArray<FWallDebrisPiece>* const OutPieces)
{
	using namespace WallHoleDamageConstants;
	// What falls can leave more without support; without falling sections one look has always been enough.
	constexpr int32 MaxRounds = 4;
	float Removed = 0.f;
	bool bSectionFell = false;
	for (int32 Round = 0; Round < MaxRounds; ++Round)
	{
		bool bSectionFellNow = false;
		Removed += RemoveFieldIslandsOnce(OutPieces, bSectionFellNow);
		bSectionFell |= bSectionFellNow;
		if (not bSectionFellNow)
		{
			break;
		}
	}
	if (bSectionFell && OutPieces != nullptr)
	{
		OnSectionFell.Broadcast();
	}
	return Removed;
}

float UWallHoleDamageComponent::RemoveFieldIslandsOnce(TArray<FWallDebrisPiece>* const OutPieces, bool& bOutSectionFell)
{
	using namespace WallHoleDamageConstants;
	TArray<FWallHoleFieldIsland> Islands;
	M_Field.FindUnsupportedIslands(Islands);
	float Removed = 0.f;
	for (const FWallHoleFieldIsland& Island : Islands)
	{
		const bool bIsSection = not Island.bIsSlivers && GetIsSection(M_Field, Island.Texels);
		if (OutPieces != nullptr && not Island.bIsSlivers && Island.Area >= MinIslandAreaForDebris)
		{
			// Debris before the island goes: pieces only start on wall that still stands.
			const float IslandRadius = FMath::Min(FMath::Sqrt(Island.Area / UE_PI), MaxIslandDebrisRadius);
			AddFieldRingPieces(Island.CentreU, Island.CentreZ, true, 0.f, IslandRadius, *OutPieces);
		}
		if (bIsSection)
		{
			constexpr float RubbleShare = 1.f;
			if (OutPieces != nullptr)
			{
				(void)StartSectionFall(M_Field, Island.Texels, EWallFallKind::Loose, M_LastShotDirection, RubbleShare);
			}
			M_Field.RemoveSection(Island.Texels);
			bM_HasFallenSections = true;
			bOutSectionFell = true;
			Removed += Island.Area;
			continue;
		}
		M_Field.RemoveIsland(Island);
		Removed += Island.Area;
	}
	return Removed;
}

float UWallHoleDamageComponent::ApplyBreach(int32& InOutBreachIndex, const FWallHoleFieldBreach& Breach,
                                            const FVector& WorldTravelDirection, const float DebrisSpeedScale,
                                            const FBox2D& NoDebrisZone)
{
	using namespace WallHoleDamageConstants;
	if (not GetIsFieldMode() || bM_HasCollapsed || not GetIsValidWallMesh() || not M_Field.GetIsInitialised())
	{
		return 0.f;
	}
	EnsureWallShapeIsCurrent();
	PrepareSectionFalls();
	// Debris candidates: a jittered grid over the breach's reach that is still standing before this step.
	const float PieceSpacing = FMath::Sqrt(FMath::Max(GridSettings.AreaPerDebrisPiece, 1.f)) * BreachPieceSpacingShare;
	const TArray<FVector2D> StandingCandidates = GetStandingBreachCandidates(Breach, PieceSpacing, NoDebrisZone);
	const float AreaBefore = M_Field.GetRemovedArea();
	const bool bIsNewBreach = not M_Breaches.IsValidIndex(InOutBreachIndex);
	TOptional<FWallHoleField> Before;
	if (GetDoSectionsFall())
	{
		Before = M_Field;
	}
	M_Field.AddBreach(Breach);
	const float Removed = FMath::Max(0.f, M_Field.GetRemovedArea() - AreaBefore);
	// A tank through an existing gap breaks nothing: no breach is kept for it.
	if (bIsNewBreach && Removed <= 0.f)
	{
		return 0.f;
	}
	if (bIsNewBreach)
	{
		InOutBreachIndex = M_Breaches.Add(Breach);
	}
	else
	{
		M_Breaches[InOutBreachIndex] = Breach;
	}
	if (FRTSPlayerStates::NetworkWorlds && RTSWorldEvent::IsHost(GetWorld()))
	{
		NetNoteBreach(InOutBreachIndex, WorldTravelDirection);
	}
	if (Removed <= 0.f)
	{
		return 0.f;
	}
	TArray<FWallDebrisPiece> Pieces;
	for (const FVector2D& Candidate : StandingCandidates)
	{
		if (Pieces.Num() >= MaxBreachPiecesPerStep || not M_Field.GetIsRemoved(Candidate.X, Candidate.Y, true))
		{
			continue;
		}
		FVector FaceNormal;
		AddPiece(M_Field.GetMeshPoint(Candidate.X, Candidate.Y, 0.f, FaceNormal), FMath::Square(PieceSpacing), Pieces);
	}
	const FVector Travel = FVector(WorldTravelDirection.X, WorldTravelDirection.Y, 0.0).GetSafeNormal();
	M_LastShotDirection = Travel.IsNearlyZero() ? M_LastShotDirection : Travel;
	if (Before.IsSet() && StartBreachFall(*Before, Breach))
	{
		// The wall itself falls; the chips only go with it.
		Pieces.SetNum(FMath::Min(Pieces.Num(), MaxBreachPiecesWithSection));
	}
	// Tongues and slivers the breach left beside holes fall now, not with the next shell somewhere else on the wall.
	const float IslandsRemoved = RemoveFieldIslands(&Pieces);
	SwapToDamagedMaterials();
	WriteMask();
	const FTransform MeshTransform = M_WallMesh->GetComponentTransform();
	FVector FaceNormal;
	const FVector BreachCentre = MeshTransform.TransformPosition(
		M_Field.GetMeshPoint((Breach.UMin + Breach.UMax) * 0.5f, Breach.GroundZ + Breach.HullHeight * 0.5f, 0.f,
		                     FaceNormal));
	WallDamageShared::ThrowDebrisPieces(*GetOwner(), M_LoadedDebrisSystem, DebrisMeshes, Pieces,
	                                    MeshTransform.GetRotation(), BreachCentre, Travel, DebrisSpeedScale, Travel);
	return Removed + IslandsRemoved;
}

TArray<FVector2D> UWallHoleDamageComponent::GetStandingBreachCandidates(const FWallHoleFieldBreach& Breach,
                                                                        const float PieceSpacing,
                                                                        const FBox2D& NoDebrisZone) const
{
	using namespace WallHoleDamageConstants;
	const float Reach = Breach.EdgeBand + (M_Field.GetZMax() - Breach.GroundZ) * Breach.VSlope;
	const float UFrom = FMath::Max(0.f, Breach.UMin - Reach);
	const float UTo = FMath::Min(M_Field.GetPathLength(), Breach.UMax + Reach);
	TArray<FVector2D> Candidates;
	for (float CandidateZ = M_Field.GetZMin() + PieceSpacing * 0.5f; CandidateZ < M_Field.GetZMax();
	     CandidateZ += PieceSpacing)
	{
		for (float CandidateU = UFrom + PieceSpacing * 0.5f; CandidateU < UTo; CandidateU += PieceSpacing)
		{
			const FVector2D Candidate(CandidateU + FMath::FRandRange(-PieceJitterShare, PieceJitterShare) * PieceSpacing,
			                          CandidateZ + FMath::FRandRange(-PieceJitterShare, PieceJitterShare) * PieceSpacing);
			// Wall inside the hull is pushed over by it, not thrown: no piece would show.
			const bool bIsInsideHull = NoDebrisZone.bIsValid && NoDebrisZone.IsInside(Candidate);
			if (not bIsInsideHull && not M_Field.GetIsRemoved(Candidate.X, Candidate.Y, true))
			{
				Candidates.Add(Candidate);
			}
		}
	}
	return Candidates;
}

void UWallHoleDamageComponent::AddFieldCollapsePieces(const int32 PieceBudget, const float PieceArea,
                                                      TArray<FWallDebrisPiece>& OutPieces) const
{
	using namespace WallHoleDamageConstants;
	const float Length = M_Field.GetPathLength();
	const float Height = M_Field.GetZMax() - M_Field.GetZMin();
	const int32 Columns = FMath::Max(1, FMath::RoundToInt32(FMath::Sqrt(PieceBudget * Length / FMath::Max(Height, 1.f))));
	const int32 Rows = FMath::Max(1, FMath::DivideAndRoundUp(PieceBudget, Columns));
	const float ColumnStep = Length / Columns;
	const float RowStep = Height / Rows;
	for (int32 SampleIndex = 0; SampleIndex < Columns * Rows; ++SampleIndex)
	{
		const float U = (SampleIndex % Columns + 0.5f + FMath::FRandRange(-CollapseJitterShare, CollapseJitterShare))
			* ColumnStep;
		const float Z = M_Field.GetZMin() + (SampleIndex / Columns + 0.5f
			+ FMath::FRandRange(-CollapseJitterShare, CollapseJitterShare)) * RowStep;
		if (M_Field.GetIsRemoved(U, Z, true))
		{
			continue;
		}
		FVector FaceNormal;
		AddPiece(M_Field.GetMeshPoint(U, Z, 0.f, FaceNormal), PieceArea, OutPieces);
	}
}

FVector UWallHoleDamageComponent::GetFieldExitNormal(const float U, const FVector& WorldDirection) const
{
	if (WorldDirection.IsNearlyZero())
	{
		return FVector::ZeroVector;
	}
	FVector FrontNormal;
	(void)M_Field.GetMeshPoint(U, M_Field.GetZMin(), 0.f, FrontNormal);
	const FVector WorldFront = M_WallMesh->GetComponentTransform().TransformVectorNoScale(FrontNormal).GetSafeNormal();
	return FVector::DotProduct(WorldFront, WorldDirection) >= 0.0 ? WorldFront : -WorldFront;
}

void UWallHoleDamageComponent::SwapToFieldMaterials()
{
	// The materials read the texture, so it exists before the first one is shown.
	if (not IsValid(M_FieldTexture))
	{
		M_Field.Upload(M_FieldTexture);
	}
	M_IntactMaterials.SetNum(FMath::Max(M_IntactMaterials.Num(), DamagedMaterials.Num()));
	M_FieldMaterials.SetNum(FMath::Max(M_FieldMaterials.Num(), DamagedMaterials.Num()));
	for (int32 SlotIndex = 0; SlotIndex < DamagedMaterials.Num(); ++SlotIndex)
	{
		UMaterialInterface* const Damaged = DamagedMaterials[SlotIndex];
		if (not IsValid(Damaged))
		{
			continue;
		}
		if (not IsValid(M_FieldMaterials[SlotIndex]))
		{
			M_FieldMaterials[SlotIndex] = UMaterialInstanceDynamic::Create(Damaged, this);
			SetFieldMaterialParameters(M_FieldMaterials[SlotIndex]);
		}
		UMaterialInstanceDynamic* const FieldMaterial = M_FieldMaterials[SlotIndex];
		if (IsValid(FieldMaterial) && M_WallMesh->GetMaterial(SlotIndex) != FieldMaterial)
		{
			M_IntactMaterials[SlotIndex] = M_WallMesh->GetMaterial(SlotIndex);
			M_WallMesh->SetMaterial(SlotIndex, FieldMaterial);
		}
	}
}

void UWallHoleDamageComponent::SetFieldMaterialParameters(UMaterialInstanceDynamic* const FieldMaterial) const
{
	if (not IsValid(FieldMaterial))
	{
		return;
	}
	using namespace WallHoleFieldConstants;
	FieldMaterial->SetTextureParameterValue(TextureParameter, M_FieldTexture);
	FieldMaterial->SetVectorParameterValue(PathAParameter, M_Field.GetPathAParameter());
	FieldMaterial->SetVectorParameterValue(PathBParameter, M_Field.GetPathBParameter());
	FieldMaterial->SetVectorParameterValue(MapParameter, M_Field.GetMapParameter());
}

#if WITH_EDITOR
void UWallHoleDamageComponent::Editor_SetFieldMode(const TArray<UMaterialInterface*>& InDamagedMaterials,
                                                   const TArray<FVector2D>& PathPoints, const float Thickness)
{
	Modify();
	MaskStorage = EWallHoleMaskStorage::FieldTexture;
	FieldSettings.WallPathPoints = PathPoints;
	FieldSettings.WallThickness = FMath::Max(0.f, Thickness);
	Editor_SetDamagedMaterials(InDamagedMaterials);
}

void UWallHoleDamageComponent::Editor_SetDamagedMaterials(const TArray<UMaterialInterface*>& InDamagedMaterials)
{
	Modify();
	DamagedMaterials.Reset();
	for (UMaterialInterface* const Material : InDamagedMaterials)
	{
		DamagedMaterials.Add(Material);
	}
}
#endif

bool UWallHoleDamageComponent::GetIsValidWallMesh() const
{
	if (IsValid(M_WallMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_WallMesh",
		"GetIsValidWallMesh",
		GetOwner());
	return false;
}

bool UWallHoleDamageComponent::GetIsValidDebrisSystem() const
{
	if (IsValid(M_LoadedDebrisSystem))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_LoadedDebrisSystem",
		"GetIsValidDebrisSystem",
		GetOwner());
	return false;
}
