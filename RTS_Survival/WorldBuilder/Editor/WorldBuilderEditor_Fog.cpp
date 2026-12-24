// Copyright (C) Bas Blokzijl - All rights reserved.

// The local fog of the light tool: hands the mouse to FWorldBuilderFogEditor and shows its squares.

#include "WorldBuilderEditor.h"

#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "WorldBuilderFogMirror.h"

bool UWorldBuilderEditor::GetIsValidFogSheets() const
{
	if (IsValid(M_FogSheets))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_FogSheets"), TEXT("GetIsValidFogSheets"), this);
	return false;
}

void UWorldBuilderEditor::ShowFog() const
{
	if (GetIsValidFogSheets())
	{
		M_FogSheets->Sync(M_Document->Fog, M_Document->Lighting);
	}
}

void UWorldBuilderEditor::PressFog(const FWorldBuilderPointer& Pointer)
{
	if (not Pointer.bIsOnGround || not GetIsShown(EWorldBuilderLayer::Fog))
	{
		OnChanged.Broadcast();
		return;
	}
	M_Fog.Press(FVector2D(Pointer.Ground), Pointer.bShift);
	M_Stroke = EStroke::MoveFog;
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::DrawFog(const FWorldBuilderPointer& Pointer) const
{
	if (M_Settings.Tool != EWorldBuilderTool::Light || not GetIsShown(EWorldBuilderLayer::Fog))
	{
		return;
	}
	TOptional<FVector2D> Cursor;
	if (Pointer.bIsOnGround)
	{
		Cursor = FVector2D(Pointer.Ground);
	}
	M_Fog.Draw(Cursor, *M_Stage);
}

