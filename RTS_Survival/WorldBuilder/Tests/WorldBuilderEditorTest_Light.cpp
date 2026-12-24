// Copyright (C) Bas Blokzijl - All rights reserved.

// The placed lights and the light function in the automatic test of the builder.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Components/DirectionalLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"

namespace WorldBuilderEditorLightStepsPrivate
{
	const UMaterialInterface* GetSunMaterial(const UWorldBuilderEditor& Editor)
	{
		const UDirectionalLightComponent* const Sun = Editor.GetDefaultLight().Sun.Get();
		return Sun ? Sun->LightFunctionMaterial.Get() : nullptr;
	}
}

void UWorldBuilderEditorTestSubsystem::AddLampSteps()
{
	constexpr bool bPicture = true;
	M_Steps.Add({TEXT("09d_lamps"), [this] { StepLamps(); }, bPicture});
	M_Steps.Add({TEXT("09e_lamp_kinds"), [this] { StepLampKinds(); }, bPicture});
	M_Steps.Add({TEXT("undo_lamps"), [this] { StepUndoLamps(); }, false});
	M_Steps.Add({TEXT("09f_cloud_masks"), [this] { StepCloudMasks(); }, bPicture});
	for (int32 Kind = 0; Kind < static_cast<int32>(EWorldBuilderLightFunction::Count); ++Kind)
	{
		M_Steps.Add({FString::Printf(TEXT("09g_light_function_%d"), Kind), [this, Kind] { StepLightFunction(Kind); }, bPicture});
	}
	M_Steps.Add({TEXT("undo_clouds"), [this] { StepUndoClouds(); }, false});
}

void UWorldBuilderEditorTestSubsystem::PlaceLamp(const FVector2D& Position, const EWorldBuilderLampKind Kind)
{
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Light;
	M_Editor->ApplySettings();
	M_Editor->StartPlacingLamp(Kind);
	Stroke(Position, Position);
}

void UWorldBuilderEditorTestSubsystem::StepLamps()
{
	M_CountBeforeLamps = M_Editor->GetHistory().GetUndoCount();
	const TArray<FWorldBuilderLamp>& Lamps = M_Editor->GetDocument()->Lamps;
	const FVector2D Middle(0.0, 0.0);
	PlaceLamp(Middle, EWorldBuilderLampKind::Searchlight);
	const bool bIsPlaced = Lamps.Num() == 1 && Lamps[0].Position.Equals(Middle, 1.0) && M_Editor->GetLamps().GetSelected() == &Lamps[0];
	Check(bIsPlaced, TEXT("place_lamp"), FString::FromInt(Lamps.Num()));
	if (not bIsPlaced)
	{
		return;
	}
	Check(M_Editor->GetLampLights()->GetShownCount() == 1, TEXT("lamp_is_visible"));
	const FVector2D Pull(1500.0, 0.0);
	Stroke(Middle, Pull);
	Check(Lamps[0].Position.Equals(Pull, 1.0), TEXT("move_lamp"), Lamps[0].Position.ToString());
	const FVector2D Target = Pull + FVector2D(0.0, 2000.0);
	const FVector2D Aim = WorldBuilderLamps::GetAim(Lamps[0]);
	Stroke(Aim, Target);
	Check(WorldBuilderLamps::GetAim(Lamps[0]).Equals(Target, 5.0), TEXT("aim_lamp"), WorldBuilderLamps::GetAim(Lamps[0]).ToString());
	const float Yaw = Lamps[0].Yaw;
	constexpr float Turn = 15.f;
	M_Editor->RotateSelection(Turn);
	Check(FMath::IsNearlyEqual(Lamps[0].Yaw, Yaw + Turn, 0.1f), TEXT("rotate_lamp"), FString::SanitizeFloat(Lamps[0].Yaw));
	M_Editor->DuplicateSelection();
	Check(Lamps.Num() == 2 && M_Editor->GetLamps().GetSelected() == &Lamps[1], TEXT("copy_lamp"));
	M_Editor->DeleteSelection();
	Check(Lamps.Num() == 1 && not M_Editor->GetLamps().GetSelected(), TEXT("delete_lamp"));
	Stroke(Lamps[0].Position, Lamps[0].Position);
	Check(M_Editor->GetLamps().GetSelected() == &Lamps[0], TEXT("click_selects_lamp"));
	LookAt(Lamps[0].Position);
}

void UWorldBuilderEditorTestSubsystem::StepLampKinds()
{
	constexpr int32 KindCount = static_cast<int32>(EWorldBuilderLampKind::Count);
	constexpr int32 PerRow = 3;
	constexpr double SpacingCm = 3500.0;
	M_Editor->DeleteSelection();
	for (int32 Index = 0; Index < KindCount; ++Index)
	{
		const FVector2D Position((0.5 - Index / PerRow) * SpacingCm, (Index % PerRow - 1) * SpacingCm);
		PlaceLamp(Position, static_cast<EWorldBuilderLampKind>(Index));
	}
	const int32 Shown = M_Editor->GetLampLights()->GetShownCount();
	Check(Shown == KindCount, TEXT("every_lamp_kind_is_visible"), FString::FromInt(Shown));
	M_Editor->Cancel();
	Check(not M_Editor->GetLamps().GetSelected(), TEXT("right_click_lets_go_of_lamp"));
	LookAt(FVector2D::ZeroVector);
}

void UWorldBuilderEditorTestSubsystem::StepUndoLamps()
{
	while (M_Editor->GetHistory().GetUndoCount() > M_CountBeforeLamps)
	{
		M_Editor->Undo();
	}
	Check(M_Editor->GetDocument()->Lamps.IsEmpty() && M_Editor->GetLampLights()->GetShownCount() == 0, TEXT("undo_all_lamps"));
}

void UWorldBuilderEditorTestSubsystem::StepCloudMasks()
{
	M_Widget->OpenLightSection(EWorldBuilderLightSection::Clouds);
	const UMaterialInterface* const Before = WorldBuilderEditorLightStepsPrivate::GetSunMaterial(*M_Editor);
	Check(Before && Before == M_Editor->GetDefaultLight().Clouds.Material.Get(), TEXT("landscape_has_its_own_clouds"));
	FWorldBuilderLightFunction Clouds = WorldBuilderLightFunctions::Make(EWorldBuilderLightFunction::Masks);
	WorldBuilderLightFunctions::ToggleMask(Clouds, EWorldBuilderCloudMask::Smoky);
	constexpr bool bIsFinal = true;
	M_Editor->SetLightFunction(Clouds, bIsFinal);
	const UMaterialInterface* const After = WorldBuilderEditorLightStepsPrivate::GetSunMaterial(*M_Editor);
	Check(After && After != Before, TEXT("two_cloud_masks"), GetNameSafe(After));
	LookAt(FVector2D::ZeroVector);
}

void UWorldBuilderEditorTestSubsystem::StepLightFunction(const int32 Index)
{
	const EWorldBuilderLightFunction Kind = static_cast<EWorldBuilderLightFunction>(Index);
	constexpr bool bIsFinal = true;
	M_Editor->SetLightFunction(WorldBuilderLightFunctions::Make(Kind), bIsFinal);
	const UMaterialInterface* const Shown = WorldBuilderEditorLightStepsPrivate::GetSunMaterial(*M_Editor);
	Check((Shown == nullptr) == (Kind == EWorldBuilderLightFunction::None), TEXT("light_function"), GetNameSafe(Shown));
}

void UWorldBuilderEditorTestSubsystem::StepUndoClouds()
{
	while (M_Editor->GetHistory().GetUndoCount() > M_CountBeforeLamps)
	{
		M_Editor->Undo();
	}
	Check(M_Editor->GetDocument()->LightFunction == FWorldBuilderLightFunction()
	      && WorldBuilderEditorLightStepsPrivate::GetSunMaterial(*M_Editor) == M_Editor->GetDefaultLight().Clouds.Material.Get(),
	      TEXT("undo_brings_the_clouds_back"));
}

void UWorldBuilderEditorTestSubsystem::PlaceLampsForMatch()
{
	const EWorldBuilderTool OldTool = M_Editor->GetSettings().Tool;
	// Mirrored with the rest of the map, and the co-op map after it keeps them too.
	PlaceLamp(FVector2D(-20000.0, -1500.0), EWorldBuilderLampKind::CampFire);
	PlaceLamp(FVector2D(-9000.0, 9000.0), EWorldBuilderLampKind::Searchlight);
	FWorldBuilderLightFunction Clouds = WorldBuilderLightFunctions::Make(EWorldBuilderLightFunction::Masks);
	WorldBuilderLightFunctions::ToggleMask(Clouds, EWorldBuilderCloudMask::Smoky);
	constexpr bool bIsFinal = true;
	M_Editor->SetLightFunction(Clouds, bIsFinal);
	M_Editor->GetSettings().Tool = OldTool;
	M_Editor->ApplySettings();
}

#endif
