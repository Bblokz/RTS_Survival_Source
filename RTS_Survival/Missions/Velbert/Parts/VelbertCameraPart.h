// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Parts/VelbertPart.h"

#include "VelbertCameraPart.generated.h"

class ACPPController;
class UPlayerCameraController;

/**
 * @brief Keeps the player's camera over the play area: the box of the actor with the tag VEL_CameraBounds.
 * The shared camera refuses every move that ends outside a registered box, films included. So the box is released for
 * a film, and it only comes back once the film is over and the camera stands inside.
 * @note A map without that actor has no limit, and that is no error.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertCameraPart : public UVelbertPart
{
	GENERATED_BODY()

public:
	virtual void Step(float Seconds) override;
	virtual void ApplyCheckpoint(const FVelbertCheckpoint& Checkpoint) override;

	/** @brief Call it right before a film starts. */
	void Release();

	/** @return Where the camera is, where it looks and whether the box holds it, for the log. */
	FString Describe() const;

protected:
	virtual void OnBegin() override;

private:
	void NoteFilm(FName Film);
	/** @return False while there is no headquarters to look at yet. */
	bool GoHome(const ACPPController& Controller);
	void Limit(UPlayerCameraController& Camera);
	ACPPController* GetController() const;
	UPlayerCameraController* GetCamera() const;
	/** @return True without a box as well. */
	bool GetIsInside(const FVector& Place) const;

	UPROPERTY()
	TWeakObjectPtr<AActor> M_Box;

	// The film that ran at the last step.
	FName M_LastFilm;
	bool bM_IsLimited = false;
	// At the start, after the opening and after a checkpoint the camera goes to the headquarters.
	bool bM_GoesHome = true;
	bool bM_IsHomeOutsideTold = false;
};
