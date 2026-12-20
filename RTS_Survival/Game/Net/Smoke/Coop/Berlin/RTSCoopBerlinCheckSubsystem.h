#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTSCoopBerlinCheckSubsystem.generated.h"

/** @brief Drive only the development launcher through the ordinary browser and lobby worlds. */
UCLASS()
class URTSCoopBerlinPlaySubsystem final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
#if RTS_WITH_MAP_TESTS
	bool bM_Started = false;
	bool bM_Listening = false;
	double M_NextRequest = 0;
#endif
};

/** @brief Observe both Berlin viewers and drive the selected scenario on the released host. */
UCLASS()
class URTSCoopBerlinCheckSubsystem final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

private:
#if RTS_WITH_MAP_TESTS
	TSharedPtr<struct FBerlinRun> M_Run;
#endif
};
