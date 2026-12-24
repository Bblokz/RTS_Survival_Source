// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectModel.h"

#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "PreviewScene.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "WorldBuilderDoodads.h"
#include "WorldBuilderSquadModel.h"

namespace WorldBuilderObjectModelPrivate
{
	// Objects that are dressed with hundreds of small instances show enough with this many.
	constexpr int32 MaxInstancesPerComponent = 256;

	void CopyLook(const UMeshComponent& Component, FWorldBuilderModelPart& Part)
	{
		for (int32 Index = 0; Index < Component.GetNumMaterials(); ++Index)
		{
			Part.Materials.Add(Component.GetMaterial(Index));
		}
		Part.CustomPrimitiveData = Component.GetCustomPrimitiveData().Data;
		Part.bReceivesDecals = Component.bReceivesDecals;
	}

	void AddStaticParts(const UStaticMeshComponent& Component, FWorldBuilderObjectModel& Model)
	{
		FWorldBuilderModelPart Part;
		Part.StaticMesh = Component.GetStaticMesh();
		CopyLook(Component, Part);
		const FBox MeshBox = Part.StaticMesh->GetBoundingBox();
		const UInstancedStaticMeshComponent* const Instanced = Cast<UInstancedStaticMeshComponent>(&Component);
		const int32 PartCount = Instanced ? FMath::Min(Instanced->GetInstanceCount(), MaxInstancesPerComponent) : 1;
		for (int32 Index = 0; Index < PartCount; ++Index)
		{
			Part.Transform = Component.GetComponentTransform();
			if (Instanced)
			{
				constexpr bool bWorldSpace = true;
				Instanced->GetInstanceTransform(Index, Part.Transform, bWorldSpace);
			}
			// Blueprints hide spare pieces by scaling them to nothing.
			if (Part.Transform.GetScale3D().IsNearlyZero())
			{
				continue;
			}
			Model.Bounds += MeshBox.TransformBy(Part.Transform);
			Model.Parts.Add(Part);
		}
	}

	/**
	 * @brief A few guns were imported far too large, and their animations shrink them at the first bone.
	 * @return How much that is; the look itself stands in its reference pose and has to be shrunk by as much.
	 */
	FVector GetAnimatedScale(const USkeletalMeshComponent& Component)
	{
		constexpr int32 FirstBone = 0;
		const TArray<FTransform>& Reference = Component.GetSkeletalMeshAsset()->GetRefSkeleton().GetRefBonePose();
		const TArray<FTransform>& Animated = Component.GetComponentSpaceTransforms();
		if (not Reference.IsValidIndex(FirstBone) || not Animated.IsValidIndex(FirstBone))
		{
			return FVector::OneVector;
		}
		const FVector Before = Reference[FirstBone].GetScale3D();
		const FVector After = Animated[FirstBone].GetScale3D();
		return Before.GetAbsMin() > KINDA_SMALL_NUMBER && After.GetAbsMin() > KINDA_SMALL_NUMBER ? After / Before : FVector::OneVector;
	}

	UMeshComponent* CreateMesh(AActor& Owner, const FWorldBuilderModelPart& Part)
	{
		if (IsValid(Part.StaticMesh))
		{
			UStaticMeshComponent* const Static = NewObject<UStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
			Static->SetStaticMesh(Part.StaticMesh);
			return Static;
		}
		USkeletalMeshComponent* const Skeletal = NewObject<USkeletalMeshComponent>(&Owner, NAME_None, RF_Transient);
		Skeletal->SetSkeletalMeshAsset(Part.SkeletalMesh);
		// It stands in its reference pose.
		Skeletal->SetComponentTickEnabled(false);
		return Skeletal;
	}
}

float FWorldBuilderObjectModel::GetRadius() const
{
	if (not Bounds.IsValid)
	{
		return 0.f;
	}
	const double FarX = FMath::Max(FMath::Abs(Bounds.Min.X), FMath::Abs(Bounds.Max.X));
	const double FarY = FMath::Max(FMath::Abs(Bounds.Min.Y), FMath::Abs(Bounds.Max.Y));
	return static_cast<float>(FMath::Max(FarX, FarY));
}

// Out of line: the header only knows FPreviewScene by name.
UWorldBuilderModelLibrary::UWorldBuilderModelLibrary() = default;

UWorldBuilderModelLibrary::UWorldBuilderModelLibrary(FVTableHelper& Helper)
	: Super(Helper)
{
}

UWorldBuilderModelLibrary::~UWorldBuilderModelLibrary() = default;

void UWorldBuilderModelLibrary::BeginDestroy()
{
	CloseHiddenWorld();
	Super::BeginDestroy();
}

void UWorldBuilderModelLibrary::CloseHiddenWorld()
{
	M_HiddenWorld.Reset();
}

const FWorldBuilderObjectModel& UWorldBuilderModelLibrary::GetModel(const FWorldBuilderCatalogEntry& Entry)
{
	if (const FWorldBuilderObjectModel* Known = M_Models.Find(Entry.Id))
	{
		return *Known;
	}
	FWorldBuilderObjectModel Model = ReadModel(Entry);
	if (not Model.GetIsValid())
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: no visible meshes in catalog object ") + Entry.Id.ToString());
	}
	return M_Models.Add(Entry.Id, MoveTemp(Model));
}

FWorldBuilderObjectModel UWorldBuilderModelLibrary::ReadModel(const FWorldBuilderCatalogEntry& Entry)
{
	if (Entry.Doodad.GetIsSet())
	{
		return ReadDoodad(Entry.Doodad);
	}
	FWorldBuilderObjectModel Model;
	if (UStaticMesh* const Mesh = LoadOwnMesh(Entry))
	{
		FWorldBuilderModelPart& Part = Model.Parts.AddDefaulted_GetRef();
		Part.StaticMesh = Mesh;
		Model.Bounds = Mesh->GetBoundingBox();
		return Model;
	}
	UClass* const ActorClass = Entry.ActorClass.LoadSynchronous();
	if (not IsValid(ActorClass))
	{
		return Model;
	}
	if (Entry.GetIsAircraft())
	{
		M_KeptClasses.AddUnique(ActorClass);
	}
	const TArray<FWorldBuilderSquadMember> Members = WorldBuilderSquadModel::ListMembers(*ActorClass);
	for (const FWorldBuilderSquadMember& Member : Members)
	{
		ReadActor(*Member.ActorClass, Member.Transform, Model);
	}
	if (Members.IsEmpty())
	{
		ReadActor(*ActorClass, FTransform::Identity, Model);
	}
	return Model;
}

UStaticMesh* UWorldBuilderModelLibrary::LoadOwnMesh(const FWorldBuilderCatalogEntry& Entry)
{
	if (Entry.TrenchPiece == EFieldTrenchPiece::None)
	{
		return Entry.ModelMesh.LoadSynchronous();
	}
	return Cast<UStaticMesh>(FieldTrenchLayout::GetPieceMeshPath(Entry.TrenchPiece, Entry.TrenchKit).TryLoad());
}

void UWorldBuilderModelLibrary::ReadActor(UClass& ActorClass, const FTransform& Transform, FWorldBuilderObjectModel& Model)
{
	if (not M_HiddenWorld.IsValid())
	{
		M_HiddenWorld = MakeUnique<FPreviewScene>(FPreviewScene::ConstructionValues()
			.SetEditor(false)
			.SetCreatePhysicsScene(false)
			.ShouldSimulatePhysics(false)
			.AllowAudioPlayback(false));
	}
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParameters.ObjectFlags = RF_Transient;
	// Only the meshes are read. An AI controller would look for the navigation of a running game.
	SpawnParameters.CustomPreSpawnInitalization = [](AActor* const NewActor)
	{
		if (APawn* const Pawn = Cast<APawn>(NewActor))
		{
			Pawn->AutoPossessAI = EAutoPossessAI::Disabled;
		}
	};
	UWorld* const World = M_HiddenWorld->GetWorld();
	// Crop fields, scrub and gates leave their meshes to BeginPlay in a game world, and that never comes here. The world
	// cannot be an editor preview all the time: the engine then expects the editor to be there.
	const TGuardValue<TEnumAsByte<EWorldType::Type>> PreviewWhileBuilding(World->WorldType, EWorldType::EditorPreview);
	// What an object misses outside a match is no news for the player: log it, open no window in an editor build.
	RTSFunctionLibrary::PushModalDialogSuppression();
	AActor* const Actor = World->SpawnActor<AActor>(&ActorClass, Transform, SpawnParameters);
	RTSFunctionLibrary::PopModalDialogSuppression();
	if (not IsValid(Actor))
	{
		return;
	}
	constexpr bool bIncludeChildActors = true;
	Actor->ForEachComponent<UPrimitiveComponent>(bIncludeChildActors, [&Model](const UPrimitiveComponent* Component)
	{
		AddParts(*Component, Model);
	});
	Actor->Destroy();
}

FWorldBuilderObjectModel UWorldBuilderModelLibrary::ReadDoodad(const FWorldBuilderDoodadLook& Look)
{
	FWorldBuilderObjectModel Model;
	FWorldBuilderModelPart Part;
	if (Look.GetIsMesh())
	{
		Part.StaticMesh = Look.Mesh.LoadSynchronous();
		if (not IsValid(Part.StaticMesh))
		{
			return Model;
		}
		Part.Transform = FTransform(Look.MeshOffsetCm);
		Part.bReceivesDecals = false;
		Model.Bounds = Part.StaticMesh->GetBoundingBox().TransformBy(Part.Transform);
	}
	else
	{
		UMaterialInterface* const Material = Look.DecalMaterial.LoadSynchronous();
		if (not IsValid(Material))
		{
			return Model;
		}
		Part.Decal = Look;
		Part.Materials.Add(Material);
		Part.Transform = WorldBuilderDoodads::GetDecalTransform(Look);
		Model.Bounds = WorldBuilderDoodads::GetDecalBounds(Look);
	}
	Model.Parts.Add(MoveTemp(Part));
	return Model;
}

void UWorldBuilderModelLibrary::AddParts(const UPrimitiveComponent& Component, FWorldBuilderObjectModel& Model)
{
	using namespace WorldBuilderObjectModelPrivate;
	if (not Component.IsVisible() || Component.bHiddenInGame || Component.IsEditorOnly())
	{
		return;
	}
	const UStaticMeshComponent* const Static = Cast<UStaticMeshComponent>(&Component);
	if (Static && IsValid(Static->GetStaticMesh()))
	{
		AddStaticParts(*Static, Model);
		return;
	}
	const USkeletalMeshComponent* const Skeletal = Cast<USkeletalMeshComponent>(&Component);
	if (Skeletal && IsValid(Skeletal->GetSkeletalMeshAsset()))
	{
		FWorldBuilderModelPart Part;
		Part.SkeletalMesh = Skeletal->GetSkeletalMeshAsset();
		Part.Transform = FTransform(FQuat::Identity, FVector::ZeroVector, WorldBuilderObjectModelPrivate::GetAnimatedScale(*Skeletal))
			* Skeletal->GetComponentTransform();
		CopyLook(*Skeletal, Part);
		Model.Bounds += Part.SkeletalMesh->GetBounds().GetBox().TransformBy(Part.Transform);
		Model.Parts.Add(MoveTemp(Part));
	}
}

USceneComponent* UWorldBuilderModelLibrary::CreatePartComponent(AActor& Owner, const FWorldBuilderModelPart& Part)
{
	if (Part.Decal.GetIsDecal())
	{
		UDecalComponent* const Decal = NewObject<UDecalComponent>(&Owner, NAME_None, RF_Transient);
		Decal->SetMobility(EComponentMobility::Movable);
		WorldBuilderDoodads::SetupDecal(*Decal, Part.Decal);
		Decal->RegisterComponent();
		return Decal;
	}
	UMeshComponent* const Component = WorldBuilderObjectModelPrivate::CreateMesh(Owner, Part);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetReceivesDecals(Part.bReceivesDecals);
	for (int32 Index = 0; Index < Part.Materials.Num(); ++Index)
	{
		Component->SetMaterial(Index, Part.Materials[Index]);
	}
	for (int32 Index = 0; Index < Part.CustomPrimitiveData.Num(); ++Index)
	{
		Component->SetCustomPrimitiveDataFloat(Index, Part.CustomPrimitiveData[Index]);
	}
	Component->RegisterComponent();
	return Component;
}
