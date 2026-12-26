// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTSEngagementStance/RTSAggroBehaviour.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTSTargetAcquisition.generated.h"


class ICommands;
class URTSComponent;
class UGameUnitManager;

/** @brief Attach to commandable units to issue autonomous attack orders according to their engagement stance. */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class URTSTargetAcquisition : public UActorComponent
{
	GENERATED_BODY()

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
	friend struct FSquadAdvanceDiagnosticAccess;
#endif

public:
	// Sets default values for this component's properties
	URTSTargetAcquisition();
	
	virtual void OnUnitIdleAndNoNewCommands();
	
	ERTSAggroBehaviour GetEngagementStance()const;
	void SetEngagementStance(const ERTSAggroBehaviour NewStance);
	// Called by the owner when the owner is fully Initialized and ready to make use of TargetAcquisition
	void ActivateAcquisition();

	/**
	 * @brief Target search of an attack move: ignores the stance and the idle check, and looks at weapon range only
	 * unless the unit is under fire, so a unit does not leave its route for enemies it cannot hit yet.
	 * @param bIsInCombat Adds the aggro range, so a unit shot at from further away goes after the shooter.
	 * @param GetMayTake Asked for each engageable target, closest first; the attack move passes over those it has left.
	 * @param OnTargetFound Called with the closest engageable target; not called when there is none.
	 */
	void RequestAttackMoveTarget(const bool bIsInCombat, TFunction<bool(const AActor&)> GetMayTake, TFunction<void(AActor*)> OnTargetFound);

	/**
	 * @return Whether this owner may attack the target: not owned by itself or an ally, and visible for the human
	 * player or alive for an AI player.
	 */
	bool GetIsEngageableTarget(AActor* Target) const;
	

protected:
	// ------- To overwrite in derived components -------
	
	virtual void IssueAttackClosestVisibleTargetInAggroRange(AActor* TargetActor);
	virtual ETargetPreference GetOwnerTargetPreference()const;
	// Checks whether set to aggressive in the base Target Acquisition component.
	virtual bool CanAggroEnemies()const;
	virtual float GetOwnerRange()const;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	ERTSAggroBehaviour EngagementStance = ERTSAggroBehaviour::Stance_HoldPosition;
	
	// Called when the game starts
	virtual void BeginPlay() override;
	
	
	
	
	virtual void OnTargetsFound(const TArray<AActor*>& Targets);
	int32 GetOwningPlayer()const;
	
	
	bool GetOwnerAsICommands(ICommands*& OwnerICommands) const;
	
	
	// Whether the component's stance permit an aggro timer to look for targets.
	virtual bool IsAggroTimerAllowed()const;
	
	void StartAggroTimer();
	void StopAggroTimer();
	
	
private:	
	
	void BeginPlay_InitGameUnitManager();
	void BeginPlay_InitRTSComponent();
	UPROPERTY()
	TWeakObjectPtr<UGameUnitManager> M_GameUnitManager;
	[[nodiscard]] bool EnsureIsValidGameUnitManager()const;
	UPROPERTY()
	TWeakObjectPtr<URTSComponent> M_OwnerRTSComponent;
	[[nodiscard]] bool EnsureIsValidRTSComponent()const;
	
	static const float TargetAcquisitionInterval ;
	
	UPROPERTY()
	FTimerHandle M_AggroTimer;
	
	FVector GetOwnerLocation(bool& OutbValid)const;
	
	void SearchForClosestTarget(const FVector& SearchOrigin,
								const float Range,
								ETargetPreference TargetPreference
	                            
	);

	void DebugDrawAggroSearchState(const float AggroRange) const;
	float GetAddedAggroRangeForOwningPlayer() const;

};
