// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TimerHandle.h"
#include "PDEggClock.h"
#include "PDEggComponent.generated.h"

class UPDEggComponent;

UENUM(BlueprintType)
enum class EPDEggState : uint8
{
	// The bare cup.
	Empty,
	// Small and dark, swelling; also while its growth is paused.
	Growing,
	// Pale, something stirs inside.
	Ripe,
	// Jabs from inside, then the skin tears.
	Hatching,
	// Shot: it sags into the cup.
	Dying
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPDEggOpened, UPDEggComponent*, Egg);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnPDEggStateChanged, UPDEggComponent*, Egg, EPDEggState, NewState);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPDEggOpenedNative, UPDEggComponent*);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPDEggStateChangedNative, UPDEggComponent*, EPDEggState);

/** Slots of custom primitive data that M_PD_Egg reads. 0-19 are team colours and holes, 20-27 the beat of the Living Heart. */
namespace PDEggPrimitiveData
{
	inline constexpr int32 Clip = 28;
	inline constexpr int32 Blend = 32;
}

/**
 * @brief One egg of the Purple Death in its cup, for the Heart and the nests: it grows, stirs, hatches or dies.
 * It only shows the egg and tells when it opens; what hatches and what it costs is for the building.
 * It does not tick: the material plays the clips and timers end them.
 */
UCLASS(ClassGroup = (PurpleDeath), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDEggComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	static const TCHAR* const MeshPath;
	// From the start of the hatch until the skin has torn wide enough for the creature.
	static constexpr float OpenSeconds = 1.6f;

	UPDEggComponent();

	/**
	 * @brief Grows a new egg in this cup; it becomes ripe by itself.
	 * @param Seconds The time for a whole egg.
	 * @param Progress How far it has grown already, 0 to 1.
	 */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Egg")
	void StartGrowing(float Seconds, float Progress = 0.f);

	/** @brief Stops growing for a while, as when the building sleeps without living ground. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Egg")
	void PauseGrowing();

	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Egg")
	void ResumeGrowing();

	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Egg")
	void SetRipe();

	/** @return False when the egg is not ripe. OnOpened tells when the creature can come out. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Egg")
	bool Hatch();

	/** @brief The egg is destroyed; nothing comes out, also when it was hatching but had not opened yet. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Egg")
	void Kill();

	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Egg")
	void SetEmpty();

	UFUNCTION(BlueprintPure, Category = "PurpleDeath|Egg")
	EPDEggState GetEggState() const { return M_State; }

	/** @return 0 for an empty cup to 1 for a ripe egg. */
	UFUNCTION(BlueprintPure, Category = "PurpleDeath|Egg")
	float GetGrowth() const;

	UPROPERTY(BlueprintAssignable, Category = "PurpleDeath|Egg")
	FOnPDEggOpened OnOpened;

	UPROPERTY(BlueprintAssignable, Category = "PurpleDeath|Egg")
	FOnPDEggStateChanged OnStateChanged;

	FOnPDEggOpenedNative OnOpenedNative;
	FOnPDEggStateChangedNative OnStateChangedNative;

protected:
	virtual void OnRegister() override;

private:
	EPDEggState M_State = EPDEggState::Ripe;
	FPDEggClock M_Clock;
	FTimerHandle M_EndTimer;
	FTimerHandle M_OpenTimer;

	float M_GrowSeconds = 0.f;
	// The growth at M_GrowStartTime.
	float M_GrowthAtStart = 0.f;
	float M_GrowStartTime = 0.f;
	bool bM_IsPaused = false;

	float GetNow() const;
	void EnterState(EPDEggState NewState);
	void PlayClip(const FPDEggClip& Clip, float Speed = 1.f, float StartSeconds = 0.f);
	void SendClock();
	void StopTimers();
	void SetEndTimer(void (UPDEggComponent::*WhenDone)(), float Seconds);
	void TellOpened();
};
