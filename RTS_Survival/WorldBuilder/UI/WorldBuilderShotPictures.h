// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"

#include "WorldBuilderShotPictures.generated.h"

class ASceneCapture2D;
class UTextureRenderTarget2D;
class UWorldBuilderEditor;

/** A small picture of what a camera sees. */
USTRUCT()
struct FWorldBuilderShotPicture
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UTextureRenderTarget2D> Picture = nullptr;

	FWorldBuilderView View;
	// The exposure settles over a few captures.
	int32 CapturesLeft = 0;
	bool bIsUsed = false;
};

/** Takes the pictures on the pieces of the camera row: of the first view of each shot, a little in each frame. */
UCLASS()
class UWorldBuilderShotPictures : public UObject
{
	GENERATED_BODY()

public:
	void InitPictures(UWorldBuilderEditor& Editor) { M_Editor = &Editor; }
	/** Looks which shots changed and takes at most one picture. Call it in each frame in which nothing else needs the time. */
	void Update(int32 Film);
	/** @return Null while there is none yet. */
	UTextureRenderTarget2D* Find(const FWorldBuilderShot& Shot) const;
	/** Call before the cutting room closes. */
	void Close();

private:
	FWorldBuilderShotPicture& FindOrAdd(const FWorldBuilderView& View);
	void TakePicture(FWorldBuilderShotPicture& Picture);

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	TObjectPtr<ASceneCapture2D> M_Camera = nullptr;

	UPROPERTY()
	TArray<FWorldBuilderShotPicture> M_Pictures;
};
