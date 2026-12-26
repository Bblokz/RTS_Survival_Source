#pragma once

#include "RTSStartWire.h"

struct FStreamableHandle;
struct FRTSNetMapIds;

/** @brief Keep the resolved classes resident for the match, including through future reconnects. */
struct FRTSMapInventory
{
	TArray<FString> Classes;
	int32 Seed = 0;
	bool bComplete = false;
	FRTSStartFailure Failure;
	TSharedPtr<struct FCoopBerlinGate> Berlin;
	/** @brief Only publish readiness after the full dependency closure has resolved.
	 * @param World Marked world being loaded.
	 * @param Table Shared M2 address table.
	 * @param Report Local compatibility facts filled on completion.
	 */
	void Poll(UWorld& World, FRTSNetMapIds& Table, FRTSReadyReport& Report);
	void Reset();
	/** @return Whether FRTSCustomCoopMatch carries the co-op match: a player-made map or Paris. */
	static bool GetUsesCustomCoop(const UWorld& World);
private:
	friend class FRTSStartInventoryTest;
	TSharedPtr<FStreamableHandle> M_Load;
	// These assets feed synchronous BeginPlay consumers. Keep them out of the replicated class manifest.
	TSharedPtr<FStreamableHandle> M_StartupLoad;
	void PrepareStartupAssets(const UWorld& World);
	bool StartupAssetsReady();
	TSet<FString> M_Known;
	TArray<FSoftObjectPath> M_Pending;
	TArray<TSharedPtr<FStreamableHandle>> M_Resident;
	bool bM_Discovered = false;
	void Discover(UWorld& World);
	void Scan(const UObject& Object);
	void Include(const FString& Path);
	void IncludeCustomMap(const struct FRTSCoopMatchSetup* Frozen);
	void IncludeParis(const UWorld& World, const struct FRTSCoopMatchSetup* Frozen);
	void Finish(UWorld& World, FRTSNetMapIds& Table, FRTSReadyReport& Report);
	bool Resolve();
};
