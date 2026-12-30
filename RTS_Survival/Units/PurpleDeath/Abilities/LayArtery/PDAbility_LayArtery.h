// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_LayArtery.generated.h"

class APDAbility_LayArteryTrail;
class APDRootRunner;
class UStaticMesh;

/**
 * @brief Root Runner toggle: it drives slower and leaves an artery of living growth behind, which withers after a while.
 * The trail is its own actor, so it stays when the worm is switched off or dies.
 * @note Until the growth system can take a loose patch, the trail counts for nothing in the growth itself (NEEDS.md).
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_LayArtery : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	virtual EPDAbility GetAbility() const override { return EPDAbility::LayArtery; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Toggle; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	// A toggle: nothing to wait for, so it can be switched off and on as the path asks.
	virtual int32 GetCooldownSeconds() const override { return 0; }
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

protected:
	virtual void BeginPlay() override;
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	void UpdateLaying();
	APDRootRunner* GetRootRunner() const;
	/** @return False when there is no ground under its tail, as over a gap. */
	bool GetGroundBehind(const APDRootRunner& Runner, FVector& OutGround) const;
	bool EnsureTrail();

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_ArteryMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_ArterySecondMesh;

	TWeakObjectPtr<APDAbility_LayArteryTrail> M_Trail;
	FTimerHandle M_LayTimer;
	// Kept when its patch has withered, so a worm that stands does not lay the same place again.
	TOptional<FVector> M_LastLaid;
};

/** The rules of the artery without a world, so a test can ask them. The numbers are in PDAbility_LayArtery.cpp. */
namespace PDAbilityLayArteryRules
{
	/** @return Share of its own speed that the worm keeps while it lays. */
	float GetSpeedShare();
	/** @return How often the worm looks whether a new patch is due. */
	float GetLaySeconds();
	/** @return Whether it has moved far enough from its last patch for the next one. */
	bool GetShouldLayPoint(const TOptional<FVector>& LastLaid, const FVector& Place);
	/** @return Whether two patches belong to one strand; a jump starts a new one. */
	bool GetShouldJoin(const FVector& From, const FVector& To);
	/** @return How far a patch of this age lies under the ground: 1 hidden, 0 fully risen. */
	float GetSunkShare(float AgeSeconds);
	bool GetIsWithered(float AgeSeconds);
	/** @return Whether a place counts as standing on the patch with this centre. */
	bool GetIsInPatch(const FVector& Centre, const FVector& Place);
	/** @return How many of the oldest patches must go to keep to the limit. */
	int32 GetNumToDrop(int32 NumPoints);
	float GetLifeSeconds();
	float GetSinkSeconds();
	float GetPatchRadiusCm();
}
