// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/** @brief Finds the modelled organisms by name; a plain dark ball stands in for one that is not there. */
struct FPurpleDeathMeshes
{
	/** @return The mesh, null when it was never made. */
	static UStaticMesh* Find(const TCHAR* Name);
	static UMaterialInterface* FindMaterial(const TCHAR* Name);

	/**
	 * @brief Loads cover, spines and nests ahead, so the first of each does not stop a frame to load.
	 * @param WhenLoaded Called once everything is in memory.
	 * @return Holds them there.
	 */
	static TSharedPtr<FStreamableHandle> LoadDangerLooks(FStreamableDelegate WhenLoaded);

	/**
	 * @brief Puts a mesh on a component, or a ball of the size the mesh should have.
	 * @param Component Gets the mesh, its scale and, for a ball, the material.
	 * @param Name Mesh name without folder.
	 * @param HalfSize Half of the size the finished mesh has.
	 * @return True for the finished mesh.
	 */
	static bool Apply(UStaticMeshComponent& Component, const TCHAR* Name, const FVector& HalfSize);
};
