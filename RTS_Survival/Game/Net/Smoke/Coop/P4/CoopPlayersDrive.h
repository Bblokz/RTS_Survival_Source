#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "CoreMinimal.h"

#if RTS_WITH_MAP_TESTS
class UCoopFilmPresenter;
struct FCoopPlayers;

struct FCoopPlayersSample
{
	uint32 Round = 0;
	uint32 Generation = 0;
	uint32 Tick = 0;
	int64 Simulation = 0;
	int64 First = 0;
	int64 Second = 0;
	int64 Third = 0;
	uint32 Errors = 0;
	uint32 BeforeRelease = 0;
	uint32 GuestCalls = 0;
};

/** @brief Attach to the opt-in fixture on both sides. Retain the cursor across S7 travel. */
struct FCoopPlayersDrive
{
	FString Run;
	FString Case;
	bool bHost = false;
	TWeakObjectPtr<UCoopFilmPresenter> Presenter;
	TFunction<FCoopPlayers*()> Current;
	TFunction<void(FName)> Inject;
	TFunction<TOptional<FCoopPlayersSample>(FName)> Observe;
	bool Start();
	void Pump();
	bool Complete() const;
private:
	TArray<FString> M_Steps;
	int32 M_Next = 0;
	bool bM_Issued = false;
	bool bM_Held = false;
	bool Hold(const FString& Key);
	void Stimulate(const FString& Key, FCoopPlayers& Players);
	uint32 M_Failures = 0;
};
#endif
