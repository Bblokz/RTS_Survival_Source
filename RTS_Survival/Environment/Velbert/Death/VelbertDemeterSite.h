// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertDemeterSite.generated.h"

class AWarsawGrainBloom;
class UAudioComponent;
class UNiagaraComponent;
class UPointLightComponent;
class UPurpleDeathGrowthSubsystem;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
class UVelbertDeathSubsystem;
class UVelbertDeathTuning;

/** The numbers are in the build contract and in checkpoints: do not reorder. */
UENUM(BlueprintType)
enum class EVelbertDemeterState : uint8
{
	// The basket is dark, the canister whole.
	Cold = 0,
	// The basket burns: the spotter sees it before anything else.
	Lit = 1,
	// The canister is torn: first the warning, then the growth.
	Alive = 2,
	// Dry husk. Final.
	Dead = 3,
	Count UMETA(Hidden)
};

/**
 * @brief A fire basket of the old decoy with a Demeter canister beside it. The player lights the basket, Shield's salvo
 * tears the canister, and the growth lies there until it starves or is killed. Works once.
 * @note Pivot at the canister, on the ground. Meshes, effect and sounds are set in the Blueprint.
 */
UCLASS()
class RTS_SURVIVAL_API AVelbertDemeterSite : public AActor, public IVelbertStateful
{
	GENERATED_BODY()

public:
	AVelbertDemeterSite();

	/** @return False when the canister is used up or the basket already burns. */
	UFUNCTION(BlueprintCallable, Category = "Velbert|Purple Death")
	bool LightBasket();

	UFUNCTION(BlueprintCallable, Category = "Velbert|Purple Death")
	void PutOutBasket();

	/** @brief Nobody can light it any more. A growth that already lives goes on. */
	UFUNCTION(BlueprintCallable, Category = "Velbert|Purple Death")
	void Lock();

	/** @return Whether a button for this basket makes sense now. */
	UFUNCTION(BlueprintPure, Category = "Velbert|Purple Death")
	bool GetCanLight() const { return M_State == EVelbertDemeterState::Cold && not bM_IsLocked; }

	/** @return How bright the spotter finds this place; 0 when the basket is dark. */
	UFUNCTION(BlueprintPure, Category = "Velbert|Purple Death")
	int32 GetGlow() const;

	UFUNCTION(BlueprintPure, Category = "Velbert|Purple Death")
	EVelbertDemeterState GetState() const { return M_State; }

	/** @return Seconds until the growth starves by itself, 0 when none lives. */
	UFUNCTION(BlueprintPure, Category = "Velbert|Purple Death")
	float GetGrowthSecondsLeft() const;

	/** @return Whether it is out of its warning and hurts now. */
	UFUNCTION(BlueprintPure, Category = "Velbert|Purple Death")
	bool GetIsGrowing() const { return bM_IsGrowing; }

	// 1 to 3, the hill it belongs to.
	UFUNCTION(BlueprintPure, Category = "Velbert|Purple Death")
	int32 GetSiteNumber() const { return SiteNumber; }

	/** @brief Tears the canister open, whoever did it. @return False when it is used up. */
	bool TearOpen();

	/** @brief Ends a warning or a living growth. @param bInstant Shows the husk at once. */
	void End(bool bInstant);

	FName GetGrowthId() const;
	const UVelbertDeathTuning* GetTuning() const { return Tuning; }
	bool GetIsValidTuning() const;
	const AWarsawGrainBloom* GetBloom() const { return M_Bloom; }

	virtual void SetVelbertState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetVelbertState_Implementation() const override { return static_cast<int32>(M_State); }

	/** @brief For tests that spawn a site without a Blueprint. */
	void Setup(const UVelbertDeathTuning* NewTuning, int32 NewNumber);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<USceneComponent> M_Root;

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UStaticMeshComponent> M_Canister;

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UStaticMeshComponent> M_Basket;

	// Burning metal in the pan, shown only while it burns.
	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UStaticMeshComponent> M_Embers;

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UNiagaraComponent> M_Flame;

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UPointLightComponent> M_FlameLight;

	UPROPERTY(VisibleAnywhere, Category = "Purple Death")
	TObjectPtr<UAudioComponent> M_FireSound;

	UPROPERTY(EditAnywhere, Category = "Purple Death")
	TObjectPtr<const UVelbertDeathTuning> Tuning;

	UPROPERTY(EditAnywhere, Category = "Purple Death", meta = (ClampMin = "1", ClampMax = "9"))
	int32 SiteNumber = 1;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMesh> WholeCanister;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMesh> TornCanister;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMesh> StandingBasket;

	// The salvo knocks it over.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMesh> FallenBasket;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USoundBase> IgniteSound;

	// As long as the warning: hissing gas and a knot that swells.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USoundBase> HissSound;

	UPROPERTY()
	TObjectPtr<AWarsawGrainBloom> M_Bloom;

	EVelbertDemeterState M_State = EVelbertDemeterState::Cold;
	bool bM_IsLocked = false;
	bool bM_IsGrowing = false;
	// The growth code opens every id only once.
	int32 M_NumOpened = 0;
	// Burns out, opens or starves, whatever comes next.
	FTimerHandle M_NextTimer;
	FDelegateHandle M_KilledHandle;

	UPurpleDeathGrowthSubsystem* GetGrowth() const;
	UVelbertDeathSubsystem* GetDeath() const;
	AWarsawGrainBloom* GetOrMakeBloom();
	void SetTimer(void (AVelbertDemeterSite::*Next)(), float Seconds);
	void ClearNext();

	void ShowState(bool bInstant);
	static void ShowMesh(UStaticMeshComponent& Component, UStaticMesh* Mesh);
	void ShowFire(bool bBurns, bool bInstant);
	void StartWarning(float Seconds, bool bWithSound);
	void OpenGrowth();
	void Starve();
	void OnGrowthKilled(FName GrowthId, int32 KillerPlayer);
	void BecomeHusk();
	AWarsawGrainBloom* SeatBloom();
	/** @brief A checkpoint may go back to any state: whole canister, no growth, a new knot for the next time. */
	void ResetForCheckpoint();
	void ShowInstantly(EVelbertDemeterState Wanted);
	void PlayHere(USoundBase* Sound) const;
};
