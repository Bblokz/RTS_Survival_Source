// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPreview.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace WorldBuilderPreviewPrivate
{
	constexpr int32 PictureSize = 512;
	constexpr double CameraHeightCm = 60000.0;
	constexpr float DownPitch = -90.f;
	// The first pictures only let the exposure settle.
	constexpr int32 CapturesUntilExposed = 4;
	// The picture is brightened until this share of its pixels is darker than TargetBrightness.
	constexpr double BrightShare = 0.98;
	constexpr double TargetBrightness = 215.0;
	constexpr double MaxGain = 4.0;

	/** @return Whether the picture is a PNG no larger than the builder's own; a shared file can hold anything. */
	bool GetHasSafeSize(const TArray<uint8>& Png)
	{
		constexpr uint8 Signature[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
		constexpr int32 WidthOffset = 16;
		constexpr int32 HeightOffset = 20;
		constexpr int32 HeaderBytes = 24;
		if (Png.Num() < HeaderBytes || FMemory::Memcmp(Png.GetData(), Signature, sizeof(Signature)) != 0)
		{
			return false;
		}
		const auto ReadNumber = [&Png](const int32 Offset)
		{
			return static_cast<uint32>(Png[Offset]) << 24 | Png[Offset + 1] << 16 | Png[Offset + 2] << 8 | Png[Offset + 3];
		};
		return ReadNumber(WidthOffset) <= PictureSize && ReadNumber(HeightOffset) <= PictureSize;
	}

	/** Low suns and night light leave a map picture too dark to read in a list. */
	void Brighten(TArray<FColor>& Pixels)
	{
		constexpr int32 LevelCount = 256;
		int32 Histogram[LevelCount] = {};
		for (const FColor& Pixel : Pixels)
		{
			++Histogram[FMath::Max3(Pixel.R, Pixel.G, Pixel.B)];
		}
		int32 Level = 0;
		for (int32 Seen = Histogram[0]; Level < LevelCount - 1 && Seen < Pixels.Num() * BrightShare; Seen += Histogram[Level])
		{
			++Level;
		}
		const double Gain = FMath::Clamp(TargetBrightness / FMath::Max(Level, 1), 1.0, MaxGain);
		const auto Apply = [Gain](const uint8 Value)
		{
			return static_cast<uint8>(FMath::Min<int32>(FMath::RoundToInt32(Value * Gain), MAX_uint8));
		};
		for (FColor& Pixel : Pixels)
		{
			Pixel = FColor(Apply(Pixel.R), Apply(Pixel.G), Apply(Pixel.B), MAX_uint8);
		}
	}
}

ASceneCapture2D* WorldBuilderPreview::SpawnCamera(UWorld& World)
{
	using namespace WorldBuilderPreviewPrivate;
	const FRotator NorthUp(DownPitch, 0.0, 0.0);
	return World.SpawnActor<ASceneCapture2D>(FVector(0.0, 0.0, CameraHeightCm), NorthUp);
}

void WorldBuilderPreview::SetUpCapture(USceneCaptureComponent2D& Capture, UTextureRenderTarget2D& Target,
                                       const float HalfExtentCm)
{
	Capture.TextureTarget = &Target;
	Capture.ProjectionType = ECameraProjectionMode::Orthographic;
	Capture.OrthoWidth = HalfExtentCm * 2.f;
	Capture.CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture.bCaptureEveryFrame = false;
	Capture.bCaptureOnMovement = false;
	// Seen from this height the fog would hide the ground.
	Capture.ShowFlags.SetFog(false);
	Capture.ShowFlags.SetVolumetricFog(false);
	Capture.ShowFlags.SetMotionBlur(false);
	Capture.bAlwaysPersistRenderingState = true;
}

TArray<uint8> WorldBuilderPreview::Capture(UWorld& World, const float HalfExtentCm, UPrimitiveComponent* const Hidden)
{
	using namespace WorldBuilderPreviewPrivate;
	TArray<uint8> Png;
	if (not FApp::CanEverRender())
	{
		// Without a graphics card there is no picture; the automatic tests run like that.
		return Png;
	}
	ASceneCapture2D* const Camera = SpawnCamera(World);
	UTextureRenderTarget2D* const Target = UKismetRenderingLibrary::CreateRenderTarget2D(
		&World, PictureSize, PictureSize, RTF_RGBA8_SRGB);
	if (not IsValid(Camera) || not IsValid(Target))
	{
		RTSFunctionLibrary::ReportError(TEXT("World builder: could not take the map picture."));
		return Png;
	}
	SetUpCapture(*Camera->GetCaptureComponent2D(), *Target, HalfExtentCm);
	Camera->GetCaptureComponent2D()->HideComponent(Hidden);
	for (int32 Index = 0; Index < CapturesUntilExposed; ++Index)
	{
		Camera->GetCaptureComponent2D()->CaptureScene();
	}
	TArray<FColor> Pixels;
	const bool bIsRead = Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
	Camera->Destroy();
	UKismetRenderingLibrary::ReleaseRenderTarget2D(Target);
	if (not bIsRead || Pixels.Num() != PictureSize * PictureSize)
	{
		return Png;
	}
	Brighten(Pixels);
	TArray64<uint8> Compressed;
	FImageUtils::PNGCompressImageArray(PictureSize, PictureSize, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()),
	                                   Compressed);
	Png.Append(Compressed.GetData(), static_cast<int32>(Compressed.Num()));
	return Png;
}

UTexture2D* WorldBuilderPreview::MakeTexture(const TArray<uint8>& Png)
{
	return WorldBuilderPreviewPrivate::GetHasSafeSize(Png) ? FImageUtils::ImportBufferAsTexture2D(Png) : nullptr;
}
