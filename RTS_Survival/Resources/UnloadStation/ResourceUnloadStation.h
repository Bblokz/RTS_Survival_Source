// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Resources/UnloadStation/UnloadStationTypes.h"

#include "ResourceUnloadStation.generated.h"

class UHarvester;
class UResourceDropOff;
class USplineComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * @brief Overhead monorail crane that unloads harvesters at a resource drop-off (the HQ's loop crane).
 * Harvesters reserve a bay, reverse in, and one trolley per bay carries the cargo chunk by chunk into the bins.
 * Every chunk is credited through the drop-off the moment it lands; the load in the air is only visual.
 * @note Spawned by ANomadicVehicle (M_UnloadStationClass) with the building and attached to the building mesh, so
 * its frame is the building mesh's frame. Defaults are the Strike Division HQ's loop (see Docs/Units/HQUnloadCrane.md);
 * the refinery's knuckle-boom crane is AKnuckleCraneUnloadStation, the metal depot's bucket elevator
 * ABucketElevatorUnloadStation (no trolleys: it drives its bay from TickUnloadStation).
 */
UCLASS()
class AResourceUnloadStation : public AActor
{
	GENERATED_BODY()

public:
	AResourceUnloadStation();

	virtual void Tick(float DeltaSeconds) override;

	/** @brief Links the station to the drop-off whose bins it fills and whose sockets give the bin locations. */
	void InitUnloadStation(UResourceDropOff* DropOff, UStaticMeshComponent* BuildingMesh);

	/** @return The drop-off whose bins this station fills (null before InitUnloadStation). */
	UResourceDropOff* GetDropOff() const;

	/**
	 * @brief Claims a free bay for a harvester. Harvesters waiting in the queue get free bays first, in the order they
	 * queued, so one that just arrived cannot take the bay from one that has been waiting.
	 * @param Harvester The harvester that wants to unload here.
	 * @param OutBayIndex The claimed bay.
	 * @return Reserved (or it already held one), AllBaysTaken (wait: JoinWaitQueue), or Unavailable (no bays at all).
	 */
	EUnloadBayReservation TryReserveBay(UHarvester& Harvester, int32& OutBayIndex);

	/**
	 * @brief Whether this station's crane unloads the resource, so the drop-off never takes it the instant way.
	 * True before the station is set up too (it pops in after the deploy): harvesters wait for it.
	 */
	bool GetUnloadsResourceByCrane(ERTSResourceType Resource) const;

	/**
	 * @brief Whether this station turns the resource away: the crane has no bin for it (metal at the refinery), so
	 * harvesters carrying it pick another drop-off. A station set up without bays refuses nothing (its drop-off point
	 * still takes cargo the old way).
	 */
	bool GetRefusesHarvesterCargo(ERTSResourceType Resource) const;

	/**
	 * @brief Puts the harvester in the queue for the next free bay (no-op when it is already queued).
	 * @param Harvester Must already report GetIsQueuedAtUnloadStation for this station, or the next purge drops it.
	 * @return Its waiting slot: 0 is the spot nearest the bays, further slots line up away from the station.
	 */
	int32 JoinWaitQueue(UHarvester& Harvester);

	void LeaveWaitQueue(const UHarvester* Harvester);

	/** @brief Snapshot the live FIFO for player feedback. Parking slot numbers are reused out of order. */
	TArray<FVector> GetWaitingHarvesterLocations() const;

	/** @return Where the harvester in this waiting slot parks (world, station height): clear of every bay lane. */
	FVector GetWaitingLocation(int32 Slot) const;

	/** @return Whether a harvester waits for a bay here or drives in to one. */
	bool GetIsHarvesterComing() const;

	/** @return Whether harvesters drive into the bays with their front first, instead of backing in. */
	virtual bool GetDocksForward() const { return false; }

	/** @return Harvesters waiting for a bay right now (test hook and debugging). */
	int32 GetWaitingHarvesterCount() const;

	/**
	 * @brief A harvester heads for this station from beyond the claim radius. Until it queues or turns away it counts
	 * against the free bays in GetEstimatedBayWaitSeconds, so other harvesters do not all pick the same free bay.
	 */
	void RegisterInboundHarvester(UHarvester& Harvester);

	/**
	 * @brief Lets harvesters choose between drop-offs, and leave a jammed queue for a free bay elsewhere.
	 * Each bay frees up after its unload (or after docking and the unload, if its harvester is still on the way), then
	 * every harvester ahead of the asker takes the first free bay in turn.
	 * @param Harvester The asker. A queued one counts only the waiters ahead of it. Any other counts every waiter, plus the
	 * harvesters driving in that are closer to the station than it is.
	 * @return Seconds until a bay is free for the asker: 0 when one is free now or it already holds one, or when the
	 * station has no bays (the drop-off takes cargo the old way).
	 */
	float GetEstimatedBayWaitSeconds(const UHarvester& Harvester) const;

	/** @brief Frees the bay if this harvester holds it; any unload in progress stops without crediting more. */
	void ReleaseBay(int32 BayIndex, const UHarvester* Harvester);

	/**
	 * @brief The world transform the harvester's actor must reach so its cargo stands at the bay's grab point.
	 * @param BayIndex The bay the harvester holds.
	 * @param Harvester Its cargo socket decides the offset, so differently sized harvesters line up the same.
	 * @param OutDock Actor location (at the harvester's current height) and rotation.
	 * @return False for an invalid bay.
	 */
	bool GetDockTransform(int32 BayIndex, const UHarvester& Harvester, FTransform& OutDock) const;

	/** @return The point ahead of the bay where the harvester lines up before reversing in (world). */
	FVector GetApproachLocation(int32 BayIndex, const UHarvester& Harvester) const;

	/**
	 * @brief The harvester stands in its bay: its trolley starts carrying the cargo to the bins.
	 * @param BayIndex The bay it reserved.
	 * @param Harvester The docked harvester.
	 * @param DropOff The drop-off that credits each landed chunk.
	 * @param Resource The cargo type it unloads.
	 * @param CargoAmount How much it carries; split into TripsPerUnload chunks.
	 */
	void OnHarvesterDocked(int32 BayIndex, UHarvester& Harvester, UResourceDropOff& DropOff,
	                       ERTSResourceType Resource, int32 CargoAmount);

	/** @return Whether the station has a bin for this resource; other cargo goes to the drop-off point the old way. */
	bool GetCanUnloadResource(ERTSResourceType Resource) const;

	/**
	 * @brief The drop-off point to use instead of the drop-off's own, when that one lies in a bay: where harvesters
	 * with cargo the crane has no bin for unload, and where harvesters wait for a bay (GetWaitingLocation).
	 * @param OutLocation The overflow point in world space.
	 * @return False when the station keeps the drop-off's own point (the HQ).
	 */
	bool GetOverflowDropOffLocation(FVector& OutLocation) const;

	/** @return The bays as authored (station frame); valid on the class default object too, before any station spawns. */
	const TArray<FUnloadBaySettings>& GetBaySettings() const { return BaySettings; }

	/**
	 * @brief The overflow point as authored; valid on the class default object too.
	 * @param OutLocalPoint The point in the station frame (the building mesh's frame without scale, cm).
	 * @return False when the station keeps the drop-off's own point.
	 */
	bool GetOverflowDropOffPointLocal(FVector& OutLocalPoint) const;

	int32 GetBayCount() const { return M_Bays.Num(); }
	bool GetIsBayDocked(int32 BayIndex) const;
	const UHarvester* GetBayHarvester(int32 BayIndex) const;
	/** @return The bay's trolley phase; stations without trolleys report their own rig in the same terms. */
	virtual EUnloadTrolleyPhase GetTrolleyPhase(int32 BayIndex) const;
	FVector GetTrolleyWorldLocation(int32 BayIndex) const;
	FVector GetGrabWorldLocation(int32 BayIndex) const;
	FVector GetBayPickWorldLocation(int32 BayIndex) const;
	/** @return False when the bay unloads nothing now or its resource has no bin; else the bin floor (world). */
	bool GetBayBinWorldLocation(int32 BayIndex, FVector& OutBinLocation) const;

	/**
	 * @return How long one full unload takes from docking: the last measured one, or ExpectedUnloadSeconds before the
	 * first, divided by the combined station and field kit speed. Harvesters fill their progress bar against it.
	 */
	float GetExpectedUnloadSeconds() const;

	/** @return The station's base playback rate multiplied by the drop-off's field kit bonus. */
	float GetUnloadSpeedMultiplier() const;

	/**
	 * @brief The share of a full unload's time this harvester's unload takes: its cargo fill, so 50 % full takes 50 % of
	 * the time (the rig animates 2x as fast). Floored at MinUnloadTimeFraction.
	 * @param Harvester The harvester about to unload; reads its current cargo of the resource it unloads.
	 * @return In [MinUnloadTimeFraction, 1].
	 */
	float GetUnloadTimeFraction(const UHarvester& Harvester) const;

protected:
	static constexpr float RefineryUnloadSpeedMultiplier = 2.f;
	float M_BaseUnloadSpeedMultiplier = 1.f;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleDefaultsOnly, Category="Unload Station")
	TObjectPtr<USceneComponent> StationRoot;

	// Rail centreline; built at BeginPlay from RailControlPoints the same way the rail mesh was modelled.
	UPROPERTY(VisibleDefaultsOnly, Category="Unload Station")
	TObjectPtr<USplineComponent> RailSpline;

	// The static rail, hangers and supports.
	UPROPERTY(VisibleDefaultsOnly, Category="Unload Station")
	TObjectPtr<UStaticMeshComponent> RailMeshComponent;

	// Control points of the rail loop (station frame, cm; Z ignored). Densified with Catmull-Rom, RailSubdivisions
	// points per span, exactly as _AssetSource/HQUnloadCrane/build_monorail.py builds the rail mesh.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Rail")
	TArray<FVector> RailControlPoints;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Rail", meta=(ClampMin="2"))
	int32 RailSubdivisions = 14;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Rail")
	bool bRailIsClosedLoop = true;

	// Height of the rail's centre (cm above the building origin); the trolley mesh's origin sits there.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Rail")
	float RailHeight = 480.f;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Bays")
	TArray<FUnloadBaySettings> BaySettings;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Bays")
	TArray<FUnloadBinSettings> BinSettings;

	// How many crane trips one full unload takes; the cargo is split evenly over them.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Timing", meta=(ClampMin="1"))
	int32 TripsPerUnload = 3;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Timing", meta=(ClampMin="10"))
	float TrolleySpeed = 380.f;

	// Seconds from docking to the last credited load, for the harvester's progress bar until the first unload here
	// is measured (HQ, refinery and depot all measured 37-39 s on 2026-11-24).
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Timing", meta=(ClampMin="1"))
	float ExpectedUnloadSeconds = 37.f;

	// Fuller harvesters unload longer: the rig runs at 1 / cargo fill. Fills below this still take this share of a
	// full unload, which caps the rig at 1 / MinUnloadTimeFraction times its normal speed.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Timing", meta=(ClampMin="0.05", ClampMax="1"))
	float MinUnloadTimeFraction = 0.1f;

	// Within this distance of a stop the trolley slows down (ease in/out).
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Timing", meta=(ClampMin="1"))
	float TrolleyBrakeDistance = 160.f;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Timing", meta=(ClampMin="10"))
	float HoistSpeed = 190.f;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Timing", meta=(ClampMin="0.05"))
	float GrabSeconds = 0.45f;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Timing", meta=(ClampMin="0.05"))
	float ReleaseSeconds = 0.35f;

	// Grab head top while travelling, below the rail centre (cm). The rope mesh hangs from RopeTopOffset.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Hoist")
	float HeadTravelBelowRail = 90.f;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Hoist")
	float RopeTopBelowRail = 60.f;

	// Length of the rope mesh as modelled (cm); it is scaled along Z to the current drop.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Hoist", meta=(ClampMin="1"))
	float RopeMeshLength = 100.f;

	// The grab head's top stops this far above the harvester's cargo socket when picking.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Hoist")
	float PickHeadAboveCargo = 95.f;

	// The grab head's top stops this far above the bin socket when dropping.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Hoist")
	float DropHeadAboveBin = 200.f;

	// Where the jaws hinge below the head top, and how far they spread (cm, Y).
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Grab")
	float JawHingeBelowHead = 14.f;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Grab")
	float JawHingeSpread = 13.f;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Grab")
	float JawOpenAngle = 30.f;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Meshes")
	TObjectPtr<UStaticMesh> RailMesh;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Meshes")
	TObjectPtr<UStaticMesh> TrolleyBodyMesh;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Meshes")
	TObjectPtr<UStaticMesh> RopeMesh;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Meshes")
	TObjectPtr<UStaticMesh> GrabHeadMesh;

	// One jaw, hinge at its origin, hanging along -Z and opening towards +Y; the second jaw is it turned 180 deg.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Meshes")
	TObjectPtr<UStaticMesh> JawMesh;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Meshes")
	TObjectPtr<UStaticMesh> CrystalMesh;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Meshes")
	TObjectPtr<UStaticMesh> BarMesh;

	// Where the payload items hang in the closed grab (relative to the head top).
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Payload")
	TArray<FTransform> CrystalSlots;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Payload")
	TArray<FTransform> BarSlots;

	// A pop-up over the bin on every landed load.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Payload")
	float BinTextHeight = 260.f;

	// When the drop-off's own point lies inside a bay, cargo the crane has no bin for is unloaded here instead, and
	// harvesters wait here for a free bay, so they do not drive into the docked harvester (station frame, cm).
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Bays")
	bool bUseOverflowDropOffPoint = false;

	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Bays", meta=(EditCondition="bUseOverflowDropOffPoint"))
	FVector OverflowDropOffPoint = FVector::ZeroVector;

	// Where the first harvester waits for a free bay when the station has no overflow point (station frame, cm). The
	// HQ's is beside bay R's lane, outside the building's +Y side; the bays' lanes and the -Y training lane stay free.
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Bays", meta=(EditCondition="!bUseOverflowDropOffPoint"))
	FVector WaitingPoint = FVector(1700.f, 1500.f, 0.f);

	// Further waiting harvesters line up this far apart, away from the station's centre (cm; a hull is ~6.5 m long).
	UPROPERTY(EditDefaultsOnly, Category="Unload Station|Bays", meta=(ClampMin="300"))
	float WaitingSlotSpacing = 800.f;

	/** @brief Hook for stations with more moving parts than the trolley (the refinery's knuckle boom). */
	virtual void OnTrolleyCreated(FUnloadTrolley& Trolley) {}

	/** @brief Places the trolley (or boom tip), rope, grab and jaws from the trolley state; runs every tick. */
	virtual void UpdateTrolleyVisuals(const FUnloadTrolley& Trolley) const;

	/** @return False for stations that move the cargo without trolleys; they drive their bays in TickUnloadStation. */
	virtual bool GetUsesTrolleys() const { return true; }

	/** @brief The bays and bins are set up (InitUnloadStation); build the parts that need them here. */
	virtual void OnUnloadStationReady() {}

	/** @brief Runs every tick once the station is ready, after the trolleys. */
	virtual void TickUnloadStation(float DeltaSeconds) {}

	/**
	 * @brief The point on the harvester (actor frame, XY) that docks on the bay's PickPoint.
	 * @return The cargo socket by default, so differently sized harvesters line their cargo up the same.
	 */
	virtual FVector2D GetHarvesterDockPoint(const UHarvester& Harvester) const;

	/** @return The bay's runtime state, or null for an invalid bay. */
	const FUnloadBayState* GetBayState(int32 BayIndex) const;

	/**
	 * @brief Credits one chunk of the docked harvester's cargo through the drop-off (with the pop-up text).
	 * Ends the unload when the harvester is empty or the bin is full.
	 * @param BayIndex The bay whose harvester delivers.
	 * @param TextLocation Where the pop-up shows (world).
	 * @param bDeliverAll Credit everything the harvester still carries instead of one chunk (the last load).
	 * @return Whether the unload goes on, ended empty, or stopped (bin full, no docked harvester).
	 */
	EUnloadChunkResult DeliverBayChunk(int32 BayIndex, const FVector& TextLocation, bool bDeliverAll = false);

	UStaticMeshComponent* CreatePart(UStaticMesh* Mesh, USceneComponent* Parent, const FName Name);

public:
	void NetCopy_Dock(uint8 PackedBay, const FVector& CargoPoint);
private:
	/** @brief Reproduce the crane cycle without a second cargo transaction.
	 * @param BayIndex Docked bay.
	 * @param Resource Cargo or none on release.
	 * @param Harvester Source of the attachment position.
	 * @param TimeFraction Share of a complete unload.
	 */
	void NetNoteDock(int32 BayIndex, ERTSResourceType Resource, const UHarvester& Harvester, float TimeFraction) const;

	TArray<FUnloadBayState> M_Bays;
	TArray<FUnloadTrolley> M_Trolleys;
	TArray<FUnloadFallingItem> M_FallingItems;

	// Harvesters waiting for a bay, first come first served. Entries whose harvester died or stopped waiting here are
	// purged before every use, so a harvester that leaves without saying so never blocks the queue.
	TArray<FUnloadStationWaiter> M_WaitingHarvesters;

	// Harvesters driving in from beyond the claim radius (RegisterInboundHarvester). Only for wait estimates: they get
	// no priority. An entry counts only while its harvester still reports GetIsDrivingInToUnloadStation.
	TArray<TWeakObjectPtr<UHarvester>> M_InboundHarvesters;

	void PurgeWaitQueue();
	int32 GetFreeBayCount() const;

	/** @return Harvesters that get a bay before the asker (see GetEstimatedBayWaitSeconds). */
	int32 GetHarvestersAheadOf(const UHarvester& Harvester) const;

	/** @return Seconds until each bay is free (0 for a free bay), from its harvester's docking and cargo left. */
	TArray<float> GetSecondsUntilBaysFree() const;

	TWeakObjectPtr<UResourceDropOff> M_DropOff;
	TWeakObjectPtr<UStaticMeshComponent> M_BuildingMesh;
	bool bM_IsStationReady = false;

	// Duration of the last unload that emptied a harvester, in normal-speed seconds; 0 until one did.
	float M_MeasuredUnloadSeconds = 0.f;

	// Sum of the scaled tick times: the rig's own clock, which runs faster with the Fast Unload field kit. Each bay's
	// unload is measured on its own rig clock (FUnloadBayState::DockedRigSeconds) so the measurement stays in
	// normal-speed, full-cargo seconds whatever the multiplier and the cargo fill were.
	double M_StationClockSeconds = 0.0;

	/** @return The bay's RigTimeScale (1 for an invalid bay). */
	float GetBayRigTimeScale(int32 BayIndex) const;

	void BuildRailSpline();
	void BuildDefaults();
	void SetupBays();
	FVector GetBinWorldLocation(const FUnloadBinSettings& Bin) const;
	float FindBinOffsetForBay(const FUnloadBayState& Bay, const FUnloadBaySettings& Settings,
	                          const FVector& BinWorld) const;
	void CreateTrolley(int32 BayIndex);

	float GetRailDistanceForOffset(const FUnloadTrolley& Trolley) const;
	float WrapRailDistance(float Distance) const;
	// Grab head top while this bay's trolley travels (its rail height offset included).
	float GetTravelHeadZ(int32 BayIndex) const;

	void TickTrolley(FUnloadTrolley& Trolley, float DeltaSeconds);
	void TickTrolleyIdle(FUnloadTrolley& Trolley);
	void TickTrolleyArrivals(FUnloadTrolley& Trolley);
	bool MoveOffsetTowardsTarget(FUnloadTrolley& Trolley, float DeltaSeconds) const;
	bool MoveHookTowardsTarget(FUnloadTrolley& Trolley, float DeltaSeconds) const;
	void EnterPhase(FUnloadTrolley& Trolley, EUnloadTrolleyPhase NewPhase);
	void StartPickAtBay(FUnloadTrolley& Trolley);
	void StartRunToBin(FUnloadTrolley& Trolley);
	void ReleaseLoadIntoBin(FUnloadTrolley& Trolley);
	void AfterDropHoisted(FUnloadTrolley& Trolley);
	void ShowLoad(FUnloadTrolley& Trolley, ERTSResourceType Resource, bool bShow) const;
	void DropLoadItems(FUnloadTrolley& Trolley);
	void TickFallingItems(float DeltaSeconds);
	void EndBayUnload(int32 BayIndex, EUnloadEndReason Reason);

	bool GetIsValidBay(int32 BayIndex) const;
	bool GetIsValidDropOff() const;
};
