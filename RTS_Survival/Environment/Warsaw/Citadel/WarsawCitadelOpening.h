// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"

#include "WarsawCitadelOpening.generated.h"

class UBoxComponent;
class UDecalComponent;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnWarsawCitadelOpeningOpened);

// State numbers of the build contract (Docs/Campaign/WarsawBuild.md, section 5).
UENUM(BlueprintType)
enum class EWarsawCitadelOpeningState : uint8
{
	Closed = 0,
	Open = 1
};

// One dust or debris burst while the opening breaks.
USTRUCT(BlueprintType)
struct FWarsawCitadelBurst
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<UNiagaraSystem> Effect;

	// Actor space.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	FVector Offset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel", meta=(ClampMin="0.01"))
	float Scale = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel", meta=(ClampMin="0.0"))
	float DelaySeconds = 0.f;
};

USTRUCT(BlueprintType)
struct FWarsawCitadelOpeningSound
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<USoundBase> BreakSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<USoundAttenuation> BreakAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<USoundConcurrency> BreakConcurrency;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<USoundBase> DoorSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<USoundAttenuation> DoorAttenuation;
};

/**
 * @brief The two ways through the Citadel's outer wall on Ger_Warschau: the main gate (damage opens it) and the dug way
 * in (only the mission opens it). Closed blocks every unit class; the mission calls SetWarsawState through the tag.
 * @note Meshes, frame NavBlock boxes, hole components and effects are set in the Blueprint; no graph is needed.
 */
UCLASS()
class AWarsawCitadelOpening : public ADestructableEnvActor, public IWarsawStateful
{
	GENERATED_BODY()

public:
	AWarsawCitadelOpening(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;

	virtual void SetWarsawState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetWarsawState_Implementation() const override;

	/**
	 * @brief Lets Harvest's own trucks through the shut gate; the way is walkable for everyone until it shuts again.
	 * Does nothing once the gate is broken, or on an opening without door leaves.
	 * @param bOpen True swings the leaves inwards, false shuts them. The caller checks that nobody stands in the gate.
	 * @param bInstant Skip-forward: no movement and no sound.
	 */
	UFUNCTION(BlueprintCallable, Category="Citadel")
	void SetDoorsOpen(bool bOpen, bool bInstant);

	// True when units can drive through: broken, dug open, or the doors stand open.
	UFUNCTION(BlueprintPure, Category="Citadel")
	bool GetIsPassable() const;

	// Fires once when the way becomes passable by breaking or digging, also for the instant form.
	UPROPERTY(BlueprintAssignable, Category="Citadel")
	FOnWarsawCitadelOpeningOpened OnOpeningOpened;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnitDies(const ERTSDeathType DeathType) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<USceneComponent> OpeningRoot;

	// What stands in both states. The name is the default wall mesh of the hole component.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<UStaticMeshComponent> StaticMesh;

	// Only while closed: the masonry that caves in.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<UStaticMeshComponent> ClosedMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<UStaticMeshComponent> LeafLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<UStaticMeshComponent> LeafRight;

	// Only while open: wreckage and spoil beside the way.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<UStaticMeshComponent> OpenMesh;

	// Only while open: soot and brick dust on the ground, projected down. Material, size and place are set in the Blueprint.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<UDecalComponent> BlastMark;

	// The way itself. The walls beside it have their own boxes, which never open.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<UBoxComponent> WayBlock;

	// True on the main gate: at zero health it breaks. False: health only counts shell holes.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	bool bDamageOpens = true;

	// Turn of the left leaf about its hinge when fully open; the right leaf turns the other way.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	float LeafSwingDegrees = 88.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel", meta=(ClampMin="0.1"))
	float DoorMoveSeconds = 4.f;

	// The first bursts get this long to cover the opening before the shut look goes; 0 swaps at once.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel", meta=(ClampMin="0.0"))
	float SwapDelaySeconds = 0.35f;

	// Strength of the camera shake while it breaks, on top of the heavy wreck shake; 0 = none.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel", meta=(ClampMin="0.0"))
	float BreakShakeStrength = 1.f;

	// Closed masonry goes down this far while it caves in; 0 hides it at once.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel", meta=(ClampMin="0.0"))
	float CollapseDepth = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel", meta=(ClampMin="0.1"))
	float CollapseSeconds = 2.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	TArray<FWarsawCitadelBurst> Bursts;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Citadel")
	FWarsawCitadelOpeningSound Sounds;

	// Shown in the editor and used when the map starts.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Citadel")
	EWarsawCitadelOpeningState StartState = EWarsawCitadelOpeningState::Closed;

private:
	UStaticMeshComponent* CreateOpeningMesh(const FName& MeshName);
	void CreateBlastMark();
	void CreateWayBlock();
	void BeginPlay_SetupCollision() const;

	void Open(const bool bInstant);
	void Close();
	/** @brief Call once the state is Open: kills an opening that has health to break, changes no look. */
	void EndLifeOfOpenedGate();
	/** @brief The blast: effects, sound and shake now, the change of look SwapDelaySeconds later inside the dust. */
	void StartCollapse();
	void BreakUp();
	void ThrowPieces() const;
	void RequestBreakShake() const;
	void FinishCollapse();
	void ApplyLook() const;
	void ApplyLeafPositions() const;
	void ApplyCollapseDepth(const float SunkShare) const;
	// The only place that switches navigation, so look and way cannot disagree.
	void ApplyNavigation() const;
	void SetMeshInUse(UStaticMeshComponent* const Mesh, const bool bInUse) const;

	void TickDoors(const float DeltaSeconds);
	void TickCollapse(const float DeltaSeconds);
	bool GetAreDoorsMoving() const;

	void PlayBursts();
	void PlayOpeningSound(USoundBase* const Sound, USoundAttenuation* const Attenuation,
	                      USoundConcurrency* const Concurrency) const;

	EWarsawCitadelOpeningState M_State = EWarsawCitadelOpeningState::Closed;
	// A call before BeginPlay wins over StartState.
	bool bM_IsStateRequested = false;
	bool bM_IsCollapsing = false;
	// The blast has gone off, but the shut look still stands until the dust covers it.
	bool bM_IsWaitingForDust = false;
	bool bM_AreDoorsWantedOpen = false;
	float M_CollapseTime = 0.f;
	// 0 = shut, 1 = fully aside.
	float M_DoorShare = 0.f;
	TArray<FTimerHandle> M_BurstTimers;
};
