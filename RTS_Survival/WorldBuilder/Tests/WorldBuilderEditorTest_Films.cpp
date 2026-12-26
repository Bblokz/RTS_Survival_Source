// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for camera flights, titles, the text of the end screen, crates, given strikes, capture
// points and air drops that patrol. The play test looks whether they work in a match.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundCodec.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorFilmStepsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using ESide = EWorldBuilderTriggerSide;
	using FCommands = FWorldBuilderTriggerEditor;

	/** @return A sound as a player imports it: two seconds of one tone. */
	FWorldBuilderOwnSound MakeHorn()
	{
		constexpr float Seconds = 2.f;
		constexpr float Pitch = 330.f;
		constexpr float Loud = 0.3f;
		constexpr int32 Rate = WorldBuilderOwnSoundLimits::SampleRate;
		FWorldBuilderSamples Samples;
		for (int32 Frame = 0; Frame < FMath::RoundToInt32(Seconds * Rate); ++Frame)
		{
			const float Turns = FMath::Fmod(Frame * Pitch / Rate, 1.f);
			Samples.Samples.Add(static_cast<int16>(FMath::Sin(UE_TWO_PI * Turns) * Loud * MAX_int16));
		}
		FWorldBuilderOwnSound Horn;
		Horn.Name = TEXT("Horn");
		Horn.Data = WorldBuilderSoundCodec::Pack(Samples, Horn.Track);
		Horn.Id = Horn.Data ? WorldBuilderOwnSounds::MakeId(*Horn.Data) : FString();
		return Horn;
	}

	// Triggers of this test, counted from the end of the list.
	constexpr int32 GiftsFromEnd = 3;
	constexpr int32 FlightFromEnd = 2;
	constexpr int32 CaptureFromEnd = 1;

	void AddFilmLine(FCommands& Commands, const EKind Kind, const TFunctionRef<void(FWorldBuilderStatement&)> Change)
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), Change);
	}

	void AddFilmTrigger(FCommands& Commands, const TCHAR* const Name)
	{
		constexpr bool bIsFinal = true;
		Commands.AddTrigger();
		Commands.Rename(FString::Printf(TEXT("%s: %s"), FilmTestName, Name), bIsFinal);
	}

	int32 FindFilmRegion(const FWorldBuilderMission& Mission, const FVector2D& Place)
	{
		const FWorldBuilderPoint* const Found = Mission.Points.FindByPredicate([&Place](const FWorldBuilderPoint& Point)
		{
			return Point.Position == Place;
		});
		return Found ? Found->Key : INDEX_NONE;
	}

	/** @return What the check says about the triggers of this test. */
	FString ListFilmProblems(const UWorldBuilderEditor& Editor)
	{
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()))
		{
			const FString Text = Found.Issue.Text.ToString();
			Problems += Text.Contains(FilmTestName) ? Text + TEXT(" ") : FString();
		}
		return Problems;
	}
}

void UWorldBuilderEditorTestSubsystem::AddFilmSteps()
{
	using namespace WorldBuilderEditorFilmStepsPrivate;
	constexpr bool bPicture = true;
	/** Opens the first line of a kind in one of the triggers, counted from the end of the list. */
	const auto Select = [this](const int32 FromEnd, const ERole Role, const EKind Kind)
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		const TArray<FWorldBuilderTrigger>& Triggers = M_Editor->GetDocument()->Mission.Triggers;
		FCommands& Commands = M_Editor->GetMission().GetTriggers();
		Commands.SelectTrigger(Triggers[Triggers.Num() - FromEnd].Id);
		const int32 Line = Commands.GetTrigger()->GetStatements(Role).IndexOfByPredicate([Kind](const FWorldBuilderStatement& Each)
		{
			return Each.Kind == Kind;
		});
		Commands.SelectStatement({Role, Line});
	};
	M_Steps.Add({TEXT("film_places"), [this] { StepFilmPlaces(); }, false});
	M_Steps.Add({TEXT("12e_air_patrol"), [this] { StepAirPatrol(); }, bPicture});
	M_Steps.Add({TEXT("film_screen"), [this]
	{
		// The trigger screen opens after the step that chooses its tool.
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
		M_Editor->ApplySettings();
		M_Editor->GetMission().GetTriggers().ReturnToScreen();
	}, false});
	M_Steps.Add({TEXT("film_test"), [this] { StepFilmTest(); }, false});
	M_Steps.Add({TEXT("12e_crate"), [Select] { Select(GiftsFromEnd, ERole::Action, EKind::DropCrate); }, bPicture});
	M_Steps.Add({TEXT("12e_strikes"), [this, Select]
	{
		Select(GiftsFromEnd, ERole::Action, EKind::GrantStrike);
		M_Widget->GetTriggerScreen()->OpenValuePicker(EField::Strike);
	}, bPicture});
	M_Steps.Add({TEXT("12e_end_text"), [Select] { Select(GiftsFromEnd, ERole::Action, EKind::SetEndText); }, bPicture});
	M_Steps.Add({TEXT("12e_fly_camera"), [Select] { Select(FlightFromEnd, ERole::Action, EKind::FlyCamera); }, bPicture});
	M_Steps.Add({TEXT("12e_title"), [Select] { Select(FlightFromEnd, ERole::Action, EKind::ShowTitle); }, bPicture});
	M_Steps.Add({TEXT("12e_capture"), [Select] { Select(CaptureFromEnd, ERole::Event, EKind::CaptureTaken); }, bPicture});
	M_Steps.Add({TEXT("film_end"), [this]
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		M_Widget->CloseTriggerScreen();
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
		M_Editor->ApplySettings();
	}, false});
}

void UWorldBuilderEditorTestSubsystem::StepFilmPlaces()
{
	using namespace WorldBuilderEditorFilmStepsPrivate;
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const int32 Before = Document.Objects.Num();
	Place(TEXT("capture_bunker_37mm"), CapturePlace);
	Check(Document.Objects.Num() == Before + 1, TEXT("place_a_capture_point"), FString::FromInt(Document.Objects.Num() - Before));

	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	Mission.SetPlacedShape(EWorldBuilderRegionShape::Circle);
	(void)PlacePoint(TEXT("Old bunker"), CapturePlace);
	(void)PlacePoint(TEXT("Clearing"), CratePlace);
	(void)PlacePoint(TEXT("Mines"), MinePlace);
	(void)PlacePoint(TEXT("Fire"), FirePlace);
	(void)PlacePoint(TEXT("Jump"), JumpPlace);
	Mission.SetPlacedShape(EWorldBuilderRegionShape::None);
	const bool bHasRegions = Document.Mission.FindRegion(FindFilmRegion(Document.Mission, CapturePlace))
		&& Document.Mission.FindRegion(FindFilmRegion(Document.Mission, CratePlace));
	Check(bHasRegions, TEXT("places_of_the_film_test"));
}

void UWorldBuilderEditorTestSubsystem::StepAirPatrol()
{
	using namespace WorldBuilderEditorFilmStepsPrivate;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	(void)PlaceGroup(EWorldBuilderGroupType::AirDrop, AirPatrolPlace);
	Mission.EditSelectedGroup(FText::GetEmpty(), [](FWorldBuilderGroup& Group)
	{
		// They have to land and set off before the play test looks.
		Group.FirstMinutes = 0.f;
	});
	// As with the button "Click stops".
	Mission.StartRoute();
	for (const FVector2D& Stop : AirPatrolStops)
	{
		Stroke(Stop, Stop);
	}
	Mission.StartRoute();
	const FWorldBuilderGroup* const Drop = Mission.GetSelectedGroup();
	Check(Drop && Drop->Type == EWorldBuilderGroupType::AirDrop && Drop->Position == AirPatrolPlace
	      && Drop->Route.Num() == UE_ARRAY_COUNT(AirPatrolStops), TEXT("air_drop_gets_stops"),
	      FString::FromInt(Drop ? Drop->Route.Num() : INDEX_NONE));
	LookAt(AirPatrolPlace);
}

void UWorldBuilderEditorTestSubsystem::StepFilmTest()
{
	using namespace WorldBuilderEditorFilmStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const int32 Before = Mission.Triggers.Num();
	constexpr bool bIsFinal = true;
	Check(Commands.AddVariable() && Commands.GetVariable()->Id == FilmVariable, TEXT("add_film_variable"));
	Commands.Rename(TEXT("Film test points"), bIsFinal);
	AddGiftsOfFilmTest();
	AddFilmsOfFilmTest();
	Check(Mission.Triggers.Num() == Before + GiftsFromEnd, TEXT("film_test_is_added"), FString::FromInt(Mission.Triggers.Num()));
	// The shots come after the intro.
	Check(not ListFilmProblems(*M_Editor).IsEmpty(), TEXT("flight_without_shots_is_a_problem"));
}

void UWorldBuilderEditorTestSubsystem::AddGiftsOfFilmTest()
{
	using namespace WorldBuilderEditorFilmStepsPrivate;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const int32 Clearing = FindFilmRegion(M_Editor->GetDocument()->Mission, CratePlace);
	AddFilmTrigger(Commands, TEXT("gifts"));
	AddFilmLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.f; });
	AddFilmLine(Commands, EKind::DropCrate, [Clearing](FWorldBuilderStatement& Action)
	{
		Action.PointKey = Clearing;
		Action.Resource = EWorldBuilderTriggerResource::Metal;
		Action.Amount = CrateAmount;
		Action.Side = ESide::Players;
	});
	const TPair<EWorldBuilderStrike, FVector2D> Strikes[] = {
		{EWorldBuilderStrike::FlareCurtain, CratePlace},
		{EWorldBuilderStrike::Minefield, MinePlace},
		{EWorldBuilderStrike::FireBarrage, FirePlace},
		{EWorldBuilderStrike::Paratroopers, JumpPlace}
	};
	for (const TPair<EWorldBuilderStrike, FVector2D>& Each : Strikes)
	{
		const int32 Key = FindFilmRegion(M_Editor->GetDocument()->Mission, Each.Value);
		AddFilmLine(Commands, EKind::CallStrike, [Key, Strike = Each.Key](FWorldBuilderStatement& Action)
		{
			Action.PointKey = Key;
			Action.Side = ESide::Players;
			Action.Strike = Strike;
		});
	}
	AddFilmLine(Commands, EKind::GrantStrike, [](FWorldBuilderStatement& Action)
	{
		Action.Side = ESide::Players;
		Action.Strike = GivenStrike;
		Action.Number = GivenTimes;
	});
	AddFilmLine(Commands, EKind::SetEndText, [](FWorldBuilderStatement& Action) { Action.Text = EndWords; });
}

void UWorldBuilderEditorTestSubsystem::AddFilmsOfFilmTest()
{
	using namespace WorldBuilderEditorFilmStepsPrivate;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	// After the picture of the base, and over before another trigger holds the camera.
	AddFilmTrigger(Commands, TEXT("a flight"));
	AddFilmLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.4f; });
	AddFilmLine(Commands, EKind::FlyCamera, [](FWorldBuilderStatement& Action) { Action.Number = TestFlight; });
	AddFilmLine(Commands, EKind::ShowTitle, [](FWorldBuilderStatement& Action)
	{
		Action.Text = TitleWords;
		Action.DateText = TEXT("April 1945");
	});

	const auto IsAboutBunker = [Key = FindFilmRegion(M_Editor->GetDocument()->Mission, CapturePlace)](FWorldBuilderStatement& Statement)
	{
		Statement.PointKey = Key;
		Statement.Side = ESide::Players;
	};
	AddFilmTrigger(Commands, TEXT("the old bunker"));
	AddFilmLine(Commands, EKind::CaptureTaken, IsAboutBunker);
	AddFilmLine(Commands, EKind::CaptureIsHeld, IsAboutBunker);
	AddFilmLine(Commands, EKind::ChangeVariable, [](FWorldBuilderStatement& Action)
	{
		Action.VariableId = FilmVariable;
		Action.Value = PointsForCapture;
	});
}

void UWorldBuilderEditorTestSubsystem::StepFlightShots()
{
	using namespace WorldBuilderEditorFilmStepsPrivate;
	constexpr float Pitch = -55.f;
	constexpr float DistanceCm = 7000.f;
	constexpr float Seconds = 3.f;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const TArray<FWorldBuilderShot>& Shots = M_Editor->GetDocument()->Mission.Shots;
	const TArray<FWorldBuilderShot> Intro = Shots;
	Mission.SelectShot(Shots.Num() - 1);
	Mission.AddShot({FlightPlace, 0.f, Pitch, DistanceCm});
	Mission.EditShot(FText::GetEmpty(), [Seconds](FWorldBuilderShot& Shot)
	{
		Shot.Flight = TestFlight;
		Shot.Seconds = Seconds;
		Shot.Caption = TEXT("The village");
	});
	Mission.AddShot({FlightPlace + FVector2D(1000.0, 0.0), 0.f, Pitch, DistanceCm});
	Mission.EditShot(FText::GetEmpty(), [Seconds](FWorldBuilderShot& Shot) { Shot.Seconds = Seconds; });
	Check(WorldBuilderShots::ListFlight(Shots, 0) == Intro, TEXT("flight_leaves_the_intro_alone"));
	Check(WorldBuilderShots::ListFlight(Shots, TestFlight).Num() == 2, TEXT("new_shot_joins_the_flight"), FString::FromInt(Shots.Num()));
	Mission.MoveShotUp(Intro.Num());
	Check(WorldBuilderShots::ListFlight(Shots, 0) == Intro && Shots.Last().Flight == TestFlight, TEXT("first_shot_of_a_flight_stays"));
	const FString Problems = ListFilmProblems(*M_Editor);
	Check(Problems.IsEmpty(), TEXT("film_test_has_no_problems"), Problems);
	LookAt(FlightPlace);
}

void UWorldBuilderEditorTestSubsystem::AddCoopFilms()
{
	using namespace WorldBuilderEditorFilmStepsPrivate;
	constexpr float ShotSeconds = 3.f;
	constexpr double StepCm = 1000.0;
	const EWorldBuilderTool OldTool = M_Editor->GetSettings().Tool;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	Mission.Edit(FText::GetEmpty(), [ShotSeconds, StepCm](FWorldBuilderMission& Changed)
	{
		const auto AddShot = [&Changed, ShotSeconds, StepCm](const FVector2D& Place, const int32 Flight)
		{
			FWorldBuilderShot& Shot = Changed.Shots.AddDefaulted_GetRef();
			Shot.From.Focus = Place;
			Shot.To.Focus = Place + FVector2D(StepCm, 0.0);
			Shot.Seconds = ShotSeconds;
			Shot.Flight = Flight;
		};
		AddShot(CoopIntroPlace, WorldBuilderFilmList::Intro);
		AddShot(CoopIntroPlace, WorldBuilderFilmList::Intro);
		AddShot(CoopFlightPlace, TestFlight);
		FWorldBuilderFilmClip& Evening = Changed.FilmClips.AddDefaulted_GetRef();
		Evening.Track = EWorldBuilderFilmTrack::World;
		Evening.Effect = EWorldBuilderFilmEffect::Light;
		Evening.Start = 1.f;
		Evening.Seconds = 1.f;
		FWorldBuilderFilmClip& Words = Changed.FilmClips.AddDefaulted_GetRef();
		Words.Track = EWorldBuilderFilmTrack::Title;
		Words.Preset = EWorldBuilderTitlePreset::Chapter;
		Words.Text = TEXT("Two *commanders*");
		Words.Seconds = ShotSeconds;
		// Both players hear it out of their own copy of the map.
		FWorldBuilderOwnSound& Horn = Changed.OwnSounds.Add_GetRef(MakeHorn());
		FWorldBuilderFilmClip& Call = Changed.FilmClips.AddDefaulted_GetRef();
		Call.Track = Horn.Track;
		Call.SoundId = Horn.Id;
		Call.Seconds = Horn.GetSeconds();
	});
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	FCommands& Commands = Mission.GetTriggers();
	// Only the host knows the number, as in the message.
	const FString Value = WorldBuilderVariableTexts::MakeMark(M_Editor->GetDocument()->Mission.Variables[0].Id);
	// After the message of the first trigger has been read, and over long before the co-op test looks at the match.
	AddFilmTrigger(Commands, TEXT("both players"));
	AddFilmLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.3f; });
	AddFilmLine(Commands, EKind::FlyCamera, [](FWorldBuilderStatement& Action) { Action.Number = TestFlight; });
	AddFilmLine(Commands, EKind::ShowTitle, [&Value](FWorldBuilderStatement& Action)
	{
		Action.Text = FString(TitleWords) + TEXT(" ") + Value;
		Action.DateText = TEXT("April 1945");
	});
	const FString Problems = ListFilmProblems(*M_Editor);
	Check(Problems.IsEmpty(), TEXT("coop_films_have_no_problems"), Problems);
	M_Editor->GetSettings().Tool = OldTool;
	M_Editor->ApplySettings();
}

#endif
