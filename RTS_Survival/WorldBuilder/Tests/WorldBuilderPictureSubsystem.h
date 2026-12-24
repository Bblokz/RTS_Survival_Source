// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderPictureSubsystem.generated.h"

class ASceneCapture2D;
class AWorldBuilderObjectStage;
class UTextureRenderTarget2D;
class UWorldBuilderCatalog;
class UWorldBuilderTerrain;

/**
 * @brief Developer tool that makes the pictures of the builder's palette, started by Tools/WorldBuilder/wb_icons.sh with
 * -RTSWorldBuilderPictures=<folder> on a template map: its paint layers and landscape, and with
 * -RTSWorldBuilderPictureObjects every object of the catalog (-RTSWorldBuilderPictureDoodads: only the meshes and decals
 * without a Blueprint), or with -RTSWorldBuilderPictureModels=<file> other classes.
 */
UCLASS()
class UWorldBuilderPictureSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FPicture
	{
		FString Name;
		FIntPoint Size;
		TFunction<void()> Prepare;
		// Set by Prepare for objects, which have their size only then.
		FVector Target = FVector::ZeroVector;
		double DistanceCm = 0.0;
		float Pitch = 0.f;
	};

	bool Init();
	void AddLayerPictures();
	void AddLandscapePicture(const FString& LandscapeId);
	void AddObjectPictures(bool bOnlyDoodads);
	/** Decals show their own colours best on one plain layer. */
	void PaintPlainGround();
	void ShowObject(int32 EntryIndex, int32 PictureIndex);
	void PointCamera(const FPicture& Picture);
	void SavePicture(const FPicture& Picture) const;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_Terrain = nullptr;

	UPROPERTY()
	TObjectPtr<const UWorldBuilderCatalog> M_Catalog = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderObjectStage> M_Stage = nullptr;

	float M_ObjectYaw = 0.f;

	UPROPERTY()
	TObjectPtr<ASceneCapture2D> M_Camera = nullptr;

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> M_Target = nullptr;

	TArray<FPicture> M_Pictures;
	FString M_Folder;
	int32 M_NextPicture = 0;
	int32 M_FramesInPicture = 0;
	double M_StartSeconds = 0.0;
};
