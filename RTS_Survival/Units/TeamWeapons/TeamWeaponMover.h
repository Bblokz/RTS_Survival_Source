// Copyright (C) 2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Navigation/PathFollowingComponent.h"
#include "TeamWeaponMover.generated.h"

class ASquadUnit;
class ATeamWeapon;
class ATeamWeaponController;
struct FNavigationPath;
enum class ETeamWeaponMovementType : uint8;

DECLARE_MULTICAST_DELEGATE(FOnPushedMoveArrived);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPushedMoveFailed, const FString& /*FailureReason*/);

USTRUCT()
struct FTeamWeaponCrewMemberOffset
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ASquadUnit> M_CrewMember;

	UPROPERTY()
	FVector M_OffsetFromCenter = FVector::ZeroVector;
};

/**
 * @brief Handles both legacy crew-follow and pushed path-follow movement for team weapons.
 *
 * Uses controller-generated nav paths and keeps movement-state notifications consistent for animation.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UTeamWeaponMover : public UPathFollowingComponent
{
	GENERATED_BODY()

public:
	UTeamWeaponMover();

	void InitMover(ATeamWeapon* InTeamWeapon, ATeamWeaponController* InController);
	void SetCrewMembersToFollow(const TArray<FTeamWeaponCrewMemberOffset>& CrewMembers);

	void StartLegacyFollowCrew();
	void StopLegacyFollowCrew();
	void MoveWeaponToLocation(const FVector& Destination);
	void NotifyCrewReady(const bool bIsReady);

	void StartPushedFollowPath(const FNavPathSharedPtr& InPath);
	void AbortPushedFollowPath(const FString& Reason);
	bool GetIsPushedFollowingPath() const;
	// Fraction of the push speed the gun may use; the crew formation lowers it while operators catch up.
	void SetPushedSpeedScale(const float SpeedScale);
	// Path progress, speed scale and tick state; used by the team weapon map test to explain a stalled push.
	FString GetPushedMoveDebugDescription() const;

	FOnPushedMoveArrived OnPushedMoveArrived;
	FOnPushedMoveFailed OnPushedMoveFailed;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	void UpdateLegacyMovement();
	void UpdatePushedMovement(const float DeltaSeconds);
	/** @brief Finds the place on the path again after the navigation renewed it, so the gun does not stop halfway. */
	void FollowRenewedPath();
	void FinalizePushedArrived();
	void StopPushedMovement();
	bool GetIsCrewDataValid() const;
	bool TryGetCrewCenterLocation(FVector& OutCenter) const;
	bool HaveCrewReachedDestination() const;
	void UpdateOwnerLocationFromCrew();
	void UpdateMovementAnimationState(const float DeltaSeconds);
	bool TryAdvancePathIndexIfReachedTarget(const FVector& WeaponLocation, const float AcceptanceRadiusCm);
	// 1 when the gun faces where it is pushed; drops to 0 so a large turn is made on the spot instead of sliding.
	float GetTurnAlignmentSpeedScale(const FVector& MovementDirection) const;
	void ApplyYawStepTowards(const FVector& MovementDirection, const float DeltaSeconds) const;
	bool TryMoveWeaponWithSweep(const FVector& ProposedLocation, FVector& OutAppliedLocation) const;
	void SyncControllerTransformToWeapon() const;
	bool GetUsesLegacyCrewMode() const;
	bool GetIsValidTeamWeapon() const;
	bool GetIsValidTeamWeaponController() const;
	bool GetIsValidPushedPath() const;
	void UpdateTickEnabledState();

	UPROPERTY()
	TArray<FTeamWeaponCrewMemberOffset> M_CrewMembers;

	UPROPERTY()
	FVector M_MoveDestination = FVector::ZeroVector;

	UPROPERTY()
	bool bM_IsCrewReady = false;

	UPROPERTY()
	bool bM_HasMoveRequest = false;

	UPROPERTY()
	TWeakObjectPtr<ATeamWeapon> M_TeamWeapon;

	UPROPERTY()
	TWeakObjectPtr<ATeamWeaponController> M_TeamWeaponController;

	FNavPathSharedPtr M_PushedPath;

	UPROPERTY()
	int32 M_CurrentPathPointIndex = 0;

	// The navigation renews a path by itself when the ground around it changes; the points are other ones then.
	double M_PushedPathTimeStamp = 0.0;

	UPROPERTY()
	FVector M_LastWeaponLocation = FVector::ZeroVector;

	UPROPERTY()
	bool bM_IsLegacyFollowActive = false;

	UPROPERTY()
	bool bM_IsPushedActive = false;

	UPROPERTY()
	float M_PushedSpeedScale = 1.f;
};
