// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSAudioCameraPawn.h"

#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Player/Camera/CameraPawn.h"
#include "RTS_Survival/Player/CPPController.h"

const APawn* RTSAudioCameraPawn::Find(const APlayerController* PlayerController)
{
	if (not IsValid(PlayerController))
	{
		return nullptr;
	}
	const ACPPController* const RTSController = Cast<ACPPController>(PlayerController);
	const APawn* const CameraPawn = IsValid(RTSController) ? RTSController->GetCameraPawn() : nullptr;
	return IsValid(CameraPawn) ? CameraPawn : PlayerController->GetPawn();
}
