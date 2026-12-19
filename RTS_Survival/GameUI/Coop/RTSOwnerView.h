#pragma once

#include "RTS_Survival/Game/Net/Players/RTSOwnerWire.h"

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

	bool Capture(FRTSMatchStart& Start);
	bool ObserveInstalled(FRTSMatchStart& Start, FOwnerFrame& Out) const;
	static bool CanAppend(UTrainerComponent& Trainer);
	static bool FitsQueue(int32 Count, int32 AllJobs, int32 OtherRows);
	static void InvalidateQueue(UTrainerComponent& Trainer);
	bool bQueueChanged = true;
	bool bM_Restoring = false;
	static bool PresentRequirement(UTrainerComponent* Trainer, struct FTrainingWidgetState& State);
	void Present(FRTSMatchStart& Start, const FOwnerFrame& Current);
	void Refresh(FRTSMatchStart& Start);
	void Receipt(uint32 Id, uint32 Revision);
	static uint64 Simulation(const FRTSMatchStart& Start);
	// Authority queries must not read the delegated HUD while building that same HUD.
	static FRTSOwnerView* Replica(const UObject* Context);
	static FRTSOwnerView* Guest(const UObject* Context);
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
	void PresentCard(UCommandData& Data, uint64 Address, uint64 Now) const;
	void RebuildQueue(UTrainerComponent& Trainer, const FOwnerKey& Key, uint64 Now) const;
	void PresentRally(UTrainerComponent& Trainer, ARTSNetStateChannel& Stream, const FOwnerKey& Key) const;
	void PresentEquipment(AActor& Actor, uint64 Address) const;
	void PresentOrders(UCommandData& Data, ARTSNetStateChannel& Stream, const FOwnerKey& Key) const;
	TMultiMap<uint64, FOwnerKey> M_ByActor;
	void PresentUnits(ARTSNetStateChannel& Stream, uint64 Now);
	void PresentGlobal(UGlobalAbilitiesManager& Manager, uint64 Now) const;
	void PresentTech(UPlayerTechManager& Tech, uint64 Now) const;
	void PresentResources(UPlayerResourceManager& Manager) const;
	void PresentTrainer(UTrainerComponent& Trainer, const FOwnerKey& Key, uint64 Now) const;
	TMap<FOwnerKey, FOwnerTimer> M_Timers;
	void SetTimer(const FOwnerKey& Key, uint32 Duration, uint32 Left, bool bHeld);
};
