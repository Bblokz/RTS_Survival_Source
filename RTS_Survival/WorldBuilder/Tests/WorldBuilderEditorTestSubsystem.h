// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderEditorTestSubsystem.generated.h"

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
	};

	void AddSteps();
	void StepSculpt();
	void StepPaint();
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
	void StepLight();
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
	/** Four triggers, one of each cause, that the play test waits for. */
	void StepTriggers();
	void StepTriggerRules();
	void StepPlayerRules();
	void StepMissionEnemyAI();
	void StepSaveMission();
	/** A small co-op map: two players, an enemy base and one objective. The co-op test plays it. */
	void StepBuildCoopMap();
	void StepSaveCoopMap();
	/** A skirmish map with four starts that the lobby also offers to two people. The co-op test plays it. */
	void StepBuildSkirmishMap();
	void StepSaveSkirmishMap();
	/** Places a force with the tool of the Enemy panel. @return Its key. */
	int32 PlaceGroup(EWorldBuilderGroupType Type, const FVector2D& Position);
	int32 PlacePoint(const FString& Name, const FVector2D& Position);
	void DeleteMapsNamed(const FString& Name) const;
	void StepDamagedFiles();
	void StepUnfairFiles();
	void Check(bool bCondition, const FString& Name, const FString& Details = FString());
	/** One press, hold and release at two places on the ground, given in cm from the map centre. */
	void Stroke(const FVector2D& From, const FVector2D& To, bool bShift = false);
	void Place(FName Id, const FVector2D& Position, float Yaw = 0.f);
	float GetHeightAt(const FVector2D& Position) const;
	bool TakePicture(const FString& Name);

	UPROPERTY()
	TObjectPtr<UWorldBuilderEditor> M_Editor = nullptr;

	UPROPERTY()
	TObjectPtr<UW_WorldBuilder> M_Widget = nullptr;

	TArray<FStep> M_Steps;
	int32 M_NextStep = 0;
	int32 M_FramesInStep = 0;
	int32 M_FailedChecks = 0;
	double M_StartSeconds = 0.0;
};
