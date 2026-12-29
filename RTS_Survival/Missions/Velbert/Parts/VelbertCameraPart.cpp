// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertCameraPart.h"

#include "RTS_Survival/Missions/Velbert/VelbertEngine.h"

#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Missions/Velbert/Data/VelbertData.h"
#include "RTS_Survival/Missions/Velbert/Director/VelbertDirector.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPlayerPart.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/Camera/CameraController/PlayerCameraController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VelbertCameraPrivate
{
	const FName BoundsTag(TEXT("VEL_CameraBounds"));
	const FName OpeningFilm(TEXT("Opening"));
}

void UVelbertCameraPart::OnBegin()
{
	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsWithTag(this, VelbertCameraPrivate::BoundsTag, Found);
	M_Box = Found.IsEmpty() ? nullptr : Found[0];
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT camera box=%d"), M_Box.IsValid());
}

void UVelbertCameraPart::ApplyCheckpoint(const FVelbertCheckpoint& Checkpoint)
{
	bM_GoesHome = true;
}

void UVelbertCameraPart::Step(const float Seconds)
{
	const FName Film = GetDirector()->GetFilm();
	if (Film != M_LastFilm)
	{
		NoteFilm(Film);
	}
	const ACPPController* const Controller = GetController();
	UPlayerCameraController* const Camera = GetCamera();
	if (not Film.IsNone() || not IsValid(Controller) || not IsValid(Camera) || not IsValid(Controller->GetCameraPawn()))
	{
		return;
	}
	const bool bIsOutside = not bM_IsLimited && not GetIsInside(Controller->GetCameraPawn()->GetActorLocation());
	if ((bM_GoesHome || bIsOutside) && not GoHome(*Controller))
	{
		return;
	}
	if (M_Box.IsValid() && not bM_IsLimited)
	{
		Limit(*Camera);
	}
}

void UVelbertCameraPart::NoteFilm(const FName Film)
{
	// Every other film gives the player the view back that they had before it.
	bM_GoesHome |= Film.IsNone() && M_LastFilm == VelbertCameraPrivate::OpeningFilm;
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT camera film=%s before=%s %s"), *Film.ToString(), *M_LastFilm.ToString(),
	       *Describe());
	M_LastFilm = Film;
}

void UVelbertCameraPart::Release()
{
	UPlayerCameraController* const Camera = GetCamera();
	if (bM_IsLimited && IsValid(Camera))
	{
		(void)Camera->RemoveAdditionalCameraBoundaryById(VelbertCameraPrivate::BoundsTag);
	}
	bM_IsLimited = false;
}

bool UVelbertCameraPart::GoHome(const ACPPController& Controller)
{
	FVector Home;
	if (not GetDirector()->GetPlayerPart()->TryGetLastHeadquartersPlace(Home))
	{
		return false;
	}
	Release();
	ACameraPawn* const Pawn = Controller.GetCameraPawn();
	FRotator North = Pawn->GetActorRotation();
	North.Yaw = 0.0;
	Controller.FocusCameraOnLocation(Home);
	Pawn->SetActorRotation(North);
	bM_GoesHome = false;
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT camera home %s"), *Describe());
	return true;
}

void UVelbertCameraPart::Limit(UPlayerCameraController& Camera)
{
	if (not GetIsInside(GetController()->GetCameraPawn()->GetActorLocation()))
	{
		// Registered now, the box would refuse every scroll.
		if (not bM_IsHomeOutsideTold)
		{
			bM_IsHomeOutsideTold = true;
			RTSFunctionLibrary::ReportError(TEXT("Velbert: the headquarters is outside VEL_CameraBounds, so the camera has no limit."));
		}
		return;
	}
	FCameraBoundaryRegistrationParams Params;
	Params.M_BoundaryId = VelbertCameraPrivate::BoundsTag;
	Params.M_BoundaryActor = M_Box.Get();
	bM_IsLimited = Camera.RegisterAdditionalCameraBoundary(Params);
	UE_LOG(LogVelbert, Display, TEXT("RTS_VELBERT camera limited %s"), *Describe());
}

bool UVelbertCameraPart::GetIsInside(const FVector& Place) const
{
	return not M_Box.IsValid() || M_Box->GetComponentsBoundingBox(true).IsInsideOrOnXY(Place);
}

ACPPController* UVelbertCameraPart::GetController() const
{
	return FRTS_Statics::GetRTSController(this);
}

UPlayerCameraController* UVelbertCameraPart::GetCamera() const
{
	const ACPPController* const Controller = GetController();
	return IsValid(Controller) ? Controller->FindComponentByClass<UPlayerCameraController>() : nullptr;
}

FString UVelbertCameraPart::Describe() const
{
	const ACPPController* const Controller = GetController();
	const APawn* const Pawn = IsValid(Controller) ? Controller->GetCameraPawn() : nullptr;
	const UPlayerCameraController* const Camera = GetCamera();
	if (not IsValid(Pawn) || not IsValid(Camera))
	{
		return TEXT("camera=none");
	}
	float ArmLength = 0.f;
	FRotator ArmRotation;
	(void)Camera->GetScriptedCameraArmState(ArmLength, ArmRotation);
	const FVector Place = Pawn->GetActorLocation();
	return FString::Printf(TEXT("camera=%.0f,%.0f,%.0f yaw=%d arm=%.0f inside=%d limited=%d"), Place.X, Place.Y, Place.Z,
	                       FMath::RoundToInt32(Pawn->GetActorRotation().Yaw), ArmLength, GetIsInside(Place), bM_IsLimited);
}
