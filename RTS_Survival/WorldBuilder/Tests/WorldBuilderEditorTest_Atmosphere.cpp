// Copyright (C) Bas Blokzijl - All rights reserved.

// Steps of the automatic builder test for the light, lamps, local fog, sounds, effects, the camera, ranks, repairs, resource
// fields, energy and the freeze strike. The play test looks whether they work in a match.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilderTriggers.h"
#include "WorldBuilderEditorTestPlaces.h"

namespace WorldBuilderEditorAtmosphereStepsPrivate
{
	using namespace WorldBuilderEditorTestPlaces;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;
	using ESide = EWorldBuilderTriggerSide;
	using FCommands = FWorldBuilderTriggerEditor;

	// Triggers of this test, counted from the end of the list.
	constexpr int32 LookFromEnd = 6;
	constexpr int32 RepairFromEnd = 5;
	constexpr int32 LowOreFromEnd = 4;
	constexpr int32 EnergyFromEnd = 2;
	constexpr int32 CameraFromEnd = 1;
	// Two things in one region stand this far from its middle.
	const FVector2D Aside(800.0, 0.0);

	void AddLookLine(FCommands& Commands, const EKind Kind,
	                 const TFunctionRef<void(FWorldBuilderStatement&)> Change = [](FWorldBuilderStatement&) {})
	{
		Commands.AddStatement(Kind);
		Commands.EditStatement(FText::GetEmpty(), Change);
	}

	void AddLookTrigger(FCommands& Commands, const TCHAR* const Name)
	{
		constexpr bool bIsFinal = true;
		Commands.AddTrigger();
		Commands.Rename(FString::Printf(TEXT("%s: %s"), AtmosphereTestName, Name), bIsFinal);
	}

	void AddLookPoints(FCommands& Commands, const int32 Points)
	{
		AddLookLine(Commands, EKind::ChangeVariable, [Points](FWorldBuilderStatement& Action)
		{
			Action.VariableId = AtmosphereVariable;
			Action.Value = Points;
		});
	}

	int32 FindRegionAt(const FWorldBuilderMission& Mission, const FVector2D& Place)
	{
		const FWorldBuilderPoint* const Found = Mission.Points.FindByPredicate([&Place](const FWorldBuilderPoint& Point)
		{
			return Point.Position == Place;
		});
		return Found ? Found->Key : INDEX_NONE;
	}

	int32 FindForceAt(const FWorldBuilderMission& Mission, const FVector2D& Place)
	{
		const FWorldBuilderGroup* const Found = Mission.Groups.FindByPredicate([&Place](const FWorldBuilderGroup& Group)
		{
			return Group.Position == Place;
		});
		return Found ? Found->Key : INDEX_NONE;
	}

	/** @return A vehicle of the enemy that the freeze strike can stop, or none. */
	FName FindEnemyTank(const UWorldBuilderCatalog& Catalog)
	{
		const FWorldBuilderUnitEntry* const Found = Catalog.Units.FindByPredicate([](const FWorldBuilderUnitEntry& Unit)
		{
			return not Unit.bIsForPlayer && WorldBuilderUnitRules::GetKind(Unit.Unit.ToTrainingOption()) == EWorldBuilderUnitKind::LightTanks;
		});
		return Found ? Found->Id : NAME_None;
	}

	/** @return What the check says about the triggers of this test. */
	FString ListLookProblems(const UWorldBuilderEditor& Editor)
	{
		FString Problems;
		for (const FWorldBuilderTriggerIssue& Found : WorldBuilderTriggerCheck::Find(*Editor.GetDocument(), *Editor.GetCatalog()))
		{
			const FString Text = Found.Issue.Text.ToString();
			Problems += Text.Contains(AtmosphereTestName) ? Text + TEXT(" ") : FString();
		}
		return Problems;
	}
}

void UWorldBuilderEditorTestSubsystem::AddAtmosphereSteps()
{
	using namespace WorldBuilderEditorAtmosphereStepsPrivate;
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
	const auto OpenValue = [this, Select](const EKind Kind, const EField Field)
	{
		Select(LookFromEnd, ERole::Action, Kind);
		M_Widget->GetTriggerScreen()->OpenValuePicker(Field);
	};
	M_Steps.Add({TEXT("atmosphere_places"), [this] { StepAtmospherePlaces(); }, false});
	M_Steps.Add({TEXT("12c_lamp_off"), [this] { StepLampsForTriggers(); }, bPicture});
	M_Steps.Add({TEXT("12c_fog_hidden"), [this] { StepFogForTriggers(); }, bPicture});
	M_Steps.Add({TEXT("12c_background_sounds"), [this] { StepBackgroundSounds(); }, bPicture});
	M_Steps.Add({TEXT("atmosphere_screen"), [this]
	{
		// The trigger screen opens after the step that chooses its tool.
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
		M_Editor->ApplySettings();
		M_Editor->GetMission().GetTriggers().ReturnToScreen();
	}, false});
	M_Steps.Add({TEXT("atmosphere_test"), [this] { StepAtmosphereTest(); }, false});
	M_Steps.Add({TEXT("12c_light"), [Select] { Select(LookFromEnd, ERole::Action, EKind::ChangeLight); }, bPicture});
	M_Steps.Add({TEXT("12c_sounds"), [OpenValue] { OpenValue(EKind::PlayAmbience, EField::Ambience); }, bPicture});
	M_Steps.Add({TEXT("12c_battle_music"), [OpenValue] { OpenValue(EKind::BattleMusic, EField::Switch); }, bPicture});
	M_Steps.Add({TEXT("12c_explosion"), [OpenValue] { OpenValue(EKind::ShowExplosion, EField::ExplosionSize); }, bPicture});
	M_Steps.Add({TEXT("12c_fire"), [OpenValue] { OpenValue(EKind::ShowFire, EField::FireSize); }, bPicture});
	M_Steps.Add({TEXT("12c_freeze_strike"), [OpenValue] { OpenValue(EKind::CallStrike, EField::Strike); }, bPicture});
	M_Steps.Add({TEXT("12c_promote"), [Select] { Select(LookFromEnd, ERole::Action, EKind::PromoteTarget); }, bPicture});
	M_Steps.Add({TEXT("12c_repair"), [Select] { Select(RepairFromEnd, ERole::Action, EKind::RepairTarget); }, bPicture});
	M_Steps.Add({TEXT("12c_resources"), [Select] { Select(LowOreFromEnd, ERole::Event, EKind::ResourcesRunLow); }, bPicture});
	M_Steps.Add({TEXT("12c_energy"), [Select] { Select(EnergyFromEnd, ERole::Condition, EKind::EnergyIsShort); }, bPicture});
	M_Steps.Add({TEXT("12c_hold_camera"), [Select] { Select(CameraFromEnd, ERole::Action, EKind::HoldCamera); }, bPicture});
	M_Steps.Add({TEXT("12c_buried_vehicle"), [this, Select]
	{
		Select(CameraFromEnd, ERole::Action, EKind::HoldCamera);
		StepBuriedVehicleEvent();
	}, bPicture});
	M_Steps.Add({TEXT("12c_search"), [this, Select]
	{
		Select(CameraFromEnd, ERole::Action, EKind::HoldCamera);
		StepAtmosphereSearch();
	}, bPicture});
	M_Steps.Add({TEXT("atmosphere_end"), [this]
	{
		M_Widget->GetTriggerScreen()->ClosePopup();
		M_Widget->CloseTriggerScreen();
		M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
		M_Editor->ApplySettings();
	}, false});
}

void UWorldBuilderEditorTestSubsystem::StepAtmospherePlaces()
{
	using namespace WorldBuilderEditorAtmosphereStepsPrivate;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	PlaceOwnUnits(CarePlace);
	(void)PlaceGroup(EWorldBuilderGroupType::Guard, FreezePlace);
	const FName Tank = FindEnemyTank(*M_Editor->GetCatalog());
	Mission.EditSelectedGroup(FText::GetEmpty(), [Tank](FWorldBuilderGroup& Group) { Group.Units = {{Tank, 1}}; });
	Place(TEXT("radixite_crystal_large"), OrePlace);

	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	Mission.SetPlacedShape(EWorldBuilderRegionShape::Circle);
	(void)PlacePoint(TEXT("Workshop"), CarePlace);
	(void)PlacePoint(TEXT("Blackout"), LightsOffPlace);
	(void)PlacePoint(TEXT("Crystals"), OrePlace);
	(void)PlacePoint(TEXT("Cold spot"), FreezePlace);
	Mission.SetPlacedShape(EWorldBuilderRegionShape::None);
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	FString Missing;
	for (const FVector2D& Each : {CarePlace, LightsOffPlace, OrePlace, FreezePlace})
	{
		Missing += Now.FindRegion(FindRegionAt(Now, Each)) ? FString() : Each.ToString() + TEXT(" ");
	}
	const bool bHasForces = FindForceAt(Now, CarePlace) != INDEX_NONE && FindForceAt(Now, FreezePlace) != INDEX_NONE;
	Check(Missing.IsEmpty() && bHasForces && not Tank.IsNone(), TEXT("places_of_the_atmosphere_test"), Missing);
}

void UWorldBuilderEditorTestSubsystem::StepLampsForTriggers()
{
	using namespace WorldBuilderEditorAtmosphereStepsPrivate;
	constexpr bool bIsFinal = true;
	const TArray<FWorldBuilderLamp>& Lamps = M_Editor->GetDocument()->Lamps;
	const int32 Before = Lamps.Num();
	PlaceLamp(LightsOffPlace, EWorldBuilderLampKind::StreetLamp);
	for (const FVector2D& Each : {CarePlace - Aside, CarePlace + Aside})
	{
		PlaceLamp(Each, EWorldBuilderLampKind::StreetLamp);
		M_Editor->GetLamps().ChangeShown([](FWorldBuilderLamp& Lamp) { Lamp.bIsOffAtStart = true; }, bIsFinal);
	}
	const bool bIsPlaced = Lamps.Num() == Before + 3;
	Check(bIsPlaced && not Lamps[Before].bIsOffAtStart && Lamps[Before + 1].bIsOffAtStart && Lamps[Before + 2].bIsOffAtStart,
	      TEXT("lamps_can_be_off_at_the_start"), FString::FromInt(Lamps.Num() - Before));
	Check(M_Editor->GetLampLights()->GetShownCount() == Lamps.Num(), TEXT("builder_shows_lamps_that_are_off"));
	M_Widget->OpenLightSection(EWorldBuilderLightSection::Lamps);
	LookAt(CarePlace);
}

void UWorldBuilderEditorTestSubsystem::StepFogForTriggers()
{
	using namespace WorldBuilderEditorAtmosphereStepsPrivate;
	constexpr bool bIsFinal = true;
	const TArray<FWorldBuilderFog>& Fog = M_Editor->GetDocument()->Fog;
	const int32 Before = Fog.Num();
	M_Editor->Cancel();
	PlaceFog(LightsOffPlace, WorldBuilderFogs::MakeLook(EWorldBuilderFogKind::CityHaze));
	for (const FVector2D& Each : {CarePlace - Aside, CarePlace + Aside})
	{
		PlaceFog(Each, WorldBuilderFogs::MakeLook(EWorldBuilderFogKind::CityHaze));
		M_Editor->GetFog().ChangeSelected([](FWorldBuilderFog& Square) { Square.bIsHiddenAtStart = true; }, bIsFinal);
	}
	const bool bIsPlaced = Fog.Num() == Before + 3;
	Check(bIsPlaced && not Fog[Before].bIsHiddenAtStart && Fog[Before + 1].bIsHiddenAtStart && Fog[Before + 2].bIsHiddenAtStart,
	      TEXT("fog_can_be_hidden_at_the_start"), FString::FromInt(Fog.Num() - Before));
	Check(M_Editor->GetFogSheets()->GetShownCount() == Fog.Num(), TEXT("builder_shows_hidden_fog"));
	M_Widget->OpenLightSection(EWorldBuilderLightSection::Fog);
	LookAt(CarePlace);
}

void UWorldBuilderEditorTestSubsystem::StepBackgroundSounds()
{
	M_Editor->Cancel();
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	M_Editor->SetAmbience(EWorldBuilderAmbience::Desert);
	Check(Document.Ambience == EWorldBuilderAmbience::Desert, TEXT("map_has_background_sounds"));
	M_Editor->Undo();
	Check(Document.Ambience == EWorldBuilderAmbience::None, TEXT("undo_background_sounds"));
	M_Editor->Redo();
	Check(Document.Ambience == EWorldBuilderAmbience::Desert, TEXT("redo_background_sounds"));
	M_Widget->OpenLightSection(EWorldBuilderLightSection::Sounds);
}

void UWorldBuilderEditorTestSubsystem::StepAtmosphereTest()
{
	using namespace WorldBuilderEditorAtmosphereStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const int32 Before = Mission.Triggers.Num();
	constexpr bool bIsFinal = true;
	Check(Commands.AddVariable() && Commands.GetVariable()->Id == AtmosphereVariable, TEXT("add_atmosphere_variable"));
	Commands.Rename(TEXT("Atmosphere test points"), bIsFinal);
	AddLookOfMap();
	AddAtmosphereResults();
	const FString Problems = ListLookProblems(*M_Editor);
	Check(Mission.Triggers.Num() == Before + LookFromEnd && Problems.IsEmpty(), TEXT("atmosphere_test_has_no_problems"), Problems);
}

void UWorldBuilderEditorTestSubsystem::AddLookOfMap()
{
	using namespace WorldBuilderEditorAtmosphereStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const auto At = [&Mission](const FVector2D& Place)
	{
		return [Key = FindRegionAt(Mission, Place)](FWorldBuilderStatement& Action) { Action.PointKey = Key; };
	};
	const int32 Care = FindForceAt(Mission, CarePlace);
	AddLookTrigger(Commands, TEXT("the look of the map"));
	AddLookLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.f; });
	AddLookLine(Commands, EKind::PlayAmbience, [](FWorldBuilderStatement& Action) { Action.Ambience = LastAmbience; });
	AddLookLine(Commands, EKind::BattleMusic, [](FWorldBuilderStatement& Action) { Action.Switch = EWorldBuilderSwitch::On; });
	AddLookLine(Commands, EKind::ChangeLight, [](FWorldBuilderStatement& Action)
	{
		Action.Seconds = 5.f;
		Action.SunHeight = LastSunHeight;
		Action.SunYaw = LastSunYaw;
		Action.SunBrightness = 80;
		Action.MapFog = 150;
	});
	AddLookLine(Commands, EKind::TurnLightsOn, At(CarePlace));
	AddLookLine(Commands, EKind::ShowFog, At(CarePlace));
	AddLookLine(Commands, EKind::TurnLightsOff, At(LightsOffPlace));
	AddLookLine(Commands, EKind::RemoveFog, At(LightsOffPlace));
	AddLookLine(Commands, EKind::ShowExplosion, At(LightsOffPlace));
	AddLookLine(Commands, EKind::ShowFire, At(LightsOffPlace));
	AddLookLine(Commands, EKind::PromoteTarget, [Care](FWorldBuilderStatement& Action)
	{
		Action.TargetKey = Care;
		Action.Number = CareRank;
	});
	AddLookLine(Commands, EKind::StopTarget, [Care](FWorldBuilderStatement& Action)
	{
		Action.TargetKey = Care;
		Action.Seconds = 6.f;
	});
	AddLookLine(Commands, EKind::CallStrike, [&At](FWorldBuilderStatement& Action)
	{
		At(FreezePlace)(Action);
		Action.Side = ESide::Players;
		Action.Strike = EWorldBuilderStrike::FreezeStrike;
	});
}

void UWorldBuilderEditorTestSubsystem::AddAtmosphereResults()
{
	using namespace WorldBuilderEditorAtmosphereStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	const int32 Care = FindForceAt(Mission, CarePlace);
	const auto IsAboutOre = [Key = FindRegionAt(Mission, OrePlace)](FWorldBuilderStatement& Statement) { Statement.PointKey = Key; };
	const auto HasLittleOre = [&IsAboutOre](FWorldBuilderStatement& Statement)
	{
		IsAboutOre(Statement);
		Statement.Percent = 50;
	};
	AddLookTrigger(Commands, TEXT("a repair"));
	AddLookLine(Commands, EKind::TargetWeakened, [Care](FWorldBuilderStatement& Event)
	{
		Event.TargetKey = Care;
		Event.Percent = 60;
	});
	AddLookLine(Commands, EKind::RepairTarget, [Care](FWorldBuilderStatement& Action)
	{
		Action.TargetKey = Care;
		Action.Percent = RepairedPercent;
	});
	AddLookPoints(Commands, PointsForRepair);

	AddLookTrigger(Commands, TEXT("little ore"));
	AddLookLine(Commands, EKind::ResourcesRunLow, HasLittleOre);
	AddLookLine(Commands, EKind::ResourcesAreUsedUp, [&IsAboutOre](FWorldBuilderStatement& Condition)
	{
		IsAboutOre(Condition);
		Condition.bIsNegated = true;
	});
	AddLookPoints(Commands, PointsForLowOre);

	AddLookTrigger(Commands, TEXT("no ore"));
	AddLookLine(Commands, EKind::ResourcesUsedUp, IsAboutOre);
	AddLookLine(Commands, EKind::ResourcesAreLow, HasLittleOre);
	AddLookPoints(Commands, PointsForNoOre);

	AddLookTrigger(Commands, TEXT("the lights flicker"));
	AddLookLine(Commands, EKind::EnergyRunsShort);
	AddLookLine(Commands, EKind::EnergyIsShort);
	AddLookPoints(Commands, PointsForEnergy);

	// After the pictures at the start and long before the one at the end.
	AddLookTrigger(Commands, TEXT("a short film"));
	AddLookLine(Commands, EKind::TimePassed, [](FWorldBuilderStatement& Event) { Event.Minutes = 0.9f; });
	AddLookLine(Commands, EKind::ShakeCamera);
	AddLookLine(Commands, EKind::HoldCamera, [](FWorldBuilderStatement& Action) { Action.Seconds = 3.f; });
}

void UWorldBuilderEditorTestSubsystem::StepBuriedVehicleEvent()
{
	using namespace WorldBuilderEditorAtmosphereStepsPrivate;
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	FCommands& Commands = M_Editor->GetMission().GetTriggers();
	// Only looked at: no squad of the play test digs, and there every trigger has to happen.
	AddLookLine(Commands, EKind::VehicleDugOut, [Key = FindRegionAt(Mission, OrePlace)](FWorldBuilderStatement& Event)
	{
		Event.PointKey = Key;
	});
	Check(not ListLookProblems(*M_Editor).IsEmpty(), TEXT("region_without_a_buried_vehicle_is_a_problem"));
}

void UWorldBuilderEditorTestSubsystem::StepAtmosphereSearch()
{
	using namespace WorldBuilderEditorAtmosphereStepsPrivate;
	UW_WorldBuilderTriggers* const Screen = M_Widget->GetTriggerScreen();
	const FWorldBuilderMission& Mission = M_Editor->GetDocument()->Mission;
	// The event of the last picture goes away again.
	constexpr int32 AddedAndEdited = 2;
	for (int32 Step = 0; Step < AddedAndEdited && Mission.Triggers.Last().Events.Num() > 1; ++Step)
	{
		M_Editor->Undo();
	}
	Check(ListLookProblems(*M_Editor).IsEmpty(), TEXT("undo_buried_vehicle_event"));
	const FWorldBuilderTrigger Before = Mission.Triggers.Last();
	Screen->OpenStatementPicker(ERole::Action);
	Screen->SearchPicker(TEXT("cutscene"));
	Screen->MovePicker(1);
	Screen->ConfirmPicker();
	const FWorldBuilderStatement* const Added = M_Editor->GetMission().GetTriggers().GetStatement();
	Check(Added && Added->Kind == EKind::HoldCamera && Mission.Triggers.Last().Actions.Num() == Before.Actions.Num() + 1,
	      TEXT("search_finds_the_camera"));
	M_Editor->Undo();
	Check(Mission.Triggers.Last() == Before, TEXT("undo_found_camera"));
	Screen->OpenStatementPicker(ERole::Action);
	Screen->SearchPicker(TEXT("light"));
}

#endif
