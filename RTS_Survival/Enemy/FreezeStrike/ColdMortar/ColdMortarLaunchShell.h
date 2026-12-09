// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ColdMortarLaunchShell.generated.h"

class UNiagaraComponent;
class UStaticMeshComponent;

/**
 * @brief The frost shell of a Cold Mortar climbing out of its barrel: seen for a moment at the building, gone above
 * the camera before the strike's own shell falls on the target. Visual only; the strike is UFreezeStrikeSubsystem's.
 * Reads its mesh, trail and climb time from UFreezeStrikeSettings and removes itself when the climb is over.
 */
UCLASS(NotBlueprintable)
class RTS_SURVIVAL_API AColdMortarLaunchShell : public AActor
{
	GENERATED_BODY()

public:
	AColdMortarLaunchShell();

	virtual void Tick(float DeltaSeconds) override;

	/**
	 * @brief Shows the muzzle burst, plays the shot and sends the shell up.
	 * @param MuzzleLocation Mouth of the barrel.
	 * @param LaunchDirection Along the barrel, out of the mouth.
	 */
	void Launch(const FVector& MuzzleLocation, const FVector& LaunchDirection);

private:
	void Launch_ShowMuzzleBurst() const;
	void Launch_SetupShell();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_ShellMesh;

	UPROPERTY()
	TObjectPtr<UNiagaraComponent> M_Trail;

	FVector M_MuzzleLocation = FVector::ZeroVector;

	FVector M_LaunchDirection = FVector::UpVector;

	// cm per second along the barrel; set from the climb height and time of the settings.
	float M_ClimbSpeed = 0.f;

	float M_ClimbedSeconds = 0.f;
};
