// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertDeathWarmUp.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"

namespace VelbertDeathWarmUpNumbers
{
	// One piece lies deep below one corner of the map, the other hangs high above the opposite one. Nobody ever sees them, but
	// the box round both holds every camera: never out of view, never hidden behind the ground.
	const FVector FarCorner(100000., 100000., 50000.);
	// The renderer runs up to three frames behind the game.
	constexpr uint64 DrawnFrames = 5;
	constexpr double GiveUpSeconds = 60.;
	// Of the roots: the cell they belong to.
	constexpr int32 DataFloats = 2;
}

void FVelbertDeathWarmUp::Add(AActor& Holder, UStaticMesh* const Model, UMaterialInterface* const Skin)
{
	using namespace VelbertDeathWarmUpNumbers;
	if (not FApp::CanEverRender() || not IsValid(Model))
	{
		return;
	}
	// The same kind of component with the same switches as the skin and the roots: the driver's preparation depends on them.
	UInstancedStaticMeshComponent* const Component = NewObject<UInstancedStaticMeshComponent>(&Holder, NAME_None, RF_Transient);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(false);
	Component->bReceivesDecals = false;
	Component->bAffectDistanceFieldLighting = false;
	(void)Component->SetStaticMesh(Model);
	for (int32 Slot = 0; IsValid(Skin) && Slot < Model->GetStaticMaterials().Num(); ++Slot)
	{
		Component->SetMaterial(Slot, Skin);
	}
	Component->SetNumCustomDataFloats(DataFloats);
	Component->SetWorldLocation(Holder.GetActorLocation());
	(void)Component->AddInstance(FTransform(-FarCorner));
	(void)Component->AddInstance(FTransform(FarCorner));
	// Keeps it alive.
	Holder.AddInstanceComponent(Component);
	Component->RegisterComponent();
	M_Pieces.Add({Component, FPlatformTime::Seconds(), GFrameCounter});
}

bool FVelbertDeathWarmUp::GetIsMissing(const UInstancedStaticMeshComponent& Component)
{
	if (not Component.IsRegistered() || Component.IsPSOPrecaching())
	{
		return true;
	}
	for (int32 Slot = 0; Slot < Component.GetNumMaterials(); ++Slot)
	{
		const UMaterialInterface* const Skin = Component.GetMaterial(Slot);
		if (IsValid(Skin) && Skin->IsCompiling())
		{
			return true;
		}
	}
	return false;
}

bool FVelbertDeathWarmUp::Update()
{
	using namespace VelbertDeathWarmUpNumbers;
	for (int32 Index = M_Pieces.Num() - 1; Index >= 0; --Index)
	{
		FPiece& Piece = M_Pieces[Index];
		UInstancedStaticMeshComponent* const Component = Piece.Component.Get();
		if (IsValid(Component))
		{
			Piece.MissingFrame = GetIsMissing(*Component) ? GFrameCounter : Piece.MissingFrame;
			const bool bIsDrawn = GFrameCounter - Piece.MissingFrame >= DrawnFrames;
			if (not bIsDrawn && FPlatformTime::Seconds() - Piece.StartSeconds < GiveUpSeconds)
			{
				continue;
			}
			Component->DestroyComponent();
		}
		M_Pieces.RemoveAt(Index);
	}
	return M_Pieces.IsEmpty();
}

void FVelbertDeathWarmUp::Stop()
{
	for (const FPiece& Piece : M_Pieces)
	{
		if (UInstancedStaticMeshComponent* const Component = Piece.Component.Get())
		{
			Component->DestroyComponent();
		}
	}
	M_Pieces.Reset();
}
