// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PDHeartBeat.h"
#include "PDHeartBeatComponent.generated.h"

class UHealthComponent;
class UPrimitiveComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

/** The main chambers have just squeezed: the moment for everything that hangs on the beat. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPDHeartBeat, bool, bIsHardBeat);
DECLARE_MULTICAST_DELEGATE(FOnPDHeartSunk);

/** Slots of custom primitive data that MF_PD_HeartBeat reads. 0-19 belong to team colours, holes and masks. */
namespace PDHeartPrimitiveData
{
	inline constexpr int32 Pose = 20;
	// The pose of the last frame, for the motion vectors.
	inline constexpr int32 LastPose = 24;
}

/**
 * @brief Runs the beat of a heart on this PC: tells every mesh of it the same moment and plays the sound with it.
 * It only reads the health of its owner, so a co-op guest needs no message for it.
 */
UCLASS(ClassGroup = (PurpleDeath), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDHeartBeatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPDHeartBeatComponent();

	/** @brief Every mesh that carries beat data; all of them are told the same phase. */
	void SetMeshes(const TArray<UPrimitiveComponent*>& Meshes);

	/** @brief Fixes the rate, whatever happens to the heart. 0 or less = rest, attack and health decide again. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Heart")
	void SetBeatRate(float BeatsPerMinute);

	UFUNCTION(BlueprintPure, Category = "PurpleDeath|Heart")
	float GetBeatRate() const { return M_Beat.GetRate(); }

	/** @brief One extra hard beat, as when a creature hatches. The running beat is hurried to its end first. */
	UFUNCTION(BlueprintCallable, Category = "PurpleDeath|Heart")
	void PlayHardBeat();

	/** @brief The last squeeze, then the heart sinks to its husk. OnSunk tells when it lies. */
	void StartDeath();

	const FPDHeartBeat& GetBeat() const { return M_Beat; }
	bool GetIsUnderAttack() const { return M_SecondsSinceHurt < Settings.AttackedSeconds; }

	UPROPERTY(BlueprintAssignable, Category = "PurpleDeath|Heart")
	FOnPDHeartBeat OnHeartBeat;

	FOnPDHeartSunk OnSunk;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heart")
	FPDHeartBeatSettings Settings;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> ForeSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> MainSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> OpenSound;

	// Takes the place of MainSound at the last squeeze.
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> LastSqueezeSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundBase> SinkSound;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundAttenuation> Attenuation;

	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<USoundConcurrency> Concurrency;

	UPROPERTY(EditDefaultsOnly, Category = "Sound", meta = (ClampMin = "0", ClampMax = "4"))
	float Volume = 1.f;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	FPDHeartBeat M_Beat;

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_Meshes;

	UPROPERTY()
	TWeakObjectPtr<UHealthComponent> M_Health;

	float M_LastHealth = 0.f;
	float M_SecondsSinceHurt = TNumericLimits<float>::Max();
	bool bM_HasToldSunk = false;

	bool GetIsValidHealth() const;
	float UpdateHealth(float DeltaTime);
	void ShowPose(const FVector4& LastPose) const;
	void PlayCues(EPDHeartCue Cues) const;
	void PlaySound(USoundBase* Sound) const;
};
