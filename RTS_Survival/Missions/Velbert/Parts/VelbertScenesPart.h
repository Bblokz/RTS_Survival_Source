// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertScenesPart.generated.h"

class UInstancedStaticMeshComponent;
struct FMissionCameraTourShot;

/**
 * @brief What only happens for the eye: the scenes inside the films (lamp, plane and shells of the opening, the lit mills
 * at the end), and the dashes on the ground that show how far the column sees. Changes nothing of the mission clock.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertScenesPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Match(const FVelbertState& State, bool bInstant) override;
	virtual void Step(float Seconds) override;

	/** @brief Moves the camera of a film to where its subject really is, for example the lost headquarters. */
	void FitShots(FName Film, TArray<FMissionCameraTourShot>& Shots) const;

private:
	void BeginFilm(FName Film);
	/** @param Before Seconds of the film at the last step. */
	void StepFilm(float Before) const;
	void StepOpening(float Before) const;
	void EndFilm(FName Film) const;
	/** @return True in the one step in which the film reaches this second. */
	bool GetIsNow(float Before, float Second) const { return Before < Second && M_FilmSeconds >= Second; }
	void SetMills(int32 State) const;

	void MatchStrip();
	void ShowStrip(bool bIsShown);
	void BuildStrip();
	/** @brief Lays dashes on both sides of one leg of the road. */
	void AddDashes(const TArray<FVector>& Road, int32 Leg, double SightCm, const FVector& Scale) const;

	FName M_Film;
	float M_FilmSeconds = 0.f;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> M_Strip = nullptr;
	bool bM_IsStripShown = false;
};
