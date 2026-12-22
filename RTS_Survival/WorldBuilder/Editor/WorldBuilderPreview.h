// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class ASceneCapture2D;
class USceneCaptureComponent2D;
class UTexture2D;
class UTextureRenderTarget2D;

/** The top-down picture that map lists and the skirmish lobby show; +X (north) is up. */
namespace WorldBuilderPreview
{
	/**
	 * @param World World that shows the map.
	 * @param HalfExtentCm Half the size of the map.
	 * @param Hidden Left out of the picture: the builder's guide lines.
	 * @return PNG file content, or nothing when the capture failed.
	 */
	TArray<uint8> Capture(UWorld& World, float HalfExtentCm, UPrimitiveComponent* Hidden);
	/** @return A camera high above the middle of the map that looks straight down. */
	ASceneCapture2D* SpawnCamera(UWorld& World);
	void SetUpCapture(USceneCaptureComponent2D& Capture, UTextureRenderTarget2D& Target, float HalfExtentCm);
	UTexture2D* MakeTexture(const TArray<uint8>& Png);
}
