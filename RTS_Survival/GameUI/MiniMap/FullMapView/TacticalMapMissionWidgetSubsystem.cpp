// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TacticalMapMissionWidgetSubsystem.h"

#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UTacticalMapMissionWidgetSubsystem* UTacticalMapMissionWidgetSubsystem::Get(const UObject* const WorldContextObject)
{
	const UWorld* const World = IsValid(WorldContextObject) ? WorldContextObject->GetWorld() : nullptr;
	return IsValid(World) ? World->GetSubsystem<UTacticalMapMissionWidgetSubsystem>() : nullptr;
}

void UTacticalMapMissionWidgetSubsystem::Deinitialize()
{
	DropMissionWidget();
	Super::Deinitialize();
}

void UTacticalMapMissionWidgetSubsystem::ShowMissionWidget(UUserWidget* const MissionWidget)
{
	if (not IsValid(MissionWidget))
	{
		RTSFunctionLibrary::ReportError("The tactical map got no valid mission widget."
			"\nAt function: UTacticalMapMissionWidgetSubsystem::ShowMissionWidget");
		return;
	}
	if (M_MissionWidget == MissionWidget)
	{
		return;
	}
	DropMissionWidget();
	M_MissionWidget = MissionWidget;
}

void UTacticalMapMissionWidgetSubsystem::RemoveMissionWidget(const UUserWidget* const MissionWidget)
{
	if (M_MissionWidget == MissionWidget)
	{
		DropMissionWidget();
	}
}

void UTacticalMapMissionWidgetSubsystem::DropMissionWidget()
{
	if (IsValid(M_MissionWidget))
	{
		M_MissionWidget->RemoveFromParent();
	}
	M_MissionWidget = nullptr;
}
