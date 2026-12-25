// Copyright (C) Bas Blokzijl - All rights reserved.

// The light tool: sun, placed lights, the shadows of clouds, and which of the lights and fog squares the mouse is for.

#include "WorldBuilderEditor.h"

#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEditorLight"

bool UWorldBuilderEditor::GetIsValidLampLights() const
{
	if (IsValid(M_LampLights))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_LampLights"), TEXT("GetIsValidLampLights"), this);
	return false;
}

void UWorldBuilderEditor::BeginLight(UWorld& World)
{
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags = RF_Transient;
	M_LampLights = World.SpawnActor<AWorldBuilderLampLights>(SpawnParameters);
	if (GetIsValidLampLights())
	{
		M_LampLights->Init(*M_Terrain);
	}
	M_Lamps.Begin(*M_Document, [this](const FVector2D& Place) { return M_Terrain->GetGroundZ(FVector(Place, 0.0)); },
	              [this](FWorldBuilderEdit&& Edit) { AddEdit(MoveTemp(Edit)); }, [this] { ShowLamps(); });
	M_DefaultLight = WorldBuilderLight::ReadDefaults(World);
	ApplyLighting();
	ShowLamps();
	ShowLightFunction();
}

void UWorldBuilderEditor::ShowLamps() const
{
	if (GetIsValidLampLights())
	{
		M_LampLights->Sync(M_Document->Lamps);
	}
}

void UWorldBuilderEditor::ShowLightFunction() const
{
	WorldBuilderLight::ApplyFunction(M_DefaultLight, M_Document->LightFunction);
}

// ------------------------------------------------------------------------------------------------------------- Sun

FWorldBuilderLighting UWorldBuilderEditor::GetShownLighting() const
{
	return WorldBuilderLight::GetShown(M_DefaultLight, M_Document->Lighting);
}

void UWorldBuilderEditor::ChangeLighting(const TFunctionRef<void(FWorldBuilderLighting&)> Change, const bool bIsFinalValue)
{
	if (not GetIsReady())
	{
		return;
	}
	FWorldBuilderLighting Lighting = GetShownLighting();
	Change(Lighting);
	Lighting.bIsCustom = true;
	SetLighting(Lighting, bIsFinalValue);
}

void UWorldBuilderEditor::SetLightFunction(const FWorldBuilderLightFunction& Function, const bool bIsFinalValue)
{
	if (not GetIsReady())
	{
		return;
	}
	if (not M_LightFunctionBefore.IsSet())
	{
		M_LightFunctionBefore = M_Document->LightFunction;
	}
	M_Document->LightFunction = Function;
	WorldBuilderLightFunctions::KeepInLimits(M_Document->LightFunction);
	ShowLightFunction();
	if (bIsFinalValue)
	{
		FinishLightFunction();
	}
}

void UWorldBuilderEditor::FinishLightFunction()
{
	if (not M_LightFunctionBefore.IsSet())
	{
		return;
	}
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("LightFunction", "Clouds");
	if (not (M_LightFunctionBefore.GetValue() == M_Document->LightFunction))
	{
		Edit.LightFunctionBefore = MoveTemp(M_LightFunctionBefore);
		Edit.LightFunctionAfter = M_Document->LightFunction;
	}
	M_LightFunctionBefore.Reset();
	AddEdit(MoveTemp(Edit));
}

void UWorldBuilderEditor::SetAmbience(const EWorldBuilderAmbience Ambience)
{
	if (not GetIsReady() || M_Document->Ambience == Ambience)
	{
		return;
	}
	FWorldBuilderEdit Edit;
	Edit.Label = LOCTEXT("Ambience", "Background sounds");
	Edit.AmbienceBefore = M_Document->Ambience;
	Edit.AmbienceAfter = Ambience;
	M_Document->Ambience = Ambience;
	AddEdit(MoveTemp(Edit));
}

// ----------------------------------------------------------------------------------------------------------- Mouse

void UWorldBuilderEditor::PressLight(const FWorldBuilderPointer& Pointer)
{
	FWorldBuilderLampMouse Mouse{Pointer.RayStart, Pointer.RayDirection, {}};
	if (Pointer.bIsOnGround)
	{
		Mouse.Ground = FVector2D(Pointer.Ground);
	}
	// A light stands in the fog, so it comes first; only the next square of fog may lie under one.
	const bool bIsForFog = M_Fog.GetIsPlacing() || not GetIsShown(EWorldBuilderLayer::Lights);
	if (bIsForFog || not M_Lamps.Press(Mouse, Pointer.bShift))
	{
		M_Lamps.Select(INDEX_NONE);
		PressFog(Pointer);
		return;
	}
	M_Fog.Select(INDEX_NONE);
	M_Stroke = EStroke::MoveFog;
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::HoldLight(const FWorldBuilderPointer& Pointer)
{
	const FVector2D Ground(Pointer.Ground);
	M_Lamps.GetIsDragging() ? M_Lamps.Hold(Ground) : M_Fog.Hold(Ground);
}

void UWorldBuilderEditor::ReleaseLight()
{
	M_Lamps.GetIsDragging() ? M_Lamps.Release() : M_Fog.Release();
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::CancelLight()
{
	const bool bIsForLamps = M_Lamps.GetIsPlacing() || M_Lamps.GetSelected();
	bIsForLamps ? M_Lamps.Cancel() : M_Fog.Cancel();
	OnChanged.Broadcast();
}

// --------------------------------------------------------------------------------------------------------- Actions

void UWorldBuilderEditor::StartPlacingLamp(const EWorldBuilderLampKind Kind)
{
	M_Fog.SetIsPlacing(false);
	M_Lamps.StartPlacing(Kind);
	ShowLayers({EWorldBuilderLayer::Lights});
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::SetIsPlacingFog(const bool bIsPlacing)
{
	M_Lamps.StopPlacing();
	M_Fog.SetIsPlacing(bIsPlacing);
	if (bIsPlacing)
	{
		ShowLayers({EWorldBuilderLayer::Fog});
	}
	OnChanged.Broadcast();
}

void UWorldBuilderEditor::RotateLight(const float DeltaYaw)
{
	const bool bIsForLamps = M_Lamps.GetIsPlacing() || M_Lamps.GetSelected();
	bIsForLamps ? M_Lamps.RotateSelected(DeltaYaw) : M_Fog.RotateSelected(DeltaYaw);
}

void UWorldBuilderEditor::DeleteLight()
{
	M_Lamps.GetSelected() ? M_Lamps.DeleteSelected() : M_Fog.DeleteSelected();
}

void UWorldBuilderEditor::DuplicateLight()
{
	M_Lamps.GetSelected() ? M_Lamps.DuplicateSelected() : M_Fog.DuplicateSelected();
}

void UWorldBuilderEditor::CopyLight()
{
	if (const FWorldBuilderLamp* const Lamp = M_Lamps.GetSelected())
	{
		M_CopiedLamp = *Lamp;
		return;
	}
	M_CopiedFog = *M_Fog.GetSelected();
}

bool UWorldBuilderEditor::PasteLight(const FVector2D& Place)
{
	if (not GetHasCopiedLight())
	{
		return false;
	}
	if (M_Settings.Tool != EWorldBuilderTool::Light)
	{
		M_Settings.Tool = EWorldBuilderTool::Light;
		ApplySettings();
	}
	const bool bIsFog = M_CopiedFog.IsSet();
	ShowLayers({bIsFog ? EWorldBuilderLayer::Fog : EWorldBuilderLayer::Lights});
	// Only one of the two is selected at a time.
	bIsFog ? M_Lamps.StopPlacing() : M_Fog.SetIsPlacing(false);
	bIsFog ? M_Lamps.Select(INDEX_NONE) : M_Fog.Select(INDEX_NONE);
	const bool bHasRoom = bIsFog ? M_Fog.Paste(M_CopiedFog.GetValue(), Place) : M_Lamps.Paste(M_CopiedLamp.GetValue(), Place);
	if (not bHasRoom)
	{
		constexpr bool bIsProblem = true;
		OnNotice.Broadcast(bIsFog
			                   ? FText::Format(LOCTEXT("FogFull", "A map can have {0} squares of fog"), WorldBuilderFogLimits::MaxSquares)
			                   : FText::Format(LOCTEXT("LampsFull", "A map can have {0} lights"), WorldBuilderLampLimits::MaxLamps),
		                   bIsProblem);
	}
	OnChanged.Broadcast();
	return true;
}

// ---------------------------------------------------------------------------------------------------------- Guides

void UWorldBuilderEditor::ShowLightEdit(const FWorldBuilderEdit& Edit)
{
	if (Edit.LampsAfter.IsSet())
	{
		ShowLamps();
		M_Lamps.CheckSelection();
	}
	if (Edit.LightFunctionAfter.IsSet())
	{
		ShowLightFunction();
	}
}

void UWorldBuilderEditor::DrawLight(const FWorldBuilderPointer& Pointer) const
{
	if (M_Settings.Tool != EWorldBuilderTool::Light || not GetIsShown(EWorldBuilderLayer::Lights))
	{
		return;
	}
	TOptional<FVector2D> Cursor;
	if (Pointer.bIsOnGround)
	{
		Cursor = FVector2D(Pointer.Ground);
	}
	M_Lamps.Draw(Cursor, *M_Stage);
}

#undef LOCTEXT_NAMESPACE
