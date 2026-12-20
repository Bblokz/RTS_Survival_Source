#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTSBarsPlayCheck.generated.h"

/** @brief Sample live health widgets on either peer during a released play fixture. */
UCLASS()
class URTSBarsPlayCheck final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
#if RTS_WITH_MAP_TESTS
	double M_NextSample = 0;
#endif
};
