// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BehaviourVerticalTextSettings/BehaviourVerticalTextSettings.h"
#include "BehaviourVerticalIconSettings/BehaviourVerticalIconSettings.h"
#include "BuffDebuffType/BuffDebuffType.h"
#include "Lifetime/BehaviourLifeTime.h"
#include "StackRule/BehaviourStackRule.h"
#include "Icons/BehaviourIcon.h"
#include "UI/BehaviourUIData.h"

#include "Behaviour.generated.h"

class UBehaviourComp;
class AActor;

/**
* @brief Base behaviour class driving gameplay modifiers managed by BehaviourComp.
*/
UCLASS(Blueprintable)
class RTS_SURVIVAL_API UBehaviour : public UObject
{
	GENERATED_BODY()

public:
	UBehaviour();

	virtual void OnAdded(AActor* BehaviourOwner);
	virtual void OnRemoved(AActor* BehaviourOwner);
	virtual void OnTick(const float DeltaTime);
	virtual void OnStack(UBehaviour* StackedBehaviour);
	virtual void OnRefreshed(UBehaviour* RefreshingBehaviour);
	virtual void OnBehaviorHover(const bool bIsHovering);

	/**
	 * @brief Client: this instance stands in for an effect of the host's unit. It is never added, so OnAdded does not
	 * run. An effect that changes how the unit looks shows that here, and takes it away in NetCopy_Hidden.
	 */
	virtual void NetCopy_Shown(AActor& Unit) {}
	virtual void NetCopy_Hidden() {}

	void SetCustomUIData(const FBehaviourUIData& UIData);
	void SetLifetimeDuration(const float NewLifetimeDuration);

	/**
	* @brief Retrieve UI data for this behaviour.
	* @param OutUIData Struct that will be filled with UI friendly values.
	*/
	void GetUIData(FBehaviourUIData& OutUIData) const;

	FBehaviourUIData GetUIData() const;

	EBehaviourLifeTime GetLifeTimeType() const;
	EBehaviourStackRule GetStackRule() const;
	int32 GetMaxStackCount() const;
	bool UsesTick() const;
	bool IsTimedBehaviour() const;
	/** @return The tick interval this behaviour needs from its component while active; 0 keeps the default (2 s). */
	float GetComponentTickIntervalSeconds() const;
	const FRepeatedBehaviourTextSettings& GetAnimatedTextSettings() const;
	const FRepeatedBehaviourIconSettings& GetAnimatedIconSettings() const;

	void InitializeBehaviour(UBehaviourComp* InOwningComponent);
	void RefreshLifetime();
	void AdvanceLifetime(const float DeltaTime);
	bool HasExpired() const;
	bool IsSameBehaviour(const UBehaviour& OtherBehaviour) const;

protected:
	virtual bool IsSameAs(const UBehaviour* OtherBehaviour) const;

	UBehaviourComp* GetOwningBehaviourComp() const;
	AActor* GetOwningActor() const;
	bool GetIsOwnerUsingSovietRankIcons() const;
	
	UPROPERTY(EditDefaultsOnly, Category = "Behaviour|AnimatedText")
	FRepeatedBehaviourTextSettings AnimatedTextSettings;

	UPROPERTY(EditDefaultsOnly, Category = "Behaviour|AnimatedIcons")
	FRepeatedBehaviourIconSettings AnimatedIconSettings;

	UPROPERTY(EditDefaultsOnly, Category = "Behaviour")
	EBehaviourLifeTime BehaviourLifeTime = EBehaviourLifeTime::None;

	UPROPERTY(EditDefaultsOnly, Category = "Behaviour")
	EBehaviourStackRule BehaviourStackRule = EBehaviourStackRule::None;

	UPROPERTY(EditDefaultsOnly, Category = "Behaviour")
	int32 M_MaxStackCount = 1;

	UPROPERTY(EditDefaultsOnly, Category = "Behaviour")
	bool bM_UsesTick = false;

	// The component ticks every 2 s, so a timed behaviour ends up to 2 s late. A short one (a 3 s stun) sets a
	// shorter interval here; the component ticks that fast while this behaviour is active. 0 keeps the default.
	UPROPERTY(EditDefaultsOnly, Category = "Behaviour", meta = (ClampMin = "0.0"))
	float M_ComponentTickIntervalSeconds = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Behaviour|UI")
	EBehaviourIcon BehaviourIcon = EBehaviourIcon::None;

	UPROPERTY(EditDefaultsOnly, Category = "Behaviour|UI")
	FString M_TitleText;
	
	UPROPERTY(EditDefaultsOnly, Category = "Behaviour|UI")
	FString M_DisplayText;

	UPROPERTY(EditDefaultsOnly, Category = "Behaviour|UI")
	EBuffDebuffType M_BuffType = EBuffDebuffType::Neutral;

	UPROPERTY(EditDefaultsOnly, Category = "Behaviour")
	float M_LifeTimeDuration = 0.f;

	UFUNCTION(BlueprintImplementableEvent, Category = "Design")
	void BP_OnAdded(AActor* BehaviourOwner);
	
	UFUNCTION(BlueprintImplementableEvent, Category = "Design")
	void BP_OnRemoved(AActor* BehaviourOwner);

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FBehaviourAnimatedFeedbackTestAccess;
#endif

	UPROPERTY()
	TWeakObjectPtr<UBehaviourComp> M_OwningComponent;

	float M_RemainingLifeTime = 0.f;
};
