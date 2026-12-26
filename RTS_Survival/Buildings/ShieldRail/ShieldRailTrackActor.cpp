// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrackActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "ShieldRailPieceSet.h"
#include "UObject/ConstructorHelpers.h"

namespace ShieldRailTrackActorPrivate
{
	constexpr double FallbackMeshSize = 100.0;
	constexpr int32 LookCount = static_cast<int32>(EShieldRailLook::Refused) + 1;
	constexpr int32 PieceTypeCount = static_cast<int32>(EShieldRailPieceType::Signal) + 1;

	int32 GetGroupIndex(const FShieldRailPiece& Piece)
	{
		return static_cast<int32>(Piece.Type) * LookCount + static_cast<int32>(Piece.Look);
	}

	FLinearColor GetFallbackColour(const EShieldRailLook Look)
	{
		return Look == EShieldRailLook::Planned ? FLinearColor(1.f, 0.55f, 0.08f) : FLinearColor(0.9f, 0.06f, 0.03f);
	}

	FShieldRailPiece GetSingleRail(const FShieldRailPiece& Pair, const double Side)
	{
		const double Offset = Side * ShieldRailKit::HalfGauge;
		FShieldRailPiece Rail = Pair;
		Rail.Type = EShieldRailPieceType::RailSingle_400;
		if (not Rail.bIsBent)
		{
			Rail.Transform.AddToTranslation(Pair.Transform.GetUnitAxis(EAxis::Y) * Offset);
			return Rail;
		}
		const auto GetAside = [Offset](const FVector& Tangent)
		{
			return FVector(-Tangent.Y, Tangent.X, 0.0).GetSafeNormal() * Offset;
		};
		Rail.Start += GetAside(Pair.StartTangent);
		Rail.End += GetAside(Pair.EndTangent);
		// The rail on the outside of the bend is longer than the one on the inside.
		const double Chord = FVector::Dist2D(Pair.Start, Pair.End);
		const double Stretch = Chord > 1.0 ? FVector::Dist2D(Rail.Start, Rail.End) / Chord : 1.0;
		Rail.StartTangent *= FVector(Stretch, Stretch, 1.0);
		Rail.EndTangent *= FVector(Stretch, Stretch, 1.0);
		return Rail;
	}
}

AShieldRailTrackActor::AShieldRailTrackActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);
	M_Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(M_Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> FallbackMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FallbackMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	M_FallbackMesh = FallbackMesh.Object;
	M_FallbackMaterial = FallbackMaterial.Object;
}

bool AShieldRailTrackActor::GetIsValidFallbackMesh() const
{
	if (IsValid(M_FallbackMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("M_FallbackMesh"), TEXT("AShieldRailTrackActor::GetIsValidFallbackMesh"), this);
	return false;
}

const UShieldRailPieceSet& AShieldRailTrackActor::GetPieceSet() const
{
	return IsValid(M_PieceSet) ? *M_PieceSet : *GetDefault<UShieldRailPieceSet>();
}

void AShieldRailTrackActor::ReportMissingPieceSet()
{
	if (IsValid(M_PieceSet) || bM_HasReportedMissingPieceSet)
	{
		return;
	}
	// Once is enough: a preview is shown every frame.
	bM_HasReportedMissingPieceSet = true;
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("M_PieceSet"), TEXT("AShieldRailTrackActor::ReportMissingPieceSet"), this);
}

void AShieldRailTrackActor::SetPieceSet(UShieldRailPieceSet* PieceSet)
{
	M_PieceSet = PieceSet;
}

void AShieldRailTrackActor::ShowNetwork(const FShieldRailNetwork& Network)
{
	ShowLayout(ShieldRailLayout::MakeLayout(Network));
}

void AShieldRailTrackActor::ShowPlan(const FShieldRailTrackPlan& Plan)
{
	if (Plan.GetIsAllowed())
	{
		ShowNetwork(Plan.Network);
		return;
	}
	ShowLayout(ShieldRailLayout::MakeRefusedLayout(Plan.Curve, Plan.Failures));
}

void AShieldRailTrackActor::ClearTrack()
{
	ShowLayout(TArray<FShieldRailPiece>());
}

TArray<FShieldRailPiece> AShieldRailTrackActor::GetShowablePieces(const TArray<FShieldRailPiece>& Pieces) const
{
	if (IsValid(GetPieceSet().GetMesh(EShieldRailPieceType::RailPair_400)))
	{
		return Pieces;
	}
	TArray<FShieldRailPiece> Showable;
	Showable.Reserve(Pieces.Num());
	for (const FShieldRailPiece& Piece : Pieces)
	{
		if (Piece.Type != EShieldRailPieceType::RailPair_400)
		{
			Showable.Add(Piece);
			continue;
		}
		Showable.Add(ShieldRailTrackActorPrivate::GetSingleRail(Piece, -1.0));
		Showable.Add(ShieldRailTrackActorPrivate::GetSingleRail(Piece, 1.0));
	}
	return Showable;
}

void AShieldRailTrackActor::ShowLayout(const TArray<FShieldRailPiece>& Pieces)
{
	using namespace ShieldRailTrackActorPrivate;
	if (not GetIsValidFallbackMesh())
	{
		return;
	}
	ReportMissingPieceSet();
	const TArray<FShieldRailPiece> Showable = GetShowablePieces(Pieces);
	TArray<TArray<const FShieldRailPiece*>> Placed;
	TArray<TArray<const FShieldRailPiece*>> Bent;
	Placed.SetNum(PieceTypeCount * LookCount);
	Bent.SetNum(PieceTypeCount * LookCount);
	for (const FShieldRailPiece& Piece : Showable)
	{
		(Piece.bIsBent ? Bent : Placed)[GetGroupIndex(Piece)].Add(&Piece);
	}
	for (int32 GroupIndex = 0; GroupIndex < Placed.Num(); ++GroupIndex)
	{
		const EShieldRailPieceType Type = static_cast<EShieldRailPieceType>(GroupIndex / LookCount);
		const EShieldRailLook Look = static_cast<EShieldRailLook>(GroupIndex % LookCount);
		ShowInstances(Type, Look, Placed[GroupIndex]);
		ShowBentPieces(Type, Look, Bent[GroupIndex]);
	}
}

FShieldRailInstanceGroup* AShieldRailTrackActor::FindOrAddInstanceGroup(
	const EShieldRailPieceType Type, const EShieldRailLook Look, const bool bCanAdd)
{
	FShieldRailInstanceGroup* Known = M_InstanceGroups.FindByPredicate(
		[Type, Look](const FShieldRailInstanceGroup& Group) { return Group.Type == Type && Group.Look == Look; });
	const bool bIsUsable = Known != nullptr && IsValid(Known->Component);
	if (bIsUsable || not bCanAdd)
	{
		return bIsUsable ? Known : nullptr;
	}
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this);
	if (not IsValid(Component))
	{
		return nullptr;
	}
	UStaticMesh* Mesh = GetPieceSet().GetMesh(Type);
	Component->SetStaticMesh(IsValid(Mesh) ? Mesh : M_FallbackMesh.Get());
	SetupMeshComponent(*Component, Type, Look);
	FShieldRailInstanceGroup& Group = Known != nullptr ? *Known : M_InstanceGroups.AddDefaulted_GetRef();
	Group.Component = Component;
	Group.Type = Type;
	Group.Look = Look;
	Group.ShownKeys.Reset();
	return &Group;
}

FTransform AShieldRailTrackActor::GetInstanceTransform(const FShieldRailPiece& Piece) const
{
	if (IsValid(GetPieceSet().GetMesh(Piece.Type)))
	{
		return Piece.Transform;
	}
	const FBox Bounds = UShieldRailPieceSet::GetPieceBounds(Piece.Type);
	const FTransform BlockInPiece(
		FQuat::Identity, Bounds.GetCenter(), Bounds.GetSize() / ShieldRailTrackActorPrivate::FallbackMeshSize);
	return BlockInPiece * Piece.Transform;
}

void AShieldRailTrackActor::ShowInstances(
	const EShieldRailPieceType Type, const EShieldRailLook Look, const TArray<const FShieldRailPiece*>& Pieces)
{
	FShieldRailInstanceGroup* Group = FindOrAddInstanceGroup(Type, Look, not Pieces.IsEmpty());
	if (Group == nullptr)
	{
		return;
	}
	TArray<uint64> Keys;
	Keys.Reserve(Pieces.Num());
	for (const FShieldRailPiece* Piece : Pieces)
	{
		Keys.Add(Piece->GetKey());
	}
	if (Keys == Group->ShownKeys)
	{
		return;
	}
	TArray<FTransform> Transforms;
	Transforms.Reserve(Pieces.Num());
	for (const FShieldRailPiece* Piece : Pieces)
	{
		Transforms.Add(GetInstanceTransform(*Piece));
	}
	UInstancedStaticMeshComponent* Component = Group->Component;
	if (Component->GetInstanceCount() == Transforms.Num())
	{
		Component->BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
	}
	else
	{
		Component->ClearInstances();
		Component->AddInstances(Transforms, false, true, false);
	}
	Group->ShownKeys = MoveTemp(Keys);
}

FShieldRailBentGroup* AShieldRailTrackActor::FindOrAddBentGroup(
	const EShieldRailPieceType Type, const EShieldRailLook Look, const bool bCanAdd)
{
	FShieldRailBentGroup* Known = M_BentGroups.FindByPredicate(
		[Type, Look](const FShieldRailBentGroup& Group) { return Group.Type == Type && Group.Look == Look; });
	if (Known != nullptr || not bCanAdd)
	{
		return Known;
	}
	FShieldRailBentGroup& Group = M_BentGroups.AddDefaulted_GetRef();
	Group.Type = Type;
	Group.Look = Look;
	return &Group;
}

int32 AShieldRailTrackActor::GetHiddenBentComponent(FShieldRailBentGroup& Group)
{
	for (int32 ComponentIndex = 0; ComponentIndex < Group.Components.Num(); ++ComponentIndex)
	{
		if (Group.ShownKeys[ComponentIndex] == 0 && IsValid(Group.Components[ComponentIndex]))
		{
			return ComponentIndex;
		}
	}
	USplineMeshComponent* Component = NewObject<USplineMeshComponent>(this);
	if (not IsValid(Component))
	{
		return INDEX_NONE;
	}
	UStaticMesh* Mesh = GetPieceSet().GetMesh(Group.Type);
	Component->SetStaticMesh(IsValid(Mesh) ? Mesh : M_FallbackMesh.Get());
	Component->SetForwardAxis(ESplineMeshAxis::X, false);
	SetupMeshComponent(*Component, Group.Type, Group.Look);
	Group.ShownKeys.Add(0);
	return Group.Components.Add(Component);
}

void AShieldRailTrackActor::BendComponent(USplineMeshComponent& Component, const FShieldRailPiece& Piece) const
{
	FVector2D Scale = FVector2D::UnitVector;
	FVector2D Offset = FVector2D::ZeroVector;
	if (not IsValid(GetPieceSet().GetMesh(Piece.Type)))
	{
		const FBox Bounds = UShieldRailPieceSet::GetPieceBounds(Piece.Type);
		const FVector Size = Bounds.GetSize() / ShieldRailTrackActorPrivate::FallbackMeshSize;
		Scale = FVector2D(Size.Y, Size.Z);
		Offset = FVector2D(Bounds.GetCenter().Y, Bounds.GetCenter().Z);
	}
	// Placed at its start, so that the numbers of the bend stay small and its bounds are right.
	Component.SetWorldTransform(FTransform(Piece.Start));
	Component.SetStartScale(Piece.StartScale * Scale, false);
	Component.SetEndScale(Piece.EndScale * Scale, false);
	Component.SetStartOffset(Offset * Piece.StartScale, false);
	Component.SetEndOffset(Offset * Piece.EndScale, false);
	Component.SetStartAndEnd(FVector::ZeroVector, Piece.StartTangent, Piece.End - Piece.Start, Piece.EndTangent, true);
}

void AShieldRailTrackActor::ShowBentPieces(
	const EShieldRailPieceType Type, const EShieldRailLook Look, const TArray<const FShieldRailPiece*>& Pieces)
{
	FShieldRailBentGroup* Group = FindOrAddBentGroup(Type, Look, not Pieces.IsEmpty());
	if (Group == nullptr)
	{
		return;
	}
	TMap<uint64, const FShieldRailPiece*> Missing;
	for (const FShieldRailPiece* Piece : Pieces)
	{
		Missing.Add(Piece->GetKey(), Piece);
	}
	TArray<int32> Outdated;
	for (int32 ComponentIndex = 0; ComponentIndex < Group->Components.Num(); ++ComponentIndex)
	{
		uint64& ShownKey = Group->ShownKeys[ComponentIndex];
		if (ShownKey != 0 && Missing.Remove(ShownKey) == 0)
		{
			ShownKey = 0;
			Outdated.Add(ComponentIndex);
		}
	}
	TArray<uint64> MissingKeys;
	Missing.GetKeys(MissingKeys);
	for (const uint64 Key : MissingKeys)
	{
		const int32 ComponentIndex = GetHiddenBentComponent(*Group);
		if (ComponentIndex == INDEX_NONE)
		{
			return;
		}
		USplineMeshComponent* Component = Group->Components[ComponentIndex];
		BendComponent(*Component, *Missing[Key]);
		Component->SetVisibility(true);
		Group->ShownKeys[ComponentIndex] = Key;
	}
	for (const int32 ComponentIndex : Outdated)
	{
		USplineMeshComponent* Component = Group->Components[ComponentIndex];
		if (Group->ShownKeys[ComponentIndex] == 0 && IsValid(Component))
		{
			Component->SetVisibility(false);
		}
	}
}

void AShieldRailTrackActor::SetupMeshComponent(
	UMeshComponent& Component, const EShieldRailPieceType Type, const EShieldRailLook Look)
{
	Component.SetMobility(EComponentMobility::Movable);
	Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component.SetGenerateOverlapEvents(false);
	Component.SetCanEverAffectNavigation(false);
	Component.SetCastShadow(Look == EShieldRailLook::Built);
	// Maps paint roads and floors with decals; those would show on top.
	Component.SetReceivesDecals(false);
	Component.SetupAttachment(M_Root);
	ApplyLook(Component, Type, Look);
	Component.RegisterComponent();
}

void AShieldRailTrackActor::ApplyLook(
	UMeshComponent& Component, const EShieldRailPieceType Type, const EShieldRailLook Look)
{
	if (Look == EShieldRailLook::Built)
	{
		return;
	}
	UMaterialInterface* Material = GetPieceSet().GetPreviewMaterial(Type, Look);
	if (not IsValid(Material))
	{
		Material = GetFallbackLookMaterial(Look);
	}
	for (int32 SlotIndex = 0; SlotIndex < Component.GetNumMaterials(); ++SlotIndex)
	{
		Component.SetMaterial(SlotIndex, Material);
	}
}

UMaterialInterface* AShieldRailTrackActor::GetFallbackLookMaterial(const EShieldRailLook Look)
{
	const TObjectPtr<UMaterialInstanceDynamic>* Known = M_FallbackLookMaterials.Find(Look);
	if (Known != nullptr && IsValid(*Known))
	{
		return *Known;
	}
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(M_FallbackMaterial, this);
	if (not IsValid(Material))
	{
		return nullptr;
	}
	Material->SetVectorParameterValue(TEXT("Color"), ShieldRailTrackActorPrivate::GetFallbackColour(Look));
	M_FallbackLookMaterials.Add(Look, Material);
	return Material;
}
