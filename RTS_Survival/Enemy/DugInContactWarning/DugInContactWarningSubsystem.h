// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/StreamableManager.h"
#include "Subsystems/WorldSubsystem.h"

#include "DugInContactWarningSubsystem.generated.h"

class AController;
class ATankMaster;
class USoundBase;
struct FDugInContactWarningLine;

/** What the last contact report did (read by the map test). */
enum class EDugInContactWarningResult : uint8
{
	NotReported,
	Played,
	AlreadyPlayed,
	NotHumanContact,
	NoPortrait
};

/**
 * @brief Plays the enemy crew's radio line and then the advisor's "flank them" line the first time the human fights an
 * enemy dug-in tank destroyer (subtypes in UDugInContactWarningSettings). Event driven, nothing polls: a watched tank
 * registers when its dig-in wall completes and then reports each shot it fires and each hit it takes; after the lines
 * played once every tank is released and the hooks cost one bool check per shot.
 */
UCLASS()
class UDugInContactWarningSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDugInContactWarningSubsystem* Get(const UObject* WorldContextObject);

	/** Called when a tank finished digging in; watches it when it is an enemy of a watched subtype. */
	void OnTankDugIn(ATankMaster* Tank);

	/** Called when a tank breaks cover or dies; it stops reporting contact. */
	void OnTankLeftDugIn(ATankMaster* Tank);

	/**
	 * @brief A watched tank fired; contact when the target belongs to the human.
	 * @param Tank The watched dug-in tank.
	 * @param TargetActor What its weapon aimed at; may be null.
	 */
	void OnWatchedTankFired(ATankMaster* Tank, const AActor* TargetActor);

	/**
	 * @brief A watched tank took damage; contact when the human dealt it.
	 * @param Tank The watched dug-in tank.
	 * @param DamageCauser Projectile or weapon actor that hit; may be null.
	 * @param EventInstigator Controller behind the damage; may be null.
	 */
	void OnWatchedTankDamaged(ATankMaster* Tank, const AActor* DamageCauser, const AController* EventInstigator);

	bool GetHasPlayedWarning() const { return bM_HasPlayedWarning; }
	int32 GetNumWatchedTanks() const { return M_WatchedTanks.Num(); }
	EDugInContactWarningResult GetLastResult() const { return M_LastResult; }

private:
	// Tanks that currently report contact (their bM_ReportsDugInContact is set); emptied once the warning played.
	TArray<TWeakObjectPtr<ATankMaster>> M_WatchedTanks;

	bool bM_HasPlayedWarning = false;

	EDugInContactWarningResult M_LastResult = EDugInContactWarningResult::NotReported;

	// Loads the voice lines in the background once the first tank is watched, so contact never waits on a disk load.
	TSharedPtr<FStreamableHandle> M_VoiceLinePreloadHandle;

	bool GetIsWatchedEnemyTank(const ATankMaster* Tank) const;
	void PreloadVoiceLines();
	static int32 GetDamagingPlayer(const AActor* DamageCauser, const AController* EventInstigator);
	void OnHumanContact();
	void ReleaseAllWatchedTanks();
	int32 ChooseAndQueueLine(const FDugInContactWarningLine& Line) const;
	bool QueueLine(const FDugInContactWarningLine& Line, int32 Index) const;

public:
	static void PlayAmbushWarning(const struct FRTSNetCuePlayArgs& Args);
};
