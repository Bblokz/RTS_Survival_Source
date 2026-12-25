// Copyright (C) Bas Blokzijl - All rights reserved.

// The local fog in the automatic test of the builder.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"

void UWorldBuilderEditorTestSubsystem::AddFogSteps()
{
	constexpr bool bPicture = true;
	M_Steps.Add({TEXT("09b_fog"), [this] { StepFog(); }, bPicture});
	M_Steps.Add({TEXT("09c_fog_looks"), [this] { StepFogLooks(); }, bPicture});
	M_Steps.Add({TEXT("undo_fog"), [this] { StepUndoFog(); }, false});
}

void UWorldBuilderEditorTestSubsystem::PlaceFog(const FVector2D& Position, const FWorldBuilderFogLook& Look)
{
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Light;
	M_Editor->ApplySettings();
	M_Editor->GetFog().SetIsPlacing(true);
	constexpr bool bIsFinal = true;
	M_Editor->GetFog().SetLook(Look, bIsFinal);
	Stroke(Position, Position);
}

void UWorldBuilderEditorTestSubsystem::StepFog()
{
	M_CountBeforeFog = M_Editor->GetHistory().GetUndoCount();
	const TArray<FWorldBuilderFog>& Fog = M_Editor->GetDocument()->Fog;
	const FVector2D Middle(0.0, 0.0);
	PlaceFog(Middle, WorldBuilderFogs::MakeLook(EWorldBuilderFogKind::CityHaze));
	const bool bIsPlaced = Fog.Num() == 1 && Fog[0].Position.Equals(Middle, 1.0) && M_Editor->GetFog().GetSelected() == &Fog[0];
	Check(bIsPlaced, TEXT("place_fog"), FString::FromInt(Fog.Num()));
	if (not bIsPlaced)
	{
		return;
	}
	Check(not M_Editor->GetFog().GetIsPlacing(), TEXT("one_click_places_one_fog"));
	Check(M_Editor->GetFogSheets()->GetShownCount() == 1, TEXT("fog_is_visible"));
	const FWorldBuilderFog Placed = Fog[0];
	constexpr bool bIsFinal = true;
	const FWorldBuilderFogLook Green = WorldBuilderFogs::MakeLook(EWorldBuilderFogKind::RadixiteHaze);
	M_Editor->GetFog().SetLook(Green, bIsFinal);
	Check(Fog[0].Look == Green, TEXT("change_fog_look"));
	M_Editor->Undo();
	Check(Fog.Num() == 1 && Fog[0] == Placed, TEXT("undo_fog_look"));
	M_Editor->Redo();
	const FVector2D Pull(1500.0, 0.0);
	Stroke(FVector2D(Placed.SizeCm.X * 0.5, 0.0), FVector2D(Placed.SizeCm.X * 0.5, 0.0) + Pull);
	Check(FMath::IsNearlyEqual(Fog[0].SizeCm.X, Placed.SizeCm.X + Pull.X, 1.0), TEXT("pull_side_of_fog"),
	      FString::SanitizeFloat(Fog[0].SizeCm.X));
	Stroke(Fog[0].Position, Fog[0].Position + Pull);
	Check(Fog[0].Position.Equals(Pull * 1.5, 1.0), TEXT("move_fog"), Fog[0].Position.ToString());
	M_Editor->DuplicateSelection();
	Check(Fog.Num() == 2 && Fog[1].Look == Green && M_Editor->GetFog().GetSelected() == &Fog[1], TEXT("copy_fog"));
	M_Editor->DeleteSelection();
	Check(Fog.Num() == 1 && not M_Editor->GetFog().GetSelected(), TEXT("delete_fog"));
	Stroke(Fog[0].Position, Fog[0].Position);
	Check(M_Editor->GetFog().GetSelected() == &Fog[0], TEXT("click_selects_fog"));
	const FVector2D PastePlace(-6000.0, 5000.0);
	M_Editor->CopySelection();
	M_Editor->Paste(PastePlace);
	Check(Fog.Num() == 2 && Fog[1].Look == Green && Fog[1].Position.Equals(PastePlace, 1.0), TEXT("paste_fog"));
	M_Editor->CutSelection();
	Check(Fog.Num() == 1, TEXT("cut_fog"));
	M_Editor->Paste(PastePlace);
	Check(Fog.Num() == 2, TEXT("paste_cut_fog"));
	M_Editor->DeleteSelection();
	Stroke(Fog[0].Position, Fog[0].Position);
	M_Editor->RotateSelection(30.f);
	Check(FMath::IsNearlyEqual(Fog[0].Yaw, 30.f, 0.1f), TEXT("rotate_fog"), FString::SanitizeFloat(Fog[0].Yaw));
	LookAt(Fog[0].Position);
}

void UWorldBuilderEditorTestSubsystem::StepFogLooks()
{
	constexpr int32 KindCount = static_cast<int32>(EWorldBuilderFogKind::Count);
	constexpr int32 PerRow = 3;
	constexpr double SpacingCm = 4500.0;
	M_Editor->DeleteSelection();
	// The panel keeps the size of the last square; these are to fit on one picture.
	for (int32 Index = 0; Index < KindCount; ++Index)
	{
		const FVector2D Position((0.5 - Index / PerRow) * SpacingCm, (Index % PerRow - 1) * SpacingCm);
		PlaceFog(Position, WorldBuilderFogs::MakeLook(static_cast<EWorldBuilderFogKind>(Index)));
		constexpr bool bIsFinal = true;
		M_Editor->GetFog().ChangeSelected([](FWorldBuilderFog& Square)
		{
			Square.SizeCm = FVector2D(4000.0, 4000.0);
			Square.Yaw = 0.f;
		}, bIsFinal);
	}
	const int32 Shown = M_Editor->GetFogSheets()->GetShownCount();
	Check(Shown == KindCount, TEXT("every_fog_look_is_visible"), FString::FromInt(Shown));
	M_Editor->Cancel();
	Check(not M_Editor->GetFog().GetSelected(), TEXT("right_click_lets_go_of_fog"));
	LookAt(FVector2D::ZeroVector);
}

void UWorldBuilderEditorTestSubsystem::StepUndoFog()
{
	while (M_Editor->GetHistory().GetUndoCount() > M_CountBeforeFog)
	{
		M_Editor->Undo();
	}
	Check(M_Editor->GetDocument()->Fog.IsEmpty() && M_Editor->GetFogSheets()->GetShownCount() == 0, TEXT("undo_all_fog"));
}

void UWorldBuilderEditorTestSubsystem::PlaceFogForMatch()
{
	const EWorldBuilderTool OldTool = M_Editor->GetSettings().Tool;
	// Mirrored with the rest of the map, and the co-op map after it keeps them too.
	PlaceFog(FVector2D(-20000.0, 1500.0), WorldBuilderFogs::MakeLook(EWorldBuilderFogKind::CityHaze));
	PlaceFog(FVector2D(-9000.0, -9000.0), WorldBuilderFogs::MakeLook(EWorldBuilderFogKind::RadixiteHaze));
	M_Editor->GetSettings().Tool = OldTool;
	M_Editor->ApplySettings();
}

#endif
