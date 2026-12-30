// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Class.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "Subsystems/WorldSubsystem.h"

#include "UnitDescriptionPictureSubsystem.generated.h"

class UMainGameUI;
class UUserWidget;

/**
 * @brief Photographs unit descriptions on the real HUD, started with -UnitDescriptionPictures=<file.txt>. The file names
 * one training option or expansion type per line; a * in front also takes a picture after the weapon has switched. Each
 * picture goes to Saved/UnitDescriptions/pictures and logs where the panel stands, so overflow shows in the log as well.
 */
UCLASS()
class UUnitDescriptionPictureSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	// The map starts paused behind the start-game widget, which this run has to dismiss.
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;

private:
	struct FPictureJob
	{
		FName Key = NAME_None;
		FTrainingOption Option;
		bool bAlsoAfterSwitch = false;
		// Field defences are hovered in the training menu; other expansions in the expansion menu.
		bool bInTrainingMenu = true;
		// As for an option that misses its requirement, with the requirement panel beside it.
		bool bIsLocked = false;
	};

	UMainGameUI* TryGetHud() const;
	void ReadJobs();
	TArray<UUserWidget*> FindDescriptions(const FPictureJob& Job) const;
	void SetShown(const FPictureJob& Job, bool bIsShown) const;
	void TakePicture(const FPictureJob& Job, const TCHAR* Suffix) const;
	void StartNextJob();

	TArray<FPictureJob> M_Jobs;
	int32 M_JobIndex = INDEX_NONE;
	float M_JobStartSeconds = 0.f;
	int32 M_PicturesTaken = 0;
};
