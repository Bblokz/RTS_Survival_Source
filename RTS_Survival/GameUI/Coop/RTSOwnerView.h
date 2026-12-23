#pragma once

#include "RTSOwnerRedraw.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

struct FRTSOrderResolver;
struct FRTSMatchStart;
class UPlayerResourceManager;
class UPlayerTechManager;
class UTrainerComponent;
class UGlobalAbilitiesManager;
class ACPPController;
class ARTSNetStateChannel;
class UCommandData;
class ANomadicVehicle;
class UBuildRadiusComp;

/** @brief Retain the owner's reload clock across widget rebuilds and report only a sampled bar. */
struct FRTSOwnerMagazine
{
	FOwnerTimer Timer;
	TWeakObjectPtr<AActor> Subject;
	uint32 Mount = 0;
	bool bNeedsProof = false;
};

/** @brief Read the permanent authority on host and populate presentation-only controller components on guest. */
struct FRTSOwnerView
{
	DECLARE_MULTICAST_DELEGATE_OneParam(FChanged, uint32);
	DECLARE_MULTICAST_DELEGATE_OneParam(FNotice, const FOwnerNotice&);
	FChanged Changed;
	FSimpleMulticastDelegate DisplayUpdated;
	FNotice Notice;
	TMap<uint32, uint32> Pending;
	FOwnerFrame Frame;
	// Union of host mutations since the last immutable transaction was handed to S5.
	TSet<FOwnerKey> CaptureChanges;

	bool Capture(FRTSMatchStart& Start, bool bFull = true);
	void AuditUnits(FRTSMatchStart& Start);
	bool ObserveInstalled(FRTSMatchStart& Start, FOwnerFrame& Out) const;
	static bool CanAppend(UTrainerComponent& Trainer);
	static bool FitsQueue(int32 Count, int32 AllJobs, int32 OtherRows);
	static void InvalidateQueue(UTrainerComponent& Trainer);
	bool bQueueChanged = true;
	bool bM_Restoring = false;
	static bool PresentRequirement(UTrainerComponent* Trainer, struct FTrainingWidgetState& State);
	/** @brief Rebuild all rows on restore. Reliable deltas can invalidate only the addressed units.
	 * @param Start Current generation.
	 * @param Current Verified frame.
	 * @param Changes Sorted changed keys, null for a full install.
	 */
	void Present(FRTSMatchStart& Start, const FOwnerFrame& Current, const TArray<FOwnerKey>* Changes = nullptr);
	void Refresh(FRTSMatchStart& Start);
	void ContinueDisplay(FRTSMatchStart& Start);
	void Receipt(uint32 Id, uint32 Revision);
	static uint64 Simulation(const FRTSMatchStart& Start);
	// Authority queries must not read the delegated HUD while building that same HUD.
	static FORCEINLINE FRTSOwnerView* Replica(const UObject* Context)
	{
		return FRTSPlayers::HasMatchRoles() ? MatchReplica(Context) : nullptr;
	}
	static FRTSOwnerView* MatchReplica(const UObject* Context);
	static FORCEINLINE FRTSOwnerView* Guest(const UObject* Context)
	{
		return FRTSPlayerStates::NetworkWorlds ? MatchGuest(Context) : nullptr;
	}
	static FRTSOwnerView* MatchGuest(const UObject* Context);
	TArray<UBuildRadiusComp*> Zones(const UObject* Context) const;
	static TArray<FName> OccupiedSockets(const ANomadicVehicle& Building, int32 Ignore);
	static AActor* Resolve(ARTSNetStateChannel& Stream, uint64 Address);
private:
	TMap<TWeakObjectPtr<UTrainerComponent>, TSharedPtr<struct FRTSTrainingSnapshot>> M_Queues;
	bool ObserveGlobals(const UGlobalAbilitiesManager& Manager, FOwnerFrame& Out) const;
	bool ObserveCommands(AActor& Actor, ARTSNetStateChannel& Stream, const FOwnerKey& Key, FOwnerFrame& Out) const;
	bool ObserveActor(AActor& Actor, ARTSNetStateChannel& Stream, const FOwnerKey& Key, FOwnerFrame& Out) const;
	bool ObserveQueue(UTrainerComponent& Trainer, const FOwnerKey& Key, FOwnerFrame& Out) const;
	void CaptureSockets(const ANomadicVehicle& Building, uint64 Address);
	void CaptureRequirements(UTrainerComponent& Trainer, uint64 Address, uint32 Component);
	void CaptureTech(const UPlayerTechManager& Tech);
	void CaptureGlobals(const UGlobalAbilitiesManager& Manager);
	friend struct FRTSOwnerSession;
	friend class FRTSOwnerMagazineTest;
	// Equal-duration consecutive reloads have distinct timer handles, even if both start in one capture interval.
	TMap<FOwnerKey, FTimerHandle> M_ReloadHandles;
	/**
	 * @brief Keep the timer identical across captures until the running reload changes.
	 * @param Key Owner mount row.
	 * @param Handle Identifies this reload in the host timer manager.
	 * @param Duration Actual duration after flux in milliseconds.
	 * @param Left Remaining milliseconds.
	 * @param bHeld Whether simulation time should leave the bar stationary.
	 */
	void CaptureReload(const FOwnerKey& Key, FTimerHandle Handle, uint32 Duration, uint32 Left, bool bHeld);
	void CaptureMagazine(const AActor& Actor, const class UWeaponState& Weapon, const FOwnerKey& Key);
	TMap<FOwnerKey, TWeakObjectPtr<UWeaponState>> M_DisplayedWeapons;
	void ForgetMissingMagazines(const FOwnerFrame& Current);
	void ForgetMagazine(const FOwnerKey& Key);
	void PresentMagazine(AActor& Actor, UWeaponState& Weapon, const FOwnerKey& Key);
	void CaptureUnit(AActor& Actor, uint64 Address, const FRTSOrderResolver& Resolver);
	void CaptureCommands(const UCommandData& Data, uint64 Address, const FRTSOrderResolver& Resolver);
	/** @brief Snapshot the queue without running training, spending or completion callbacks.
	 * @param Trainer Authority producer.
	 * @param Address Stable S4 unit key.
	 * @param Component Producer ordinal within the validated capability.
	 * @param Resolver Current address table for rally targets.
	 */
	void CaptureTrainer(UTrainerComponent& Trainer, uint64 Address, uint32 Component, const FRTSOrderResolver& Resolver);
	TArray<FOwnerKey> M_UnitRows;
	FRTSOwnerRedraw M_Redraw;
	void ApplyRow(ARTSNetStateChannel& Stream, uint64 Now, const FOwnerKey& Key);
	bool bM_Immediate = false;
	void DrainRows(ARTSNetStateChannel& Stream, uint64 Now);
	TSet<uint64> M_TimedActors;
	TSet<uint64> M_DirtyActors;
	// Retry late cross-channel actor arrivals without rebuilding every other unit's HUD.
	TSet<uint64> M_UnresolvedActors;
	void IndexRows();
	void InstallFrame(const FOwnerFrame& Current, const TArray<FOwnerKey>* Changes);
	double M_NextFullDisplay = 0;
	bool bM_FullDisplay = false;
	void PresentCard(UCommandData& Data, uint64 Address, uint64 Now) const;
	/** @brief A unit's orders, command card and modes; draws them again when the unit is the one on the panel. */
	void PresentUnitPanel(AActor& Actor, UCommandData& Data, ARTSNetStateChannel& Stream, const FOwnerKey& Key, uint64 Now) const;
	/** @brief The shell a weapon fires; the player picks it, the host applies it. */
	static void PresentShell(AActor& Actor, UWeaponState& Weapon, int32 HostShell);
	void RebuildQueue(UTrainerComponent& Trainer, const FOwnerKey& Key, uint64 Now) const;
	void PresentRally(UTrainerComponent& Trainer, ARTSNetStateChannel& Stream, const FOwnerKey& Key) const;
	void PresentEquipment(AActor& Actor, uint64 Address);
	void PresentOrders(UCommandData& Data, ARTSNetStateChannel& Stream, const FOwnerKey& Key) const;
	TMultiMap<uint64, FOwnerKey> M_ByActor;
	void PresentUnits(ARTSNetStateChannel& Stream, uint64 Now);
	void PresentGlobal(UGlobalAbilitiesManager& Manager, uint64 Now) const;
	void PresentTech(UPlayerTechManager& Tech, uint64 Now) const;
	void PresentResources(UPlayerResourceManager& Manager) const;
	void PresentTrainer(UTrainerComponent& Trainer, const FOwnerKey& Key, uint64 Now) const;
	TMap<FOwnerKey, FOwnerTimer> M_Timers;
	TArray<uint64> M_AuditRing;
	int32 M_AuditIndex = 0;
	uint64 M_NextAuditMs = 0;
	TSet<TWeakObjectPtr<AActor>> M_QueueOwners;
	TMap<uint64, TArray<FOwnerKey>> M_CapturedKeys;
	TMap<FOwnerKey, FOwnerValue> M_Scratch;
	void MergeCapture(uint64 Address);
	void CaptureAddress(const FRTSOrderResolver& Resolver, uint64 Address);
	void SetTimer(const FOwnerKey& Key, uint32 Duration, uint32 Left, bool bHeld);
};
