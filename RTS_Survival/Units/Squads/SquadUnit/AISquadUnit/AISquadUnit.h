// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "RTS_Survival/Navigation/RTSNavAI/IRTSNavAI.h"
#include "AISquadUnit.generated.h"

UCLASS()
class AAISquadUnit : public AAIController, public IRTSNavAIInterface
{
	GENERATED_BODY()

public:
	// Sets default values for this actor's properties
	AAISquadUnit();


	virtual void SetDefaultQueryFilter(const TSubclassOf<UNavigationQueryFilter> NewDefaultFilter) override;

	/** Long moves the A* node budget cuts short are searched on in stages, see FRTSNavigationHelpers. */
	virtual void FindPathForMoveRequest(const FAIMoveRequest& MoveRequest, FPathFindingQuery& Query,
	                                    FNavPathSharedPtr& OutPath) const override;

	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	/** Whether the last walk ended because its path became invalid; the soldier only hears that it was aborted. */
	bool GetHasLostPath() const { return bM_HasLostPath; }
protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	virtual void OnPossess(APawn* InPawn) override;

private:
	void OnPosses_SetupNavAgent(APawn* InPawn) const;

	bool bM_HasLostPath = false;


};
