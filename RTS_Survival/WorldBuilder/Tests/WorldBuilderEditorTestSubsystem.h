// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderLamp.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRoad.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderGizmo.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderEditorTestSubsystem.generated.h"

class AWorldBuilderCameraPawn;
class FWorldBuilderTriggerEditor;
class UWorldBuilderEditor;
class UW_WorldBuilder;

/**
 * @brief Drives the whole builder, started with -RTSWorldBuilderTest on a template map in builder mode: terrain, paint,
 * objects, undo, starts, map check, mirror, light, saving and damaged files. It saves the map "WB automatic test", which
 * the play test uses. Pictures go to -RTSWorldBuilderShots=<folder>; logs RTS_WORLDBUILDER_TEST RESULT PASS or FAIL.
 */
UCLASS()
class UWorldBuilderEditorTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FStep
	{
		FString Name;
		TFunction<void()> Run;
		// Takes a picture before the next step.
		bool bPicture = false;
		// For work on other threads: the picture and the next step come when it says true.
		TFunction<bool()> GetIsDone;
	};

	void AddSteps();
	void StepSculpt();
	void StepPaint();
	void StepCliffs();
	/** Clicks a road of one kind on the map, point by point, and finishes it. */
	void LayRoad(EWorldBuilderRoadKind Kind, const TArray<FVector2D>& Points);
	void StepRoads();
	void StepLevelRoad();
	/** Goes back to the map from before the cliffs and roads. */
	void StepUndoRoads();
	void StepEveryObject();
	void StepEditObjects();
	void StepClearObjects();
	/** A skirmish shows no mission tools; a mission and a co-op map show all three. */
	void StepToolsOfKinds();
	void StepCopyAndPaste();
	/** The mission map has enemy forces, so changing it to skirmish must ask first. */
	void StepChangeKind();
	void StepScatter();
	void StepStarts();
	/** Points the camera at a place, for the next picture. */
	void LookAt(const FVector2D& Position) const;
	void StepBlockedStarts();
	void StepMirror();
	void CheckMirroredObjects(const TCHAR* Name);
	void StepMirrorFour();
	void StepBucket();
	void StepBucketOff();
	/** Leaves both points of a ramp standing for the picture. */
	void StepRampPoints();
	void StepRampPointsOff();
	/** An object at the mouse, with the keys that turn it beside it. */
	void StepTurnKeys();
	/** Puts the mouse on the map, right of the panel, or gives it back to the player. */
	void SetMouseOnMap(bool bIsOnMap) const;
	void StepMarquee();
	void StepGizmo();
	void HoldKey(EWorldBuilderGizmoMode Mode, const FVector2D& From, const FVector2D& To);
	void CheckArcAndBlock(int32 Key);
	void CheckHeldKeys(int32 Key);
	void CheckStartGizmo();
	/** One selected object close by, as if the key of this mode is held. */
	void ShowGizmo(EWorldBuilderGizmoMode Mode);
	void StepRow();
	void StepWidePalette();
	/** Badges on the objects, in all their combinations, and none on units and doodads. */
	void StepBadges();
	void StepBadgesOff();
	/** Mirroring as a switch: every change also happens on the other side, and one undo takes both back. */
	void StepAutoMirror();
	void StepSwapStarts();
	void StepUnitWindow();
	void StepUnitWindowUndo();
	void StepLight();
	/** The steps of the local fog: every way to change a square, every look, and undo of all of it. */
	void AddFogSteps();
	void PlaceFog(const FVector2D& Position, const FWorldBuilderFogLook& Look);
	void StepFog();
	void StepFogLooks();
	void StepUndoFog();
	/** Two squares that the play test and the co-op test look for. */
	void PlaceFogForMatch();
	/** The steps of the view: pathing, grid with snapping, hidden layers and kept camera views. */
	void AddViewSteps();
	void StepPathing();
	void StepGrid();
	void StepHiddenLayer();
	void StepHiddenLamp();
	void StepCameraViews();
	void StepUndoView();
	/** The steps for select alike, replace, the brush set and the recovery copy. */
	void AddReuseSteps();
	/** Selects one object with a click. */
	void ClickObject(const FVector2D& Position);
	void StepSelectAlike();
	void StepReplaceChoice();
	void StepReplaced();
	void StepBrushSet();
	void StepRecovery();
	void StepReuseOff();
	/** The game closes with a change that is not saved; the script of the test looks for the copy. */
	void StepCloseWithChanges();
	/** The steps of the placed lights and of every light function. */
	void AddLampSteps();
	void PlaceLamp(const FVector2D& Position, EWorldBuilderLampKind Kind);
	void StepLamps();
	void StepLampKinds();
	void StepUndoLamps();
	void StepCloudMasks();
	void StepLightFunction(int32 Index);
	void StepUndoClouds();
	/** Two lights and two cloud masks that the play test and the co-op test look for. */
	void PlaceLampsForMatch();
	void StepBuildPlayMap();
	void StepSaveAndLoad();
	/** Turns the saved play map into a mission with one force of every type, an enemy building and objectives. */
	void StepMissionForces();
	void StepPoints();
	/** Shows a force with its route and the open list of points. */
	void StepRoutePanel();
	void StepMirrorForces();
	/** Places a circle and a box, pulls an edge, and adds a building and a force for the objectives. */
	void StepRegions();
	void StepMissionObjectives();
	/** One objective of every other kind. */
	void StepOtherObjectives();
	/** The steps of the trigger editor: its commands, its screen with every window, and choosing on the map. */
	void AddTriggerSteps();
	/** Five triggers that the play test waits for, with a condition, a wait and a repeat among them. */
	void StepTriggers();
	void AddOpeningTrigger();
	void AddTriggersOfObjectives();
	void AddRepeatingTrigger();
	/** Chooses the value of the chosen line with a click on the map. */
	void PickForTrigger(EWorldBuilderField Field, const FVector2D& Position);
	void StepTriggerScreen();
	void StepTriggerRules();
	/** Pictures of the list of problems, the boxes for a time, whose base is attacked and the kinds of units. */
	void AddTriggerPanelSteps();
	void StepTriggerProblems();
	void StepTriggerBases();
	void StepTriggerUnitFilter();
	void StepEndTriggerPanels();
	/** An objective that a trigger decides, with pictures of its trigger and of the objectives panel. The play test plays it. */
	void AddObjectiveTriggerSteps();
	void StepObjectiveTrigger();
	void StepObjectiveWithoutTrigger();
	void StepObjectiveTexts();
	/** Variables, If/Then/Else and the unit that set a trigger off, in a trap that the play test plays. */
	void AddVariableSteps();
	/** The search, where something is used, the newer templates and the log of a match; they leave the map as it was. */
	void AddTriggerToolSteps();
	void StepTriggerSearch();
	void StepWhereUsed();
	/** Deletes and pastes while the list shows only some of the triggers. */
	void StepShortList();
	void StepNewTemplates();
	void StepTriggerLog();
	void StepTriggerLogRules();
	void StepTrap();
	void StepTrapResult();
	/** @param Region Key of the region in which the enemy unit appears. */
	void AddTrapTriggers(int32 Region);
	void AddTrapResult();
	void StepVariableProblems(FWorldBuilderTriggerEditor& Commands);
	void StepVariableRules(FWorldBuilderTriggerEditor& Commands);
	/** Strikes, orders, planes, the clock, music and marks. The play test plays them. */
	void AddFieldTestSteps();
	/** Enemy vehicles for the strike, and the places of the field test. */
	void StepFieldForces();
	void StepFieldTest();
	void AddFieldOrders(int32 Target);
	void AddFieldResults(int32 Target);
	void StepFieldSearch();
	void StepEndFieldTest();
	/** Light, lamps, fog, sounds, effects, ranks, repairs, ore, energy and the camera. The play test plays them. */
	void AddAtmosphereSteps();
	void StepAtmospherePlaces();
	/** Lights and fog that are there from the start, and some that wait for a trigger. */
	void StepLampsForTriggers();
	void StepFogForTriggers();
	void StepBackgroundSounds();
	void StepAtmosphereTest();
	void AddLookOfMap();
	void AddAtmosphereResults();
	void StepBuriedVehicleEvent();
	void StepAtmosphereSearch();
	/** A camera flight, a title, the end screen, a crate, strikes, a capture point and a patrol from the air. The play test plays them. */
	void AddFilmSteps();
	void StepFilmPlaces();
	/** An air drop that patrols after it has landed. */
	void StepAirPatrol();
	void StepFilmTest();
	void AddGiftsOfFilmTest();
	void AddFilmsOfFilmTest();
	/** Actions that find their place in the match, and Ctrl + D. The play test looks where the actions were. */
	void AddPlaceTriggerSteps();
	void StepPlaceTriggers();
	void AddUnitPlaceTriggers();
	void StepDuplicate();
	/** Values that events and actions give, with their windows. The play test looks where the actions were. */
	void AddValueSteps();
	void StepValuePlaces();
	void StepValueTriggers();
	void StepUseValue();
	/** Numbers, a timer, a wait and loops, with their windows. The play test looks what the variables hold. */
	void AddFlowSteps();
	void StepFlowTriggers();
	/** Orders for units, one after the other, with their windows. The play test looks where the units went. */
	void AddOrderSteps();
	void StepOrderPlaces();
	void StepOrderTriggers();
	/** Events about any unit and what a player does, with their windows. The play test lets all of them happen. */
	void AddEventSteps();
	void StepEventTriggers();
	/** The loss of a unit of the second player, which only the trigger for that player may see. */
	void AddCoopEvents();
	/** Comes after the steps of the intro, which count its shots. */
	void StepFlightShots();
	void AddGuideSteps();
	void StepNewFilm();
	void StepFilmBack();
	void StepNewRegion();
	void StepRegionBack();
	void StepNoFilms();
	void StepNoFilmsNew();
	void StepNoFilmsBack();
	void StepMirroredTarget();
	void UndoToBeforeGuide();
	void StepUndoGuide();
	/** What happens at the start of the co-op map, and when its barracks falls. */
	void AddCoopTriggers();
	/** The intro of the co-op map, and a trigger that flies the camera and shows a title. */
	void AddCoopFilms();
	void StepIntro();
	void StepIntroRules();
	/** The screen of the Films tool: its list, pieces, timeline and playing. What it adds stays in the intro of the test map. */
	void AddCuttingRoomSteps();
	/** Imports sound files that the test makes itself, on the list and on the timeline, and trims one. They stay in the test map. */
	void AddOwnSoundSteps();
	void StepImportSounds();
	void StepOwnSounds();
	void AddListenSteps();
	/** @param What Fails unless the mixer plays this many imported sounds; without a mixer nothing is asked. */
	void CheckOwnSoundsHeard(int32 Count, const TCHAR* What);
	void StepListen();
	void StepSpamPlay();
	void StepHoverFiles();
	void StepDropOnTimeline();
	void StepDropped();
	void StepSoundWindow();
	void StepTrimSound();
	void StepTrimmed();
	void StepBrokenSound();
	void StepBrokenSoundLeft();
	void StepRoomLibrary();
	void StepRoomPieces();
	void StepRoomCuts();
	void StepRoomPlays();
	void StepRoomStops();
	void StepRoomWholeScreen();
	void StepRoomCloses();
	AWorldBuilderCameraPawn* GetCamera() const;
	void StepPlayerRules();
	void StepMissionEnemyAI();
	void StepSaveMission();
	/** A small co-op map: two players, an enemy base and one objective. The co-op test plays it. */
	void StepBuildCoopMap();
	void StepSaveCoopMap();
	/** The question who the enemy is, and what follows from the answer. The co-op test plays the map with a German enemy. */
	void AddFactionSteps();
	void StepFactionDialog();
	void StepChooseFaction();
	void ShowTanks(EWorldBuilderOwner Owner);
	void CheckPalette(EWorldBuilderOwner Owner);
	void AddGermanAttacks();
	void StepSaveGermanMap();
	/** A skirmish map with four starts that the lobby also offers to two people. The co-op test plays it. */
	void StepBuildSkirmishMap();
	void StepSaveSkirmishMap();
	/** A tank and a squad for each player, so that a match between two PCs shows whether both see them. */
	void PlaceUnitsAtStarts();
	/** Places a force with the tool of the Enemy panel. @return Its key. */
	int32 PlaceGroup(EWorldBuilderGroupType Type, const FVector2D& Position);
	/** Places a squad and a vehicle of the player. */
	void PlaceOwnUnits(const FVector2D& Position);
	int32 PlacePoint(const FString& Name, const FVector2D& Position);
	void DeleteMapsNamed(const FString& Name) const;
	void StepDamagedFiles();
	void StepUnfairFiles();
	void Check(bool bCondition, const FString& Name, const FString& Details = FString());
	/** One press, hold and release at two places on the ground, given in cm from the map centre. */
	void Stroke(const FVector2D& From, const FVector2D& To, bool bShift = false);
	/** Like Stroke, with a screen that looks straight down, for the tools that work with places on the screen. */
	void Drag(const FVector2D& From, const FVector2D& To, bool bShift = false);
	void Place(FName Id, const FVector2D& Position, float Yaw = 0.f);
	float GetHeightAt(const FVector2D& Position) const;
	/** @return Whether the step still waits; a step that waits too long fails. */
	bool GetIsWaiting(const FStep& Step);
	bool TakePicture(const FString& Name);

	static constexpr int32 MarqueeObjects = 5;

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	TObjectPtr<UW_WorldBuilder> M_Widget = nullptr;

	TArray<FStep> M_Steps;
	double M_WaitedSince = 0.0;
	int32 M_NextStep = 0;
	int32 M_FramesInStep = 0;
	int32 M_FailedChecks = 0;
	int32 M_CountBeforeRoads = 0;
	TArray<float> M_HeightsBeforeRoads;
	int32 M_CountBeforeFog = 0;
	FWorldBuilderMission M_MissionBeforeGuide;
	TArray<FWorldBuilderObject> M_ObjectsBeforeGuide;
	int32 M_CountBeforeLamps = 0;
	int32 M_ObjectsBeforeView = 0;
	int32 M_CountBeforeReuse = 0;
	int32 M_TriggersBefore = 0;
	double M_StartSeconds = 0.0;
};
