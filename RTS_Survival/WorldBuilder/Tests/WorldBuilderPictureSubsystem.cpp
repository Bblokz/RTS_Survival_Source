// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPictureSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/SceneCaptureComponent2D.h"
#include "ContentStreaming.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "ImageUtils.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Landscape.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderBrush.h"
#include "Components/DirectionalLightComponent.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderLight.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldBuilderPictures, Log, All);

namespace WorldBuilderPicturePrivate
{
	const TCHAR* const FolderArgument = TEXT("RTSWorldBuilderPictures=");
	const TCHAR* const ObjectsSwitch = TEXT("RTSWorldBuilderPictureObjects");
	const TCHAR* const ModelsArgument = TEXT("RTSWorldBuilderPictureModels=");
	constexpr double SettleSeconds = 6.0;
	constexpr int32 FramesPerPicture = 24;
	const FIntPoint SquareSize(192, 192);
	const FIntPoint WideSize(448, 252);
	constexpr float FieldOfView = 30.f;
	constexpr float CameraPitch = -32.f;
	constexpr float CameraYaw = 35.f;
	// From behind the left shoulder of the camera, so objects show their lit side.
	constexpr float ObjectSunPitch = -42.f;
	constexpr float ObjectSunYaw = CameraYaw + 50.f;
	constexpr float LayerPitch = -50.f;
	constexpr double LayerDistanceCm = 4200.0;
	constexpr double LandscapeDistanceCm = 26000.0;
	constexpr double ObjectMargin = 1.12;

	/** @return A catalog with one entry for each line "id class path" of the file. */
	UWorldBuilderCatalog* MakeCatalog(UObject& Outer, const FString& ListFile)
	{
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *ListFile);
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(&Outer);
		for (const FString& Line : Lines)
		{
			FString Id;
			FString ClassPath;
			if (Line.Split(TEXT(" "), &Id, &ClassPath))
			{
				FWorldBuilderCatalogEntry& Entry = Catalog->Entries.AddDefaulted_GetRef();
				Entry.Id = FName(Id);
				Entry.ActorClass = TSoftClassPtr<AActor>(FSoftObjectPath(ClassPath));
			}
		}
		return Catalog;
	}

	bool GetIsCompilingShaders()
	{
#if WITH_EDITOR
		return GShaderCompilingManager && GShaderCompilingManager->IsCompiling();
#else
		return false;
#endif
	}
}

bool UWorldBuilderPictureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	FString Folder;
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Value(FCommandLine::Get(), WorldBuilderPicturePrivate::FolderArgument, Folder);
}

TStatId UWorldBuilderPictureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderPictureSubsystem, STATGROUP_Tickables);
}

void UWorldBuilderPictureSubsystem::Tick(const float DeltaTime)
{
	using namespace WorldBuilderPicturePrivate;
	if (not GetWorld()->HasBegunPlay())
	{
		return;
	}
	M_StartSeconds = M_StartSeconds > 0.0 ? M_StartSeconds : FPlatformTime::Seconds();
	if (FPlatformTime::Seconds() - M_StartSeconds < SettleSeconds)
	{
		return;
	}
	const bool bIsReady = M_Pictures.Num() > 0 || Init();
	if (not bIsReady || not M_Pictures.IsValidIndex(M_NextPicture))
	{
		UE_LOG(LogRTSWorldBuilderPictures, Display, TEXT("RTS_WORLDBUILDER_PICTURES made %d of %d"), M_NextPicture,
		       M_Pictures.Num());
		FPlatformMisc::RequestExit(false);
		return;
	}
	if (M_FramesInPicture == 0)
	{
		M_Pictures[M_NextPicture].Prepare();
		PointCamera(M_Pictures[M_NextPicture]);
	}
	constexpr float StreamSeconds = 0.f;
	IStreamingManager::Get().StreamAllResources(StreamSeconds);
	if (GetIsCompilingShaders())
	{
		M_FramesInPicture = 1;
		return;
	}
	if (++M_FramesInPicture < FramesPerPicture)
	{
		return;
	}
	SavePicture(M_Pictures[M_NextPicture]);
	M_FramesInPicture = 0;
	++M_NextPicture;
}

bool UWorldBuilderPictureSubsystem::Init()
{
	using namespace WorldBuilderPicturePrivate;
	FParse::Value(FCommandLine::Get(), FolderArgument, M_Folder);
	FString Error;
	M_Terrain = NewObject<UWorldBuilderTerrain>(this);
	constexpr int32 AllComponents = 0;
	FString ModelList;
	const bool bHasModelList = FParse::Value(FCommandLine::Get(), ModelsArgument, ModelList);
	// Units look along X, away from the camera.
	constexpr float FacingCamera = 180.f;
	M_ObjectYaw = bHasModelList ? FacingCamera : 0.f;
	M_Catalog = bHasModelList ? MakeCatalog(*this, ModelList) : UWorldBuilderCatalog::Get();
	if (not M_Terrain->Bind(UWorldBuilderTerrain::FindLandscape(*GetWorld()), AllComponents, Error) || not IsValid(M_Catalog))
	{
		UE_LOG(LogRTSWorldBuilderPictures, Error, TEXT("RTS_WORLDBUILDER_PICTURES could not start: %s"), *Error);
		return false;
	}
	M_Terrain->ApplyAll();
	M_Stage = GetWorld()->SpawnActor<AWorldBuilderObjectStage>();
	M_Stage->Init(*M_Catalog, *M_Terrain);
	M_Camera = GetWorld()->SpawnActor<ASceneCapture2D>();
	USceneCaptureComponent2D* const Capture = M_Camera->GetCaptureComponent2D();
	Capture->FOVAngle = FieldOfView;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	// Shadows and light settle over several frames.
	Capture->bCaptureEveryFrame = true;
	Capture->bAlwaysPersistRenderingState = true;
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	Capture->ShowFlags.SetMotionBlur(false);
	if (bHasModelList || FParse::Param(FCommandLine::Get(), ObjectsSwitch))
	{
		AddObjectPictures();
		return true;
	}
	AddLayerPictures();
	AddLandscapePicture(GetWorld()->GetOutermost()->GetName().Replace(TEXT("WB_Template_"), TEXT("")));
	return true;
}

void UWorldBuilderPictureSubsystem::AddLayerPictures()
{
	const FString Landscape = FPaths::GetBaseFilename(
		GetWorld()->GetOutermost()->GetName().Replace(TEXT("WB_Template_"), TEXT("")));
	const TArray<FName>& Layers = M_Terrain->GetData().GetLayerNames();
	for (int32 Layer = 0; Layer < Layers.Num(); ++Layer)
	{
		FPicture& Picture = M_Pictures.AddDefaulted_GetRef();
		Picture.Name = FString::Printf(TEXT("Layer_%s_%s"), *Landscape, *Layers[Layer].ToString());
		Picture.Size = WorldBuilderPicturePrivate::SquareSize;
		Picture.DistanceCm = WorldBuilderPicturePrivate::LayerDistanceCm;
		Picture.Prepare = [this, Layer]
		{
			FWorldBuilderTerrainData& Data = M_Terrain->GetMutableData();
			for (int32 Index = 0; Index < Data.GetHeights().Num(); ++Index)
			{
				Data.SetLayerWeight(Layer, Index, FWorldBuilderTerrainData::FullWeight);
			}
			M_Terrain->ApplyWeights(Data.GetVertexRect());
		};
	}
}

void UWorldBuilderPictureSubsystem::AddLandscapePicture(const FString& LandscapeId)
{
	FPicture& Picture = M_Pictures.AddDefaulted_GetRef();
	Picture.Name = TEXT("Landscape_") + FPaths::GetBaseFilename(LandscapeId);
	Picture.Size = WorldBuilderPicturePrivate::WideSize;
	Picture.DistanceCm = WorldBuilderPicturePrivate::LandscapeDistanceCm;
	Picture.Prepare = [this]
	{
		FWorldBuilderTerrainData& Data = M_Terrain->GetMutableData();
		FRandomStream Random(7);
		for (int32 Index = 0; Index < Data.GetHeights().Num(); ++Index)
		{
			Data.SetLayerWeight(0, Index, FWorldBuilderTerrainData::FullWeight);
		}
		constexpr int32 Patches = 60;
		constexpr double SpreadVertices = 75.0;
		const FVector2D Centre = FVector2D(Data.GetQuadCount()) * 0.5;
		for (int32 Patch = 0; Patch < Patches; ++Patch)
		{
			FWorldBuilderBrushStamp Stamp;
			Stamp.Center = Centre + FVector2D(Random.FRandRange(-SpreadVertices, SpreadVertices),
			                                  Random.FRandRange(-SpreadVertices, SpreadVertices));
			Stamp.Radius = Random.FRandRange(8.f, 26.f);
			Stamp.Falloff = 0.9f;
			Stamp.Strength = 1.f;
			Stamp.DeltaSeconds = Random.FRandRange(0.1f, 0.5f);
			WorldBuilderBrush::Sculpt(Data, EWorldBuilderSculptMode::Raise, Stamp);
			WorldBuilderBrush::Paint(Data, Patch % Data.GetLayerCount(), Stamp);
		}
		M_Terrain->ApplyAll();
	};
}

void UWorldBuilderPictureSubsystem::AddObjectPictures()
{
	for (int32 Index = 0; Index < M_Catalog->Entries.Num(); ++Index)
	{
		const int32 PictureIndex = M_Pictures.Num();
		FPicture& Picture = M_Pictures.AddDefaulted_GetRef();
		Picture.Name = M_Catalog->Entries[Index].Id.ToString();
		Picture.Size = WorldBuilderPicturePrivate::SquareSize;
		Picture.Prepare = [this, Index, PictureIndex] { ShowObject(Index, PictureIndex); };
	}
}

void UWorldBuilderPictureSubsystem::ShowObject(const int32 EntryIndex, const int32 PictureIndex)
{
	using namespace WorldBuilderPicturePrivate;
	constexpr int32 ObjectKey = 1;
	const FWorldBuilderCatalogEntry& Entry = M_Catalog->Entries[EntryIndex];
	FWorldBuilderObject Object;
	Object.Key = ObjectKey;
	Object.CatalogId = Entry.Id;
	Object.Yaw = M_ObjectYaw;
	const FWorldBuilderDefaultLight Light = WorldBuilderLight::ReadDefaults(*GetWorld());
	if (Light.Sun.IsValid())
	{
		Light.Sun->SetWorldRotation(FRotator(ObjectSunPitch, ObjectSunYaw, 0.0));
	}
	M_Stage->SyncObject(ObjectKey, nullptr);
	M_Stage->SyncObject(ObjectKey, &Object);
	const FBox Bounds = M_Stage->GetObjectBounds(Entry.Id);
	FPicture& Picture = M_Pictures[PictureIndex];
	const double Ground = M_Terrain->GetGroundZ(FVector::ZeroVector);
	const double Radius = Bounds.IsValid ? FMath::Max(Bounds.GetExtent().Size(), 50.0) : 100.0;
	Picture.Target = FRotator(0.0, M_ObjectYaw, 0.0).RotateVector(Bounds.GetCenter()) + FVector(0.0, 0.0, Ground);
	Picture.DistanceCm = Radius * ObjectMargin / FMath::Sin(FMath::DegreesToRadians(FieldOfView * 0.5));
}

void UWorldBuilderPictureSubsystem::PointCamera(const FPicture& Picture)
{
	using namespace WorldBuilderPicturePrivate;
	const bool bIsLayer = Picture.Name.StartsWith(TEXT("Layer_"));
	const FRotator Rotation(bIsLayer ? LayerPitch : CameraPitch, CameraYaw, 0.0);
	M_Camera->SetActorLocationAndRotation(Picture.Target - Rotation.Vector() * Picture.DistanceCm, Rotation);
	if (not IsValid(M_Target) || FIntPoint(M_Target->SizeX, M_Target->SizeY) != Picture.Size)
	{
		M_Target = UKismetRenderingLibrary::CreateRenderTarget2D(this, Picture.Size.X, Picture.Size.Y, RTF_RGBA8_SRGB);
		M_Camera->GetCaptureComponent2D()->TextureTarget = M_Target;
	}
}

void UWorldBuilderPictureSubsystem::SavePicture(const FPicture& Picture) const
{
	TArray<FColor> Pixels;
	if (not M_Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels))
	{
		return;
	}
	for (FColor& Pixel : Pixels)
	{
		Pixel.A = MAX_uint8;
	}
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Picture.Size.X, Picture.Size.Y,
	                                   TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
	FFileHelper::SaveArrayToFile(Png, *FPaths::Combine(M_Folder, TEXT("T_WB_") + Picture.Name + TEXT(".png")));
}

#else

bool UWorldBuilderPictureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UWorldBuilderPictureSubsystem::Tick(const float DeltaTime)
{
}

TStatId UWorldBuilderPictureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderPictureSubsystem, STATGROUP_Tickables);
}

#endif
