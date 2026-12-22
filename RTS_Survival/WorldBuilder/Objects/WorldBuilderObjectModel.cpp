// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectModel.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "PreviewScene.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"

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
	FWorldBuilderObjectModel Model;
	UClass* const ActorClass = Entry.ActorClass.LoadSynchronous();
	if (not IsValid(ActorClass))
	{
		return Model;
	}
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
	UWorld* const World = M_HiddenWorld->GetWorld();
	// Crop fields, scrub and gates leave their meshes to BeginPlay in a game world, and that never comes here. The world
	// cannot be an editor preview all the time: the engine then expects the editor to be there.
	const TGuardValue<TEnumAsByte<EWorldType::Type>> PreviewWhileBuilding(World->WorldType, EWorldType::EditorPreview);
	AActor* const Actor = World->SpawnActor<AActor>(ActorClass, FTransform::Identity, SpawnParameters);
	if (not IsValid(Actor))
	{
		return Model;
	}
	constexpr bool bIncludeChildActors = true;
	Actor->ForEachComponent<UPrimitiveComponent>(bIncludeChildActors, [&Model](const UPrimitiveComponent* Component)
	{
		AddParts(*Component, Model);
	});
	Actor->Destroy();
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
		Part.Transform = Skeletal->GetComponentTransform();
		CopyLook(*Skeletal, Part);
		Model.Bounds += Part.SkeletalMesh->GetBounds().GetBox().TransformBy(Part.Transform);
		Model.Parts.Add(MoveTemp(Part));
	}
}

UMeshComponent* UWorldBuilderModelLibrary::CreatePartComponent(AActor& Owner, const FWorldBuilderModelPart& Part)
{
	UMeshComponent* Component = nullptr;
	if (IsValid(Part.StaticMesh))
	{
		UStaticMeshComponent* const Static = NewObject<UStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
		Static->SetStaticMesh(Part.StaticMesh);
		Component = Static;
	}
	else
	{
		USkeletalMeshComponent* const Skeletal = NewObject<USkeletalMeshComponent>(&Owner, NAME_None, RF_Transient);
		Skeletal->SetSkeletalMeshAsset(Part.SkeletalMesh);
		// It stands in its reference pose.
		Skeletal->SetComponentTickEnabled(false);
		Component = Skeletal;
	}
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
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
