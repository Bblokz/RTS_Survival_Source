// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RuinTankPictures.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogRuinTankPictures, Log, All);

namespace RuinTankPicturesPrivate
{
	constexpr double AfterSeconds = 5.;
	constexpr double GiveUpSeconds = 240.;
	constexpr int32 FallStride = 2;
	// The flash, and the hit with its dust.
	constexpr int32 FlashFrame = 1;
	constexpr int32 HitFrame = 5;
	constexpr double LookHeight = 600.;
}

bool FRuinTankPictures::GetIsWanted()
{
	return FParse::Param(FCommandLine::Get(), TEXT("RTSRuinFallPictures"));
}

bool FRuinTankPictures::GetIsWaitingForMaterials()
{
	constexpr double MostSeconds = 240.;
	return GShaderCompilingManager != nullptr && GShaderCompilingManager->GetNumRemainingJobs() > 0
		&& FPlatformTime::Seconds() - GStartTime < MostSeconds;
}

bool FRuinTankPictures::GetIsClear(const UWorld& World, const FVector& Eye, const FVector& Target, const AActor& Wanted)
{
	FHitResult Between;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinTankPictures), false);
	const bool bMeets = World.LineTraceSingleByChannel(Between, Eye, Target, ECC_Visibility, Query);
	return not bMeets || Between.GetActor() == &Wanted;
}

void FRuinTankPictures::Start(UWorld& World, const ADestructableEnvActor& House, const ATankMaster& Tank)
{
	using namespace RuinTankPicturesPrivate;
	const FVector TankPlace = Tank.GetActorLocation() + FVector(0., 0., 150.);
	const FVector Forward = Tank.GetActorForwardVector().GetSafeNormal2D();
	const FVector Along = FVector::CrossProduct(FVector::UpVector, Forward);
	FVector Wall = House.GetComponentsBoundingBox().GetClosestPointTo(TankPlace);
	Wall.Z = Tank.GetActorLocation().Z + LookHeight;
	const FVector Look = FMath::Lerp(Wall, TankPlace, 0.25);
	FVector Eye = FVector::ZeroVector;
	bool bIsClear = false;
	for (const double Up : {600., 1000., 1500., 2200.})
	{
		for (const double Side : {1300., -1300., 700., -700.})
		{
			const FVector Tried = TankPlace - Forward * 900. + Along * Side + FVector(0., 0., Up);
			if (not bIsClear)
			{
				Eye = Tried;
				bIsClear = GetIsClear(World, Tried, Wall, House) && GetIsClear(World, Tried, TankPlace, Tank);
			}
		}
	}
	ACameraActor* const Camera = World.SpawnActor<ACameraActor>(Eye, (Look - Eye).Rotation());
	if (not IsValid(Camera))
	{
		return;
	}
	Camera->GetCameraComponent()->SetFieldOfView(65.f);
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	M_Camera = Camera;
	M_House = &House;
	// The dark of ground nobody has seen is a picture over everything.
	GEngine->Exec(&World, TEXT("showflag.PostProcessMaterial 0"));
	UE_LOG(LogRuinTankPictures, Display, TEXT("RTS_RUINTANK VIEW %s clear=%d eye=%s"), *House.GetName(), bIsClear, *Eye.ToCompactString());
}

void FRuinTankPictures::HoldView(const UWorld& World) const
{
	APlayerController* const Player = World.GetFirstPlayerController();
	if (not M_Camera.IsValid() || not IsValid(Player))
	{
		return;
	}
	Player->SetViewTarget(M_Camera.Get());
	if (Player->GetHUD() != nullptr)
	{
		Player->SetCinematicMode(true, true, true, true, true);
	}
}

void FRuinTankPictures::NoteFall(const FRuinSectionEvent& Event, const bool bIsLanded, const double Seconds)
{
	if (Event.Ruin.Get() != M_House.Get() || M_StartedAt < 0.)
	{
		return;
	}
	double& At = bIsLanded ? M_LandedAt : M_LoosenedAt;
	At = At < 0. ? Seconds : At;
	UE_LOG(LogRuinTankPictures, Display, TEXT("RTS_RUINTANK FALL %s section=%d t=%.2f frame=%d shots=%d"), bIsLanded ? TEXT("landed") : TEXT("loosened"),
	       Event.Section, Seconds - M_LoosenedAt, M_Frame, M_Shots);
}

FString FRuinTankPictures::GetLabel() const
{
	using namespace RuinTankPicturesPrivate;
	if (M_Frame == 1)
	{
		return TEXT("before");
	}
	if (M_LoosenedAt >= 0.)
	{
		return M_Frame % FallStride == 0 ? TEXT("fall") : FString();
	}
	const bool bIsShot = M_FramesSinceShot == FlashFrame || M_FramesSinceShot == HitFrame;
	return bIsShot ? FString::Printf(TEXT("shot%02d"), M_Shots) : FString();
}

void FRuinTankPictures::Step(UWorld& World, const double Seconds)
{
	if (M_StartedAt < 0.)
	{
		M_StartedAt = Seconds;
	}
	++M_Frame;
	M_FramesSinceShot += M_FramesSinceShot == INDEX_NONE ? 0 : 1;
	const FString Label = GetLabel();
	if (Label.IsEmpty() || GetIsDone(Seconds))
	{
		return;
	}
	constexpr bool bShowUI = false;
	constexpr bool bAddSuffix = false;
	FString Tag = TEXT("tank");
	FParse::Value(FCommandLine::Get(), TEXT("RTSRuinFallTag="), Tag);
	const FString Name = FString::Printf(TEXT("f_%05d_%s.png"), M_Frame, *Label);
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Paris/ruins2/fall/show") / Tag / Name, bShowUI, bAddSuffix);
	UE_LOG(LogRuinTankPictures, Verbose, TEXT("RTS_RUINTANK PICTURE %s since_crack=%.2f"), *Name, M_LoosenedAt < 0. ? -1. : Seconds - M_LoosenedAt);
}

bool FRuinTankPictures::GetIsDone(const double Seconds) const
{
	using namespace RuinTankPicturesPrivate;
	const bool bLiesLongEnough = M_LandedAt >= 0. && Seconds > M_LandedAt + AfterSeconds;
	return bLiesLongEnough || (M_StartedAt >= 0. && Seconds > M_StartedAt + GiveUpSeconds);
}

#endif
