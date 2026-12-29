// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "UObject/ObjectKey.h"
#include "UObject/StrongObjectPtr.h"

class UMaterialInterface;
class UMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * @brief Until the renderer has compiled what a mesh with a new overlay needs, this project draws the whole mesh in grey
 * default material. So a twin that nobody sees asks for it first, and the real mesh gets the coat when that is ready.
 * One twin for each mesh asset, kind of component and material. Only a picture.
 * A program with the editor in it never prepares anything (PipelineStateCache::IsPSOPrecachingEnabled): there all is ready at once.
 */
class FPurpleDeathCoatWarmup
{
public:
	/**
	 * @brief The first question for a mesh starts the work.
	 * @param Mesh Component that is to wear the coat.
	 * @param Coat Overlay material or an instance of it.
	 * @return Whether the coat can go on without a grey moment, or has kept us waiting for too long.
	 */
	bool GetIsReady(const UMeshComponent& Mesh, UMaterialInterface& Coat);
	/**
	 * @brief The same for a mesh of the growth itself, before anything in the world wears it.
	 * @param Mesh Mesh asset.
	 * @param Kind Component that is going to show it.
	 * @param Materials One for each slot; null is the mesh's own.
	 */
	bool GetIsReady(UStaticMesh& Mesh, TSubclassOf<UStaticMeshComponent> Kind, TConstArrayView<UMaterialInterface*> Materials);
	void Reset() { M_Twins.Empty(); }

private:
	using FKey = TTuple<FObjectKey, FObjectKey, FObjectKey>;

	struct FTwin
	{
		// Let go of when ready.
		TStrongObjectPtr<UMeshComponent> Component;
		double StartSeconds = 0.0;
		bool bIsReady = false;
	};

	TMap<FKey, FTwin> M_Twins;

	/** @param Name What the log calls the look. */
	bool GetIsReady(const FKey& Key, TFunctionRef<UMeshComponent*()> Make, const FString& Name);
	static const UObject* GetMeshAsset(const UMeshComponent& Mesh);
	static UMeshComponent* MakeTwin(const UMeshComponent& Mesh, UMaterialInterface& Coat);
};
