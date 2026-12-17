// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HostVisibilityGridValidateSubsystem.generated.h"

class AActor;
class AFowManager;
class UFowComp;
class URTSHostVisibilitySubsystem;
struct FRTSVisionSource;

enum class EHostVisibilityValidateStage : uint8
{
	WaitingForStart,
	// The two tanks join the fog after their start delay; the grid then needs a rebuild to hold them.
	WaitingForSources,
	// The player tank was moved; the grid follows within two rebuilds.
	WaitingForMove,
	// The player tank was destroyed; its vision leaves the grid within two rebuilds.
	WaitingForDestroy,
	ExitPending,
	Finished
};

/**
 * @brief Headless check of the host's CPU visibility grid (URTSHostVisibilitySubsystem): launch RTS_ToCopySmall with
 * -HostVisibilityGridValidate (-game; no renderer needed). It spawns a tank of player 1 and one of player 2 far
 * apart and checks the grid against their vision circles: seen at half the radius, not seen at one and a half
 * times the radius, nothing far from every source, and that the vision follows a moved tank and leaves with a
 * destroyed one. Logs RTS_HOST_VIS_TEST CHECK PASS/FAIL lines, SETUP FAIL lines when the map or the fog manager
 * keeps a check from being made, and one RESULT line, then quits.
 */
UCLASS()
class UHostVisibilityGridValidateSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	// ---- Bookkeeping ----
	void Check(const bool bCondition, const FString& Description, const FString& Details = FString());
	/** @brief Logs SETUP FAIL: a check could not be made at all. Counts as a failed check. */
	void FailSetup(const FString& Reason, const FString& Details = FString());
	void LogNote(const FString& Text) const;
	void EnterStage(const EHostVisibilityValidateStage NewStage);
	void Finish();
	void TickExitPending();
	double GetStageRealSeconds() const;
	/** @return Whether the local controller exists; starts and unpauses the game as the player's start button does. */
	bool KeepGameRunning() const;

	// ---- Stages ----
	void TickWaitingForStart();
	/** @return False when a tank could not be spawned; the reason is logged as a setup failure. */
	bool SpawnTanks(const AFowManager& FowManager);
	AActor* SpawnTank(const TCHAR* ClassPath, const FVector& GroundSpot, const uint8 OwningPlayer) const;
	void TickWaitingForSources();
	void RunStillChecksAndMovePlayerTank();
	void TickWaitingForMove();
	void TickWaitingForDestroy();

	// ---- Checks ----
	/**
	 * @brief Checks the grid around one standing tank: seen by its owner at half the vision radius, not at one and
	 * a half times the radius.
	 * @param Tank The tank; its fog component gives radius and owner.
	 * @param ExpectedOwner Player the tank was spawned for.
	 * @param Name Prefix of the check names.
	 */
	void CheckTankCircle(const AActor* Tank, const int32 ExpectedOwner, const TCHAR* Name);
	void CheckFarPoint();
	/** @return False when no free ground far enough from the tank was found; logged as a setup failure. */
	bool MovePlayerTank();

	// ---- World readers ----
	AFowManager* GetFowManager() const;
	const URTSHostVisibilitySubsystem* GetGrid() const;
	UFowComp* GetParticipatingFowComp(const AActor* Tank) const;
	void ReadVisionSources(TArray<FRTSVisionSource>& OutSources) const;
	/**
	 * @param Location Spot to test.
	 * @param PlayerBits Only sources of these players count.
	 * @param IgnoredSourceLocation A source standing here is left out: the tank under test itself.
	 * @return Whether a source other than the ignored one sees the spot, or nearly does (within the grid's error).
	 */
	bool GetIsNearOtherSource(const TArray<FRTSVisionSource>& Sources, const FVector2D& Location,
	                          const uint8 PlayerBits, const FVector2D& IgnoredSourceLocation) const;
	bool GetIsOnMap(const FVector2D& Location) const;
	/** @brief Adds ground spots spread over the map, in a fixed order. */
	void CollectGroundSpots(const AFowManager& FowManager, TArray<FVector>& OutSpots) const;

	EHostVisibilityValidateStage M_Stage = EHostVisibilityValidateStage::WaitingForStart;
	double M_StageStartRealSeconds = 0.0;
	int32 M_PassedChecks = 0;
	int32 M_FailedChecks = 0;
	int32 M_ExitFramesLeft = 0;

	TWeakObjectPtr<AActor> M_PlayerTank;
	TWeakObjectPtr<AActor> M_EnemyTank;
	// Rebuild count of the grid when the tanks joined the fog, moved or were destroyed.
	int32 M_RebuildCountAtChange = INDEX_NONE;
	float M_PlayerVisionRadius = 0.f;
	// Where the player tank stood before the move, and where it was destroyed.
	FVector2D M_PlayerTankOldLocation = FVector2D::ZeroVector;
	FVector2D M_PlayerTankLastLocation = FVector2D::ZeroVector;
};
