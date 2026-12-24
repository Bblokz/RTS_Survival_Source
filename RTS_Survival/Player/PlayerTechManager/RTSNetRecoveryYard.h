#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTSNetRecoveryYard.generated.h"

/** @brief Follow local selection without installing the factory component that spawns and commands a crew. */
UCLASS()
class URTSNetRecoveryYard : public UActorComponent
{
	GENERATED_BODY()

public:
	void SetCrewPresent(bool bPresent);
	bool HasCrew() const { return bM_Present; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void Refresh();
	void Hide();
	bool bM_Present = false;
	int32 M_RadiusId = INDEX_NONE;
};
