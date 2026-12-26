// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "WarsawStartSubsystem.generated.h"

class AWarsawDirector;
struct FWarsawCheckpoint;

/**
 * @brief Remembers across a map load which checkpoint the next Warsaw mission starts from. Three ways lead here:
 * the console (Warsaw Go), the command line (-WarsawStart=Name) and AWarsawStartAt on the map in the editor.
 * Shipping builds always start normally.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawStartSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** @return The checkpoint this match starts from, or null for a normal start. Clears a console request. */
	static const FWarsawCheckpoint* TakeCheckpoint(const AWarsawDirector& Director);

	/** @return The dice of this match: -WarsawSeed=N, else a new one for every match. */
	static int32 GetSeed(const AWarsawDirector& Director);

	/** @brief Loads the open map again and starts at the checkpoint. @return False when it does not exist. */
	static bool Go(AWarsawDirector& Director, FName Checkpoint);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	/** @return The checkpoint somebody asked for, without using it up; None for a normal start. */
	FName FindRequest(const AWarsawDirector& Director) const;
	/** @brief A match waits paused for "Press To Start". Who skips forward has pressed enough already. */
	bool PressStart(float Seconds);

	FTSTicker::FDelegateHandle M_Handle;
	FName M_Requested;
	bool bM_HasReadCommandLine = false;
};
