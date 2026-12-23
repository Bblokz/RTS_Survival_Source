#include "B4HowitzerCaptureRig.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/PointLight.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Misc/CommandLine.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSB4Capture, Log, All);

namespace B4HowitzerCaptureRigPrivate
{
	constexpr int32 PictureWidth = 1280;
	constexpr int32 PictureHeight = 720;
	constexpr float FillLightIntensity = 60000.f;
	constexpr float FillLightRadius = 4000.f;
	constexpr float FillLightHeightAboveCamera = 150.f;

	bool GetVectorFromText(const FString& Text, FVector& OutVector)
	{
		TArray<FString> Numbers;
		if (Text.ParseIntoArray(Numbers, TEXT(",")) != 3)
		{
			return false;
		}
		OutVector = FVector(FCString::Atof(*Numbers[0]), FCString::Atof(*Numbers[1]), FCString::Atof(*Numbers[2]));
		return true;
	}

	/**
	 * @brief Lets a run look closer or from another side without a new build:
	 * -CaptureViews="name:x,y,z:x,y,z:fov;name:..." (camera, look-at point, field of view) replaces the test's own views.
	 */
	TArray<FB4HowitzerCameraView> GetViewsFromCommandLine()
	{
		TArray<FB4HowitzerCameraView> Views;
		FString Text;
		constexpr bool bStopOnSeparator = false;
		if (not FParse::Value(FCommandLine::Get(), TEXT("CaptureViews="), Text, bStopOnSeparator))
		{
			return Views;
		}
		TArray<FString> Entries;
		Text.TrimQuotes().ParseIntoArray(Entries, TEXT(";"));
		for (const FString& Entry : Entries)
		{
			TArray<FString> Fields;
			FB4HowitzerCameraView View;
			if (Entry.ParseIntoArray(Fields, TEXT(":")) != 4 || not GetVectorFromText(Fields[1], View.Location)
				|| not GetVectorFromText(Fields[2], View.LookAt))
			{
				UE_LOG(LogRTSB4Capture, Warning, TEXT("RTS_B4_TEST cannot read capture view '%s'"), *Entry);
				continue;
			}
			View.Name = Fields[0];
			View.FieldOfView = FCString::Atof(*Fields[3]);
			Views.Add(View);
		}
		return Views;
	}
}

bool FB4HowitzerCaptureRig::Init(UWorld& World, const FString& Directory)
{
	using namespace B4HowitzerCaptureRigPrivate;
	M_Directory = Directory;
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASceneCapture2D* Camera = World.SpawnActor<ASceneCapture2D>(ASceneCapture2D::StaticClass(), FTransform::Identity,
	                                                             SpawnParameters);
	UTextureRenderTarget2D* RenderTarget = UKismetRenderingLibrary::CreateRenderTarget2D(
		&World, PictureWidth, PictureHeight, RTF_RGBA8_SRGB);
	if (not IsValid(Camera) || not IsValid(RenderTarget))
	{
		UE_LOG(LogRTSB4Capture, Warning, TEXT("RTS_B4_TEST capture rig could not be created"));
		return false;
	}
	USceneCaptureComponent2D* Capture = Camera->GetCaptureComponent2D();
	Capture->TextureTarget = RenderTarget;
	Capture->CaptureSource = SCS_FinalColorLDR;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	// The fog of war is a post-process material; the pictures show the units, not what the player may see.
	Capture->ShowFlags.SetPostProcessMaterial(false);
	// -CaptureExposureBias=<stops> brightens pictures taken under a map's low evening sun.
	float ExposureBias = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("CaptureExposureBias="), ExposureBias))
	{
		Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
		Capture->PostProcessSettings.AutoExposureBias = ExposureBias;
		Capture->PostProcessBlendWeight = 1.f;
	}
	M_Camera = Camera;
	M_RenderTarget.Reset(RenderTarget);
	APointLight* FillLight = World.SpawnActor<APointLight>(APointLight::StaticClass(), FTransform::Identity, SpawnParameters);
	if (IsValid(FillLight))
	{
		UPointLightComponent* Light = Cast<UPointLightComponent>(FillLight->GetLightComponent());
		Light->SetMobility(EComponentMobility::Movable);
		// -CaptureFillLight=<factor> brightens the side that faces the camera.
		float FillLightFactor = 1.f;
		FParse::Value(FCommandLine::Get(), TEXT("CaptureFillLight="), FillLightFactor);
		Light->SetIntensity(FillLightIntensity * FillLightFactor);
		Light->SetAttenuationRadius(FillLightRadius);
		Light->SetCastShadows(false);
		M_FillLight = FillLight;
	}
	UE_LOG(LogRTSB4Capture, Display, TEXT("RTS_B4_TEST capture rig writing to %s"), *Directory);
	return true;
}

void FB4HowitzerCaptureRig::CaptureViews(UWorld& World, const FTransform& Frame,
                                         const TArray<FB4HowitzerCameraView>& Views, const FString& Label) const
{
	if (not GetIsEnabled())
	{
		return;
	}
	USceneCaptureComponent2D* Capture = M_Camera->GetCaptureComponent2D();
	const TArray<FB4HowitzerCameraView> CommandLineViews = B4HowitzerCaptureRigPrivate::GetViewsFromCommandLine();
	for (const FB4HowitzerCameraView& View : CommandLineViews.IsEmpty() ? Views : CommandLineViews)
	{
		const FVector CameraLocation = Frame.TransformPosition(View.Location);
		const FVector LookAtLocation = Frame.TransformPosition(View.LookAt);
		M_Camera->SetActorLocationAndRotation(CameraLocation, (LookAtLocation - CameraLocation).Rotation());
		if (M_FillLight.IsValid())
		{
			M_FillLight->SetActorLocation(CameraLocation + FVector(0.f, 0.f, B4HowitzerCaptureRigPrivate::FillLightHeightAboveCamera));
		}
		Capture->FOVAngle = View.FieldOfView;
		Capture->CaptureScene();
		const FString FileName = FString::Printf(TEXT("%s_%s.png"), *Label, *View.Name);
		UKismetRenderingLibrary::ExportRenderTarget(&World, M_RenderTarget.Get(), M_Directory, FileName);
	}
}

#endif
