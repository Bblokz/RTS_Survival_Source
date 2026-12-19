// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "BellTower.generated.h"

class UAudioComponent;
class UNiagaraSystem;
class UPrimitiveComponent;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class USoundWave;

/** When the tower rings and how the bell swing lines up with the bell recording. */
USTRUCT(BlueprintType)
struct FBellTowerRingSettings
{
	GENERATED_BODY()

	// The peal; one-shot. Its strikes must sit on a grid of SwingPeriodSeconds / 4 starting near zero.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring")
	TObjectPtr<USoundBase> Sound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring")
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring")
	TObjectPtr<USoundConcurrency> Concurrency;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="0"))
	float Volume = 1.f;

	// Where the sound plays from, relative to the actor (the belfry).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring")
	FVector SoundOffset = FVector(0.f, 0.f, 2800.f);

	// Seconds after the start of play before the first peal, picked between these two.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="0"))
	float FirstRingDelayMin = 45.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="0"))
	float FirstRingDelayMax = 90.f;

	// Seconds from the start of one peal to the start of the next, picked between these two.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="30"))
	float RingIntervalMin = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="30"))
	float RingIntervalMax = 300.f;

	// One full swing of a bell (there and back); a bell strikes at both ends, so twice per period.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="0.5"))
	float SwingPeriodSeconds = 3.35f;

	// Silent swing-up before the sound starts: the bells must already be swinging hard at the first strike.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="0"))
	float PreRollSeconds = 3.35f;

	// Sound time of the last full strike; after it the swing dies away over RingOutSeconds.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="0"))
	float LastStrikeSeconds = 21.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="0.1"))
	float RingOutSeconds = 5.f;

	// Crow roosts (ACrowRoost) within this 2D distance take off when the peal starts.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="0"))
	float CrowScatterRadius = 6000.f;

	// Optional dust shaken loose below a bell when it strikes.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring")
	TObjectPtr<UNiagaraSystem> StrikeDust;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring", meta=(ClampMin="0", ClampMax="1"))
	float StrikeDustChance = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ring")
	FVector StrikeDustOffset = FVector(0.f, 0.f, -180.f);
};

/** One swinging bell: a static mesh component of the Blueprint whose pivot is the axle; it swings about its local X. */
USTRUCT(BlueprintType)
struct FBellTowerBell
{
	GENERATED_BODY()

	// Variable name of the component in the Blueprint.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Bell")
	FName ComponentName;

	// Swing to each side at full peal; 0 = the bell hangs still.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Bell", meta=(ClampMin="0", ClampMax="120"))
	float SwingAmplitudeDegrees = 60.f;

	// Sound time of this bell's first strike; it then strikes every SwingPeriodSeconds / 2.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Bell")
	float FirstStrikeSeconds = 0.f;
};

/** A clock hand that jumps forward once per peal: the stuck clock creeping on. Turns about its local Y. */
USTRUCT(BlueprintType)
struct FBellTowerClockHand
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Clock")
	FName ComponentName;

	// Positive turns the hand clockwise as seen from outside: the hand points along local +Z on a dial facing local +Y.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Clock")
	float DegreesPerRing = 6.f;
};

/** Pieces that break off when health first drops to HealthShare of the maximum. */
USTRUCT(BlueprintType)
struct FBellTowerDamageStage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Damage", meta=(ClampMin="0", ClampMax="1"))
	float HealthShare = 0.75f;

	// Every primitive component of the Blueprint with this component tag falls.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Damage")
	FName ComponentTag;
};

/** How a broken-off piece falls and what it leaves. */
USTRUCT(BlueprintType)
struct FBellTowerDropSettings
{
	GENERATED_BODY()

	// Push away from the tower's axis at release (cm/s).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drop", meta=(ClampMin="0"))
	float OutwardSpeed = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drop", meta=(ClampMin="0"))
	float UpSpeed = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drop", meta=(ClampMin="0"))
	float SpinDegreesPerSecond = 70.f;

	// After this the piece is frozen where it lies and stops colliding.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drop", meta=(ClampMin="0.5"))
	float SettleSeconds = 7.f;

	// A piece that ends further than this from the actor (rolled away, fell through) is hidden.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drop", meta=(ClampMin="100"))
	float MaxDriftCm = 3500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drop")
	TObjectPtr<UNiagaraSystem> BreakEffect;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drop")
	TObjectPtr<USoundBase> BreakSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Drop")
	TObjectPtr<USoundAttenuation> BreakSoundAttenuation;
};

/** Ring state of one peal; reset when a peal starts. */
USTRUCT()
struct FBellTowerPealState
{
	GENERATED_BODY()

	bool bIsRinging = false;
	bool bSoundStarted = false;

	// Seconds of sound time; negative during the pre-roll.
	float RingTime = 0.f;

	// Last strike counted per bell, so each strike fires its dust once.
	TArray<int32> LastStrikeIndexPerBell;
};

/**
 * A landmark bell tower that is shot to pieces but never destroyed: place the Blueprint child in a map.
 * Shells cut holes through the hole component(s); health stops at a floor, and tagged pieces break off at the
 * damage stages. Every few minutes the bells swing and the peal plays, lined up with the strikes of the recording.
 * @note Set Bells, ClockHands and DamageStages to the Blueprint's component names / tags.
 */
UCLASS()
class ABellTower : public ADestructableEnvActor
{
	GENERATED_BODY()
	friend struct FRTSFacetReadback;

public:
	ABellTower(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

	// Starts a peal now (tests, missions); ignored while one is ringing.
	UFUNCTION(BlueprintCallable, Category="BellTower")
	void RingNow();

	UFUNCTION(BlueprintPure, Category="BellTower")
	bool GetIsRinging() const { return M_PealState.bIsRinging; }

	UFUNCTION(BlueprintPure, Category="BellTower")
	int32 GetDamageStagesReached() const { return M_DamageStagesReached; }

	UFUNCTION(BlueprintPure, Category="BellTower")
	float GetMaxHealth() const { return MaxHealth; }

	// Swing angle of a bell (degrees) at a sound time; exposed for tests that check the strikes line up.
	float GetBellAngleAtRingTime(int32 BellIndex, float RingTime) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Applies the damage down to the floor, cuts holes and breaks off the pieces of every stage passed; never dies.
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	// The tower cannot die; a death from any other path (crush, scripted kill) is refused.
	virtual void OnUnitDies(const ERTSDeathType DeathType) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BellTower|Health", meta=(ClampMin="1"))
	float MaxHealth = 16000.f;

	// Health never drops below this share of MaxHealth.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BellTower|Health", meta=(ClampMin="0.01", ClampMax="1"))
	float HealthFloorShare = 0.25f;

	// Ordered from the highest share down.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BellTower|Health")
	TArray<FBellTowerDamageStage> DamageStages;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BellTower|Health")
	FBellTowerDropSettings DropSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BellTower|Bells")
	FBellTowerRingSettings RingSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BellTower|Bells")
	TArray<FBellTowerBell> Bells;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BellTower|Bells")
	TArray<FBellTowerClockHand> ClockHands;

public:
	/** @brief Recover missing events without replaying debris or sound for old damage.
	 * @param Bytes Facet payload after the version.
	 * @param bDelta True for a Break, false for a complete replacement.
	 * @param bEffects Allow the live break presentation.
	 */
	void NetCopy_ApplyBreak(TConstArrayView<uint8> Bytes, bool bDelta, bool bEffects);
private:
	uint16 M_NetBreakVersion = 0;
	uint32 M_NetRing = 0;
private:
	void BeginPlay_FindBells();
	void BeginPlay_FindClockHands();
	void BeginPlay_SetHoleComponentsMaxHealth();
	void BeginPlay_ScheduleFirstRing();

	void ScheduleNextRing(float DelayMin, float DelayMax);
	void OnRingTimer();
	void StartPeal();
	void StartPealSound();
	void FinishPeal();

	void UpdateBells();
	void UpdateBellStrikes(int32 BellIndex);
	void SpawnStrikeDust(const USceneComponent* BellComponent) const;
	void AdvanceClockHands() const;
	void ScatterNearbyCrows() const;

	/**
	 * @brief Swing envelope: grows during the pre-roll, full through the last strike, then dies away.
	 * @param RingTime Sound time in seconds (negative during the pre-roll).
	 * @return 0..1 multiplier on every bell's swing amplitude.
	 */
	float GetSwingEnvelope(float RingTime) const;

	void OnPealPlaybackPercent(const UAudioComponent* AudioComponent, const USoundWave* PlayingWave, float Percent);

	void DropPassedDamageStages();
	void DropStagePieces(const FBellTowerDamageStage& Stage, bool bEffects = true);
	void DropPiece(UPrimitiveComponent* Piece);
	void SettlePiece(TWeakObjectPtr<UPrimitiveComponent> WeakPiece) const;
	void PlayBreakEffects(const FVector& WorldLocation) const;

	float GetHealthFloor() const { return MaxHealth * HealthFloorShare; }

	// Indices match Bells; null where the Blueprint has no component of that name.
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> M_BellComponents;

	// Rest pose of each bell, so the swing is applied about its own axle whatever yaw the Blueprint gave it.
	TArray<FQuat> M_BellRestRotations;

	// Indices match ClockHands.
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> M_ClockHandComponents;

	FBellTowerPealState M_PealState;

	// Made on the first peal and reused; its playback percent corrects the ring clock so the swing stays on the
	// strikes (the percent only reports when bound before Play, hence an own component, not SpawnSoundAtLocation).
	UPROPERTY()
	TObjectPtr<UAudioComponent> M_PealAudio;

	UAudioComponent* GetOrCreatePealAudio();

	int32 M_DamageStagesReached = 0;

	FTimerHandle M_RingTimerHandle;
};
