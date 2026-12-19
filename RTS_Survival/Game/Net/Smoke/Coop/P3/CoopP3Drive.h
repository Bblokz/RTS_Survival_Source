#pragma once

#include "RTS_Survival/Game/Coop/Data/Manifest/CoopEncounterData.h"

#if !UE_BUILD_SHIPPING
/** @brief Report actual local observations at a common applied world stamp. */
struct FCoopP3Sample
{
	FString Run;
	FString Case;
	bool bHost = false;
	int32 Round = 1;
	int32 Generation = 1;
	int64 Tick = 0;
	int64 SimulationMs = 0;
	int32 PreReleaseCalls = 0;
	int32 GuestGameplay = 0;
	int32 Errors = 0;
	int32 Rolls = 0;
	int32 Scales = 0;
	TArray<FString> Roster;
	FString Manifest;
	FString Package;
	FString Inventory;
	int32 Starts = 0;
	int32 Homes = 0;
	int32 Headquarters = 0;
	int32 Lanes = 0;
	int32 Pads = 0;
	int32 Unauthorized = 0;
	int32 Revision = 0;
	int32 Results = 0;
	int32 InvariantFailures = 0;
};

/** @brief Install once per drive, preserving sequence across S7. The host requests one action per observed edge. */
class FCoopP3Drive
{
public:
	FString Next(const FString& Case) const;
	bool Launch(const FCoopP3Sample& Sample, TFunctionRef<bool(FString, FCoopJob)> Enqueue);
	bool Observe(const FCoopP3Sample& Sample, const FString& Check);
private:
	int32 M_Sequence = 0;
	bool bM_Pending = false;
};
#endif
