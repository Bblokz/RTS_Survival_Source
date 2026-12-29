// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BehaviourAbilityTypes/BehaviourAbilityTypes.h"
#include "Components/ActorComponent.h"
#include "ApplyBehaviourAbilityComponent.generated.h"

class ASquadController;
class UBehaviour;
class ICommands;
class UBehaviourComp;
enum class EBehaviourAbilityType : uint8;
struct FUnitAbilityEntry;

USTRUCT(BlueprintType)
struct FApplyBehaviourAbilitySettings
{
	GENERATED_BODY()

	FApplyBehaviourAbilitySettings();

	// Determines what type of ability this actually is (base is EAbilityID::IdApplyBehaviour).
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EBehaviourAbilityType BehaviourAbility;

	// Attempts to add the abilty to this index of the Unit's Ability Array.
	// Reverts to first empty index if negative or already occupied.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 PreferredAbilityIndex = INDEX_NONE;

	// When the PreferredAbilityIndex slot already holds another ability (e.g. an inherited IdFireRockets card on a
	// variant), remove that ability and take its slot instead of moving to the first free slot.
	// The replaced ability is gone for good: do not also list it in a URemoveRestoreAbilitiesComponent.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (EditCondition = "PreferredAbilityIndex >= 0"))
	bool bReplaceAbilityInPreferredSlot = false;

	// How long the ability is on cooldown after use. (does not affect behaviour duration)
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Cooldown = 5;

	// Behaviour applied.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TSubclassOf<UBehaviour> BehaviourApplied;
};

/**
 * @brief Adds a command-card ability that applies one behaviour to the owning unit.
 *
 * The component registers its ability with ICommands, then executes by adding its configured
 * behaviour class to the owner's BehaviourComp.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UApplyBehaviourAbilityComponent : public UActorComponent
{
	GENERATED_BODY()

	friend class URTSTextPlayCheck;

public:
	// Sets default values for this component's properties
	UApplyBehaviourAbilityComponent();

	void ExecuteBehaviourAbility() const;
	void TerminateBehaviourAbility() const;
	/** Cancel an already applied timed ability without changing its cooldown or permanent upgrades. */
	void CancelTimedAbility() const;

	EBehaviourAbilityType GetBehaviourAbilityType() const;
	TSubclassOf<UBehaviour> GetAppliedBehaviourClass() const
	{
		return BehaviourAbilitySettings.BehaviourApplied;
	}
	// The entry this component adds to the command card; the unit variant screen reads it from Blueprint templates.
	FUnitAbilityEntry MakeAbilityEntry() const;

protected:
	virtual void PostInitProperties() override;
	// Called when the game starts
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FApplyBehaviourAbilitySettings BehaviourAbilitySettings;

	virtual bool GetShouldSetupAbilityOnBeginPlay() const;
	void SetupBehaviourAbilityFromCurrentSettings();
	void RefreshOwnerReferences();

	UPROPERTY()
	TWeakObjectPtr<UBehaviourComp> M_OwnerBehaviourComponent;
	bool GetIsValidOwnerBehaviourComponent() const;

	UPROPERTY()
	TScriptInterface<ICommands> M_OwnerCommandsInterface;
	bool GetIsValidOwnerCommandsInterface() const;

	FString GetDebugName() const;
	bool GetIsValidBehaviourApplied() const;
	void CheckSettings() const;
	void AddAbility();
	void AddAbilityToSquad(ASquadController* Squad);
	void AddAbilityToCommands();
	void AddAbilityToCommands_FreePreferredSlot() const;
	

};
