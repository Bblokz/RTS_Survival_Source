// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_RootIn.generated.h"

class ATrackedTankMaster;
class UNiagaraSystem;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

/** Where the roots are. Only Free lets the tank drive; only Rooted heals. */
enum class EPDRootInPhase : uint8
{
	Free,
	Rooting,
	Rooted,
	Unrooting
};

/**
 * @brief Husk Tank: its trailing roots anchor. While rooted it cannot drive or turn its hull, its turret still turns and
 * fires, and it heals as long as it stands on the growth. A toggle with a short time to root and to pull loose.
 *
 * The orders that move the hull, and Dig In, are hidden from the card until the roots are up again.
 *
 * @note Needs no Blueprint setup. To give it art, add this component to BP_PD_HuskTank and fill the Purple Death
 * properties; the ability subsystem then uses that component. All of them are optional.
 */
UCLASS(ClassGroup = (RTS), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UPDAbility_RootIn : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	virtual EPDAbility GetAbility() const override { return EPDAbility::RootIn; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Toggle; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	EPDRootInPhase GetPhase() const { return M_Phase; }

	/** @return Health given back by one heal step to a tank with this much health. */
	static float GetHealPerStep(float MaxHealth);

	/** @return Whether a heal step does anything: the roots are all the way in and they are in the growth. */
	static bool GetDoesHeal(EPDRootInPhase Phase, bool bStandsOnGrowth);

	/** @return The orders hidden from the card while the roots are down. */
	static TConstArrayView<EAbilityID> GetHeldBackOrders();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

protected:
	virtual void BeginPlay() override;
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

	// Roots that stand in the ground behind the tank while it is rooted. Modelled around the place they grip.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSoftObjectPtr<UStaticMesh> RootsMesh;

	// Burst of soil and growth where the roots go in and where they are pulled out.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSoftObjectPtr<UNiagaraSystem> RootsBurst;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSoftObjectPtr<USoundBase> RootSound;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TSoftObjectPtr<USoundBase> UnrootSound;

	// Bone or socket of the hull growth where the roots grip: the end of its tail.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FName AnchorSocket = TEXT("tail_03");

private:
	FTimerHandle M_PhaseTimer;
	FTimerHandle M_HealTimer;
	FAbilitySuppressionHandle M_HeldBackOrders;
	EPDRootInPhase M_Phase = EPDRootInPhase::Free;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Roots;

	ATrackedTankMaster* GetTank() const;

	void FinishRooting();
	void HealStep();

	/** Gives the tank its hull and its orders back at once; also for death and removal. Safe to call at any time. */
	void Release();
	/** Ends the ability without the time to pull loose. */
	void Abort();

	FVector GetAnchorLocation() const;
	void ShowRoots();
	void RemoveRoots();
	void PlayAtAnchor(const TSoftObjectPtr<USoundBase>& Sound) const;
};
