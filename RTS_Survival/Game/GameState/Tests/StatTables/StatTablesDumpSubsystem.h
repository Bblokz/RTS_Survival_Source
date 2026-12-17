// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "StatTablesDumpSubsystem.generated.h"

/**
 * @brief Golden dump of the unit stat tables of ACPPGameState: launch a map with
 * -StatTablesDump=<absolute output file> (-game). After the game started and the player profile loaded it writes
 * what every public stat getter returns for every owner and key, of the live game state and of the class default
 * objects, logs one RTS_STAT_TABLES_DUMP RESULT line and quits. Two dumps of builds that must behave the same are
 * compared with compare_stat_dumps.py. Only built with RTS_WITH_MAP_TESTS.
 */
UCLASS()
class UStatTablesDumpSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	enum class EStage : uint8
	{
		WaitingForStart,
		ExitPending,
		Finished
	};

	void TickWaitingForStart();
	/** @return Whether the local controller exists; starts and unpauses the game as the player's start button does. */
	bool StartGameAndGetIsReady() const;
	void DumpAndFinish(const TCHAR* GateThatFired);
	void Finish(const bool bPassed, const FString& Details);

	EStage M_Stage = EStage::WaitingForStart;
	// Real time of the first tick; the dump is taken anyway once the start timeout passed.
	double M_FirstTickRealSeconds = -1.0;
	int32 M_ExitFramesLeft = 0;
};
