// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderShotPictures.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderShotPicturesPrivate
{
	constexpr int32 PictureWidth = 192;
	constexpr int32 PictureHeight = 108;
	constexpr int32 CapturesPerPicture = 4;
	constexpr double GroundClearanceCm = 150.0;

	/** @return Where the camera of the builder stands for this view. */
	FTransform GetEye(const FWorldBuilderView& View, const UWorldBuilderTerrain& Terrain)
	{
		const FVector Focus(View.Focus, Terrain.GetGroundZ(FVector(View.Focus, 0.0)));
		FVector Eye = Focus - FRotator(View.Pitch, View.Yaw, 0.0).Vector() * View.DistanceCm;
		Eye.Z = FMath::Max<double>(Eye.Z, Terrain.GetGroundZ(Eye) + GroundClearanceCm);
		return FTransform((Focus - Eye).Rotation(), Eye);
	}
}

FWorldBuilderShotPicture& UWorldBuilderShotPictures::FindOrAdd(const FWorldBuilderView& View)
{
	using namespace WorldBuilderShotPicturesPrivate;
	if (FWorldBuilderShotPicture* const Known = M_Pictures.FindByPredicate(
		[&View](const FWorldBuilderShotPicture& Each) { return Each.View == View; }))
	{
		return *Known;
	}
	// A shot that is dragged around would otherwise leave a picture for every place.
	FWorldBuilderShotPicture* Free = M_Pictures.FindByPredicate([](const FWorldBuilderShotPicture& Each) { return not Each.bIsUsed; });
	if (not Free)
	{
		Free = &M_Pictures.AddDefaulted_GetRef();
		Free->Picture = UKismetRenderingLibrary::CreateRenderTarget2D(M_Editor, PictureWidth, PictureHeight, RTF_RGBA8_SRGB);
	}
	Free->View = View;
	Free->CapturesLeft = CapturesPerPicture;
	return *Free;
}

void UWorldBuilderShotPictures::Update(const int32 Film)
{
	if (not IsValid(M_Editor) || not M_Editor->GetIsReady() || not FApp::CanEverRender())
	{
		return;
	}
	const TArray<FWorldBuilderShot>& Shots = M_Editor->GetDocument()->Mission.Shots;
	for (FWorldBuilderShotPicture& Each : M_Pictures)
	{
		Each.bIsUsed = Shots.ContainsByPredicate([Film, &Each](const FWorldBuilderShot& Shot)
		{
			return Shot.Flight == Film && WorldBuilderShots::GetStartView(Shot) == Each.View;
		});
	}
	for (const FWorldBuilderShot& Shot : Shots)
	{
		if (Shot.Flight == Film)
		{
			FindOrAdd(WorldBuilderShots::GetStartView(Shot)).bIsUsed = true;
		}
	}
	FWorldBuilderShotPicture* const Next = M_Pictures.FindByPredicate([](const FWorldBuilderShotPicture& Each)
	{
		return Each.bIsUsed && Each.CapturesLeft > 0;
	});
	if (Next)
	{
		TakePicture(*Next);
	}
}

void UWorldBuilderShotPictures::TakePicture(FWorldBuilderShotPicture& Picture)
{
	--Picture.CapturesLeft;
	UWorld* const World = M_Editor->GetWorld();
	if (not IsValid(M_Camera) && IsValid(World))
	{
		M_Camera = World->SpawnActor<ASceneCapture2D>();
	}
	if (not IsValid(M_Camera) || not IsValid(Picture.Picture) || not IsValid(M_Editor->GetTerrain()))
	{
		return;
	}
	USceneCaptureComponent2D& Capture = *M_Camera->GetCaptureComponent2D();
	Capture.TextureTarget = Picture.Picture;
	Capture.CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture.bCaptureEveryFrame = false;
	Capture.bCaptureOnMovement = false;
	Capture.bAlwaysPersistRenderingState = true;
	Capture.ShowFlags.SetMotionBlur(false);
	Capture.HiddenComponents.Reset();
	Capture.HideComponent(M_Editor->GetStage()->GetLines());
	M_Camera->SetActorTransform(WorldBuilderShotPicturesPrivate::GetEye(Picture.View, *M_Editor->GetTerrain()));
	Capture.CaptureScene();
}

UTextureRenderTarget2D* UWorldBuilderShotPictures::Find(const FWorldBuilderShot& Shot) const
{
	const FWorldBuilderShotPicture* const Known = M_Pictures.FindByPredicate([&Shot](const FWorldBuilderShotPicture& Each)
	{
		return Each.View == WorldBuilderShots::GetStartView(Shot) && Each.CapturesLeft < WorldBuilderShotPicturesPrivate::CapturesPerPicture;
	});
	return Known ? Known->Picture : nullptr;
}

void UWorldBuilderShotPictures::Close()
{
	if (IsValid(M_Camera))
	{
		M_Camera->Destroy();
	}
	M_Camera = nullptr;
	for (const FWorldBuilderShotPicture& Each : M_Pictures)
	{
		if (IsValid(Each.Picture))
		{
			UKismetRenderingLibrary::ReleaseRenderTarget2D(Each.Picture);
		}
	}
	M_Pictures.Reset();
}
