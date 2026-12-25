// Copyright (C) Bas Blokzijl - All rights reserved.

// The steps of the automatic builder test for making a film or region from a line of a trigger, and for the tutorials.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderControls.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderTutorial.h"
#include "WorldBuilderEditorTestButtons.h"

namespace WorldBuilderEditorGuideStepsPrivate
{
	using WorldBuilderEditorTestButtons::FindButtons;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using FCommands = FWorldBuilderTriggerEditor;

	constexpr int32 MostGuideSteps = 40;
	const FVector2D RegionPlace(-9000.0, 3000.0);
}

void UWorldBuilderEditorTestSubsystem::AddGuideSteps()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	constexpr bool bPicture = true;
	M_Steps.Add({TEXT("guide_screen"), [this]
	{
		M_MissionBeforeGuide = M_Editor->GetDocument()->Mission;
		M_ObjectsBeforeGuide = M_Editor->GetDocument()->Objects;
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
		M_Editor->ApplySettings();
		M_Editor->GetMission().GetTriggers().ReturnToScreen();
	}, false});
	M_Steps.Add({TEXT("15h0_no_films"), [this] { StepNoFilms(); }, bPicture});
	M_Steps.Add({TEXT("no_films_new"), [this] { StepNoFilmsNew(); }, false});
	M_Steps.Add({TEXT("15h1_first_film"), [this]
	{
		Check(M_Editor->GetSettings().Tool == EWorldBuilderTool::Intro && M_Widget->GetHasTriggerReturn(), TEXT("only_button_opens_the_films"));
	}, bPicture});
	M_Steps.Add({TEXT("no_films_back"), [this] { StepNoFilmsBack(); }, false});
	M_Steps.Add({TEXT("15h_film_field"), [this]
	{
		FCommands& Commands = M_Editor->GetMission().GetTriggers();
		Commands.AddTrigger();
		Commands.AddStatement(EKind::FlyCamera);
		Check(Commands.GetStatement()->GetKey(EField::Film) != INDEX_NONE, TEXT("new_line_takes_a_film"));
	}, bPicture});
	M_Steps.Add({TEXT("15h2_film_picker"), [this] { M_Widget->GetTriggerScreen()->OpenValuePicker(EField::Film); }, bPicture});
	M_Steps.Add({TEXT("15h3_new_film"), [this] { StepNewFilm(); }, bPicture});
	M_Steps.Add({TEXT("15h4_film_back"), [this] { StepFilmBack(); }, bPicture});
	M_Steps.Add({TEXT("15h5_new_region"), [this] { StepNewRegion(); }, bPicture});
	M_Steps.Add({TEXT("15h6_region_back"), [this] { StepRegionBack(); }, bPicture});
	M_Steps.Add({TEXT("mirrored_target"), [this] { StepMirroredTarget(); }, false});
	M_Steps.Add({TEXT("15i_trigger_tutorial"), [this] { M_Widget->GetTriggerScreen()->OpenTutorial(); }, bPicture});
	M_Steps.Add({TEXT("guide_undo"), [this] { StepUndoGuide(); }, false});
	M_Steps.Add({TEXT("15i2_tutorial"), [this] { M_Widget->OpenTutorial(); }, bPicture});
	M_Steps.Add({TEXT("15i3_first_map"), [this] { M_Widget->OpenTutorial(1); }, bPicture});
	M_Steps.Add({TEXT("tutorial_end"), [this] { M_Widget->CloseDialog(); }, false});
}

void UWorldBuilderEditorTestSubsystem::StepNoFilms()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	Mission.Edit(FText::GetEmpty(), [](FWorldBuilderMission& Changed)
	{
		Changed.Shots.RemoveAll([](const FWorldBuilderShot& Shot) { return Shot.Flight != WorldBuilderFilmList::Intro; });
	});
	Mission.GetTriggers().AddTrigger();
	Mission.GetTriggers().AddStatement(EKind::FlyCamera);
	Check(Mission.GetTriggers().GetStatement()->GetKey(EField::Film) == INDEX_NONE, TEXT("without_films_the_line_is_empty"));
}

void UWorldBuilderEditorTestSubsystem::StepNoFilmsNew()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	const UUserWidget& Screen = *M_Widget->GetTriggerScreen();
	const TArray<UWorldBuilderButton*> New = FindButtons(Screen, TEXT("New film"));
	const int32 Others = FindButtons(Screen, TEXT("Play")).Num() + FindButtons(Screen, TEXT("Edit shots")).Num();
	const bool bIsOnlyButton = New.Num() == 1 && New[0]->GetIsEnabled() && Others == 0;
	Check(bIsOnlyButton, TEXT("without_films_only_new_film"), FString::Printf(TEXT("%d and %d others"), New.Num(), Others));
	if (bIsOnlyButton)
	{
		New[0]->OnClicked.Broadcast();
	}
}

void UWorldBuilderEditorTestSubsystem::StepNoFilmsBack()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const int32 Film = Mission.GetOpenFilm();
	Mission.AddShot(GetWorld()->GetFirstPlayerController<AWorldBuilderController>()->GetCameraView());
	M_Widget->ReturnToTrigger();
	const FWorldBuilderStatement* const Line = Mission.GetTriggers().GetStatement();
	Check(Line && Film != WorldBuilderFilmList::Intro && Line->GetKey(EField::Film) == Film, TEXT("first_film_is_chosen"));
	UndoToBeforeGuide();
}

void UWorldBuilderEditorTestSubsystem::StepNewFilm()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	M_Widget->GetTriggerScreen()->ClosePopup();
	M_Widget->MakeForTrigger(EField::Film);
	const FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	Check(M_Editor->GetSettings().Tool == EWorldBuilderTool::Intro && M_Widget->GetHasTriggerReturn(), TEXT("new_film_opens_the_films"));
	Check(Mission.GetOpenFilm() != WorldBuilderFilmList::Intro && not Mission.GetShot(), TEXT("new_film_is_open_and_empty"),
	      FString::FromInt(Mission.GetOpenFilm()));
	LookAt(RegionPlace);
}

void UWorldBuilderEditorTestSubsystem::StepFilmBack()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const int32 Film = Mission.GetOpenFilm();
	Mission.AddShot(GetWorld()->GetFirstPlayerController<AWorldBuilderController>()->GetCameraView());
	Mission.EditShot(FText::GetEmpty(), [](FWorldBuilderShot& Shot) { Shot.Caption = TEXT("Enemy reinforcements"); });
	M_Widget->ReturnToTrigger();
	const FWorldBuilderStatement* const Line = Mission.GetTriggers().GetStatement();
	Check(Line && Line->Kind == EKind::FlyCamera && Line->GetKey(EField::Film) == Film, TEXT("back_at_the_line_with_the_new_film"));
	Check(M_Editor->GetSettings().Tool == EWorldBuilderTool::Triggers && not M_Widget->GetHasTriggerReturn(), TEXT("back_in_the_triggers"));

	M_Widget->EditFilmOfTrigger(Film);
	Mission.StartFilm();
	Mission.AddShot(GetWorld()->GetFirstPlayerController<AWorldBuilderController>()->GetCameraView());
	M_Widget->ReturnToTrigger();
	const FWorldBuilderStatement* const Kept = Mission.GetTriggers().GetStatement();
	Check(Kept && Kept->GetKey(EField::Film) == Film, TEXT("another_film_leaves_the_line_alone"));
}

void UWorldBuilderEditorTestSubsystem::StepNewRegion()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	Commands.AddStatement(EKind::RevealRegion);
	M_Widget->MakeForTrigger(EField::Region);
	Check(M_Editor->GetSettings().Tool == EWorldBuilderTool::Points && M_Widget->GetHasTriggerReturn(), TEXT("new_region_opens_the_points"));
	const int32 Before = M_Editor->GetDocument()->Mission.Points.Num();
	Stroke(RegionPlace, RegionPlace);
	const FWorldBuilderPoint* const Point = M_Editor->GetMission().GetSelectedPoint();
	Check(M_Editor->GetDocument()->Mission.Points.Num() == Before + 1 && Point && Point->Shape == EWorldBuilderRegionShape::Circle,
	      TEXT("click_makes_a_region"));
}

void UWorldBuilderEditorTestSubsystem::StepRegionBack()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	const int32 Region = M_Editor->GetMission().GetSelectedPointKey();
	// With the tool itself instead of the button.
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->GetMission().GetTriggers().ReturnToScreen();
	M_Editor->ApplySettings();
	M_Widget->UpdateWidgets();
	const FWorldBuilderStatement* const Line = M_Editor->GetMission().GetTriggers().GetStatement();
	Check(Line && Line->Kind == EKind::RevealRegion && Line->GetKey(EField::Region) == Region && Region != INDEX_NONE,
	      TEXT("back_at_the_line_with_the_new_region"));
	Check(IsValid(M_Widget->GetTriggerScreen()), TEXT("trigger_screen_is_open_again"));
}

void UWorldBuilderEditorTestSubsystem::StepMirroredTarget()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	const FText Problem = M_Editor->SetIsMirrorOn(true);
	Check(M_Editor->GetIsMirrorOn(), TEXT("mirror_for_a_target"), Problem.ToString());
	M_Editor->GetMission().GetTriggers().AddStatement(EKind::DestroyTarget);
	M_Widget->MakeForTrigger(EField::Target);
	const FWorldBuilderCatalogEntry* const Tank = M_Editor->GetCatalog()->Entries.FindByPredicate(
		[](const FWorldBuilderCatalogEntry& Each) { return Each.Category == EWorldBuilderCategory::Tanks; });
	const int32 Before = M_Editor->GetDocument()->Objects.Num();
	Place(Tank ? Tank->Id : NAME_None, RegionPlace);
	Check(M_Editor->GetDocument()->Objects.Num() == Before + 2, TEXT("target_has_a_twin"));
	M_Widget->ReturnToTrigger();
	const FWorldBuilderStatement* const Line = M_Editor->GetMission().GetTriggers().GetStatement();
	const FWorldBuilderObject* const Target = Line ? M_Editor->GetDocument()->FindObject(Line->GetKey(EField::Target)) : nullptr;
	Check(Target && FVector2D::Distance(Target->Position, RegionPlace) < 100.0, TEXT("line_takes_what_was_placed_and_not_its_twin"));
	M_Editor->SetIsMirrorOn(false);
}

void UWorldBuilderEditorTestSubsystem::StepUndoGuide()
{
	M_Widget->GetTriggerScreen()->ClosePopup();
	M_Widget->CloseTriggerScreen();
	UndoToBeforeGuide();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Sculpt;
	M_Editor->ApplySettings();
}

void UWorldBuilderEditorTestSubsystem::UndoToBeforeGuide()
{
	using namespace WorldBuilderEditorGuideStepsPrivate;
	// The history can be full, so its length does not tell how far to go back.
	const auto GetIsAsBefore = [this]
	{
		return M_Editor->GetDocument()->Mission == M_MissionBeforeGuide && M_Editor->GetDocument()->Objects == M_ObjectsBeforeGuide;
	};
	for (int32 Step = 0; Step < MostGuideSteps && not GetIsAsBefore(); ++Step)
	{
		M_Editor->Undo();
	}
	Check(GetIsAsBefore(), TEXT("undo_all_of_the_guide"));
}

#endif
