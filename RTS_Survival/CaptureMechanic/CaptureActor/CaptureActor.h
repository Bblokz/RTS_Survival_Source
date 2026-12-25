// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/CaptureMechanic/CaptureInterface/CaptureInterface.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/GameUI/Healthbar/HealthBarSettings/HealthBarVisibilitySettings.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "CaptureActor.generated.h"

class UBehaviour;

class UMeshComponent;
class UHealthComponent;

USTRUCT(BlueprintType)
struct FCaptureActorHealthBarOverrideSettings
{
	GENERATED_BODY()

	FCaptureActorHealthBarOverrideSettings()
	{
		CapturableHealthBarCustomization.bUseGreenRedGradient = false;
		CapturableHealthBarCustomization.bUseEnemyColorIfEnemy = false;
		CapturableHealthBarCustomization.OverWriteGradientColor = FLinearColor::White;
		CapturableHealthBarCustomization.BackgroundColor = FLinearColor::Black;
	}

	// When true, this actor applies the capturable health bar colors so capture targets are easier to identify.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Capture|HealthBar")
	bool bOverrideHealthBarCustomizationWhenCapturable = true;

	// Applied when bOverrideHealthBarCustomizationWhenCapturable is enabled.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Capture|HealthBar")
	FHealthBarCustomization CapturableHealthBarCustomization;
};

USTRUCT(Blueprintable)
struct FCaptureSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	int32 AmountCaptureUnitsNeeded = 2;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float CaptureDuration = 5.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	float CaptureProgressBarScale = 1.f;
};


/**
 * @brief Use to place capture points that show capture progress and respond to capture completion.
 */
UCLASS()
class ACaptureActor : public ADestructableEnvActor, public ICaptureInterface, public IHealthBarOwner
{
	GENERATED_BODY()

public:
	ACaptureActor(const FObjectInitializer& ObjectInitializer);

	// ICaptureInterface
	virtual int32 GetCaptureUnitAmountNeeded() const override;
	virtual void OnCaptureByPlayer(const int32 Player) override;
	virtual FVector GetCaptureLocationClosestTo(const FVector& FromLocation) override;
	// ~ICaptureInterface

	/**
	 * @brief Tells what the progress bar shows; custom maps watch their capture points with it.
	 * @param OutSecondsLeft Until the capture is complete; only changed while somebody captures.
	 * @return The player who is capturing this now, or INDEX_NONE.
	 */
	int32 GetCapturingPlayer(float& OutSecondsLeft) const;

	/** @return Whether a capture was ever completed; not when the last squad walked away or fell just before. Only known on the host. */
	bool GetWasCaptured() const { return bM_WasCaptured; }

	// IHealthBarOwner
	// Capture actors may carry an optional HealthComponent (capturable vehicles); it requires its owner to be a health bar owner.
	virtual void OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing) override;
	// ~IHealthBarOwner

	/** Text that can be shown while this actor is being captured. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Capture")
	FText CaptureProgressText;

	/**
	 * Behaviours added to every actor with a behaviour component that BP_OnCapturedByPlayer spawns (the working pit or
	 * bunker), e.g. a double range for one placed bunker on one map. Per placed actor; empty = nothing added.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Capture")
	TArray<TSubclassOf<UBehaviour>> BehavioursForSpawnedOnCapture;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * @brief Ensures capture locations stay aligned to the actor even after it moves.
	 * @param MeshComp The mesh to scan for sockets used as capture locations.
	 * @param SocketNameContaining Filter used to include sockets with a shared name fragment.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="BeginPlay")
	void SetupCaptureLocations(UMeshComponent* MeshComp, const FName SocketNameContaining);

	/** Called internally when capture progress has completed for the current capturing player. */
	UFUNCTION()
	void OnCaptureProgressComplete();
	void StartCaptureProgressBarForCaptureActor(ACaptureActor& CaptureActor) const;

	/** Settings controlling how many units are needed and how long the capture takes. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Capture")
	FCaptureSettings CaptureSettings;

	/** Optional overwrite for health bar colors so capturable actors stand out. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Capture|HealthBar")
	FCaptureActorHealthBarOverrideSettings CaptureHealthBarOverrideSettings;

	/** Blueprint hook fired when the optional HealthComponent reports a new health level. */
	UFUNCTION(BlueprintImplementableEvent, Category="Capture|Health")
	void BP_OnCaptureActorHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing);

	/** Blueprint hook fired when a capture has completely finished. */
	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnCapturedByPlayer(const int32 Player);

private:
	int32 M_NetBarId = INDEX_NONE;

	friend struct FRTSWorldTimers;

	/** Runs BP_OnCapturedByPlayer and gives what it spawned BehavioursForSpawnedOnCapture. */
	void CapturedByPlayer_SpawnAndApplyBehaviours(const int32 Player);
	void BeginPlay_ResolveHealthComponent();
	void BeginPlay_ApplyCapturableHealthBarCustomization();
	[[nodiscard]] bool GetIsValidHealthComponent() const;

	UPROPERTY(Transient)
	TObjectPtr<UHealthComponent> M_HealthComponent = nullptr;

	/** Cached socket locations relative to the actor location. */
	UPROPERTY()
	TArray<FVector> M_CaptureLocationsRelativeToWorldLocation;

	/** Player index currently capturing this actor, or INDEX_NONE when idle. */
	int32 M_CurrentCapturingPlayer;

	bool bM_WasCaptured = false;

	/** Timer handle used for capture progress. */
	FTimerHandle M_CaptureTimerHandle;
};
