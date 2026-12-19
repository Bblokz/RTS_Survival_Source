// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbilityCostState.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityType.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilityType/EGlobalAbilityTier.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "UObject/Object.h"
#include "GlobalAbility.generated.h"

class ACPPController;
class UGlobalAbilitiesManager;
class UNiagaraComponent;
class UGlobalAbility;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnGlobalAbilityEnded, UGlobalAbility*);

UENUM(blueprintType)
enum class EGlobalAbilityState : uint8
{
	NotActivated,
	Activated,
};

/**
 * UPROPERTY(Instanced) tells Unreal to duplicate/own a unique subobject for that property 
 * and implies inline editing/export behavior,
 * while UCLASS(EditInlineNew) allows the object to be created from the Details panel
 * instead of only referencing an existing asset.
 * DefaultToInstanced makes instances of that class considered instanced by default.
 */
UCLASS(Abstract, BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class RTS_SURVIVAL_API UGlobalAbility : public UObject
{
	GENERATED_BODY()
public:
	void PlayExecutionLook(const FVector& TargetLocation);
	void NetCopy_Marker(const FVector& Point, uint8 Player);
	/**
	 * @brief Preserve both endpoints of a line or falling object without rerunning the targeting rules.
	 * @param Point Marker or release point.
	 * @param End Optional line end or ground point.
	 * @param Variant Distinguishes initial casts, drops and off-map audio.
	 * @param bAssured Keep major strikes until acknowledged.
	 */
	void NetNoteCast(const FVector& Point, TOptional<FVector> End = {}, uint8 Variant = 0, bool bAssured = false) const;
private:

	friend struct FRTSOwnerView;
	friend class UGlobalAbilitiesManager;
#if RTS_WITH_MAP_TESTS
	friend struct FGlobalAbilityTestAccess;
#endif
	// The global ability test runner (RTS_SurvivalShippingGlobalAbilityTests only) reads the activation state.
	friend struct FAllGlobalAbilitiesTestAccess;

public:
	UGlobalAbility();

	virtual UWorld* GetWorld() const override;

	void InitGlobalAbility(const int32 OwningPlayer, TWeakObjectPtr<UGlobalAbilitiesManager> GlobalAbilitiesManager,
	                       ACPPController*
	                       PlayerController);

	void OnClickedAbilityButton();
	void CancelAbilityActivation();
	void OnClickedAbilityLocation(const FVector& TargetLocation);
	void OnClickedAbilityLine(const FVector& LineStart, const FVector& LineEnd);

	virtual void ActivateAbility();

	virtual void ExecuteAbilityAtLocation(const FVector& TargetLocation);

	/**
	 * @brief Player execution of an ability aimed as a strip. Enemy AI and missions only give a point, so strip
	 * abilities also have to handle ExecuteAbilityAtLocation.
	 * @param LineStart Ground location the flight starts at.
	 * @param LineEnd Ground location the flight ends at.
	 */
	virtual void ExecuteAbilityAlongLine(const FVector& LineStart, const FVector& LineEnd);

	/**
	 * @brief Lets the aim preview show what the execution will really do for the strip the player is drawing.
	 * @param LineStart Ground location the flight would start at.
	 * @param LineEnd Ground location the flight would end at.
	 * @param OutDropPoints Ground locations where something will land; left empty when the ability has none.
	 */
	virtual void GetStripDropPoints(const FVector& LineStart, const FVector& LineEnd,
	                                TArray<FVector>& OutDropPoints) const;

	EGlobalAbility GetAbilityType() const;
	EGlobalAbilityTier GetAbilityTier() const { return M_AbilityTier; }
	const FGlobalAbilityAimSettings& GetAimSettings() const { return M_AimSettings; }
	const FGLobalAbilityCostState& GetAbilityCosts() const;
	const FGlobalAbilityUISettings& GetUISettings() const;
	const FGlobalAbilitySoundSettings& GetSoundSettings() const { return M_AbilitySoundSettings; }
	// Uses left of a mission-granted ability; INDEX_NONE = unlimited (every commander kit ability).
	int32 GetRemainingCharges() const { return M_RemainingCharges; }
	// The player the ability was loaded for; the aircraft it sends fly for this player (GlobalAbilityHelpers).
	int32 GetOwningPlayer() const;

	FOnGlobalAbilityEnded OnGlobalAbilityEnded;

protected:
	// For custom per ability logic on init.
	virtual void OnInit(AActor* WorldContextActor);
	[[nodiscard]] bool GetIsValidGlobalAbilityManager() const;
	UGlobalAbilitiesManager* GetGlobalAbilityManager() const;
	void BroadcastAbilityEnded();
	void ResetAbilityEndedBroadcast();
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EGlobalAbility M_AbilityType;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FGLobalAbilityCostState M_AbilityCosts;

	// Missions cap the tier the player may use; see AMissionManager::MaxPlayerGlobalAbilityTier.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EGlobalAbilityTier M_AbilityTier = EGlobalAbilityTier::TierI;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FGlobalAbilityRequirements M_AbilityRequirements;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FGlobalAbilityAimSettings M_AimSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FGlobalAbilitySoundSettings M_AbilitySoundSettings;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FGlobalAbilityUISettings M_UISettings;
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FGlobalAbilityMarker M_AbilityMarker;
	
	virtual void BeginDestroy() override;
	
private:
	UPROPERTY(Transient)
	int32 M_OwningPlayer = INDEX_NONE;

	// Set by UGlobalAbilitiesManager::GrantMissionGlobalAbility; at 0 the ability is blocked (and leaves the panel).
	UPROPERTY(Transient)
	int32 M_RemainingCharges = INDEX_NONE;

	void CreateMarker(const FVector& ExecuteLocation);
	void OnValidMarkerSpawned(UNiagaraComponent* MarkerEffect);
	void DestroyMarker(UNiagaraComponent* MarkerEffect);
	void DestroyAllMarkers();
	void RemoveTrackedMarker(UNiagaraComponent* MarkerEffect);

	// Multiple mission-triggered executions can overlap, so every marker must be tracked until its own cleanup timer fires.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> M_SpawnedMarkerEffects;

	bool IsOwnedByPlayer() const;

	// Checks and pays for a clicked execution; false cancels the activation.
	friend struct FRTSOrderExecutor;
	bool TryStartClickedExecution();
	void FinishClickedExecution();
	// Player clicks only: tells the manager's listeners where this ability was aimed.
	void BroadcastPlayerAbilityAimed(const FVector& LineStart, const FVector& LineEnd);

	UPROPERTY(Transient)
	EGlobalAbilityState M_AbilityState = EGlobalAbilityState::NotActivated;

	UPROPERTY(Transient)
	TWeakObjectPtr<UGlobalAbilitiesManager> M_GlobalAbilitiesManager;
	[[nodiscard]] bool EnsureIsValidGlobalAbilityManager() const;

	bool IsBlocked();
	bool IsBlockedByRequirements();
	bool IsBlockedByCosts();
	bool IsBlockedByCooldown();

	UPROPERTY(Transient)
	TWeakObjectPtr<ACPPController> M_PlayerController;

	UPROPERTY(Transient)
	bool bM_HasBroadcastAbilityEnded = false;
	[[nodiscard]] bool EnsureIsValidPlayerController() const;
};
