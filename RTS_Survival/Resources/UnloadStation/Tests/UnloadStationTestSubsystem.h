// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTS_Survival/Buildings/BuildingExpansion/B4HowitzerPit/Tests/B4HowitzerCaptureRig.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"

#include "UnloadStationTestSubsystem.generated.h"

class AResourceUnloadStation;
class ACPPController;
class ANomadicVehicle;
class UHarvester;
class UResourceDropOff;
enum EHarvesterAIAction : uint8;

UENUM()
enum class EUnloadStationTestPhase : uint8
{
	Inactive,
	WaitingForStart,
	WaitingForStation,
	WaitingForHarvesters,
	// Two harvesters (radixite, metal) unload at the same time, one per bay.
	BothBaysUnloading,
	// Single-bay runs: both harvesters come home at once; the one that finds the bay taken goes to the second HQ's free
	// bay instead of queueing.
	DivertToFreeBay,
	// Single-bay runs: the harvester that just unloaded at the station, already pulling out for its field, is sent home
	// again at once: it must dock again, not let the field move's callback take it back to the field.
	RedockFromBay,
	// A third trip; the HQ packs up while a load hangs in the air: nothing may be lost or doubled.
	PackUpMidUnload,
	WaitingForPackUpResult
};

/** One test harvester and what it carried into the station. */
struct FUnloadTestHarvester
{
	TWeakObjectPtr<AActor> Actor;
	TWeakObjectPtr<UHarvester> Harvester;
	ERTSResourceType Resource;
	int32 StartCargo = 0;
	bool bWasDocked = false;
	bool bFinished = false;
	float DockErrorCm = -1.f;
	float DockYawErrorDeg = -1.f;
	FVector DockedLocation = FVector::ZeroVector;
	// Test seconds when it docked; a stalled reverse into the bay shows up as a late dock.
	float DockedPhaseSeconds = -1.f;
	// World seconds when it docked and when its cargo was gone: the unload time, across test phases.
	float DockedWorldSeconds = -1.f;
	// The station's GetUnloadTimeFraction at docking (its cargo fill): the share of a full unload's time it takes.
	float DockTimeFraction = 1.f;
	float FinishedWorldSeconds = -1.f;
	// Where it stood when its cargo was gone (the overflow point for a harvester that found no free bay).
	FVector FinishedLocation = FVector::ZeroVector;

	// Unload lock check: right after docking the harvester gets a move (or a move then a stop); it must stay docked
	// until its cargo is gone and only then run the held order.
	bool bLockOrderGiven = false;
	bool bLockOrderIsStop = false;
	bool bLockOrderHeld = false;
	bool bLockKeptUnloading = false;
	float MaxDockDriftCm = 0.f;
	bool bHeldMoveRanAfterUnload = false;
	// Unload progress bar in the health widget: shown while the crane unloads, never going down, hidden afterwards.
	bool bSawProgressShown = false;
	bool bProgressWentDown = false;
	bool bProgressHiddenAfterUnload = false;
	float LastProgressFill = 0.f;
	float MaxProgressFill = 0.f;
	// The health bar (which holds the progress bar) must be up the whole unload, selected or not.
	bool bSawHealthBarHiddenWhileUnloading = false;
	// Last harvester AI status written to the log (EHarvesterAIAction as uint8).
	uint8 LastLoggedStatus = MAX_uint8;
	// Waiting for a bay (WaitForUnloadBay): where it stood, whether its cargo stayed on board the whole time, and the
	// test seconds when the wait ended (its dock time counts from there).
	bool bSawWaitingForBay = false;
	bool bCargoKeptWhileWaiting = true;
	FVector WaitLocation = FVector::ZeroVector;
	float WaitEndedPhaseSeconds = 0.f;
	// The HQ's third harvester is ordered home only once both bays are taken.
	bool bReturnOrdered = false;
	// Return Cargo was ordered again once it stood in the queue (CheckReturnCargoKeepsQueuePlace).
	bool bQueueReorderChecked = false;
	// The queue dump spot was measured at the waiting slot (CheckQueueDumpPackSpot).
	bool bQueueDumpSpotChecked = false;
};

/**
 * @brief Map test of the HQ's loop crane (AResourceUnloadStation), started with -UnloadStationValidate on a unit-test
 * map (default RTS_ToCopySmall, HQ at -UnloadStationAt=X,Y). Spawns an unpacked Ger_HQ_Truck and two Pz IV harvesters
 * with full cargo; both reverse into their bays at once and are unloaded chunk by chunk; checks docking accuracy,
 * that both trolleys work at the same time, and that exactly the cargo arrived. A third harvester is sent home once
 * both bays are taken: it must wait at the station's waiting spot with its cargo on board, then dock in the first bay
 * that frees up. Then packs the HQ up while a load is in the air and checks that cargo on board + credited stays the
 * same. -UnloadStationCapture=<folder> saves pictures.
 * -UnloadStationTruck=Refinery runs the same on Ger_Refinery_Truck (AKnuckleCraneUnloadStation, one bay): two radixite
 * harvesters, one docks and is unloaded by the knuckle boom, the other waits at the overflow point (clear of the
 * docked one) and docks after it. No harvester may ever unload the instant way. A third harvester carries the cargo the
 * station has no bin for (metal; radixite on the depot): the drop-off refuses it, so it skips the near station and
 * unloads at a second HQ further away. Until then that HQ's store of the tested cargo is full, so the waiting harvester
 * queues at the tested station. Then both harvesters come home together with room at the second HQ: the one that
 * finds the bay taken must unload at the second HQ's free bay instead of queueing (UHarvester::TryDivertToQuickerDropOff).
 * -UnloadStationFastUnloadKit researches the Fast Unload field kit before the truck spawns and checks every docked
 * unload ran at the kit's speed and the progress bar's estimate followed.
 * Logs RTS_UNLOAD_TEST; not in shipping.
 */
/** Which truck's station the run tests (-UnloadStationTruck=HQ|Refinery|MetalDepot). */
enum class EUnloadTestStation : uint8
{
	HQ,
	Refinery,
	MetalDepot
};

UCLASS()
class RTS_SURVIVAL_API UUnloadStationTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual bool IsTickableInEditor() const override { return false; }

private:
	void TickWaitingForStart();
	void TickWaitingForStation();
	void TickWaitingForHarvesters();
	void TickBothBaysUnloading();
	void TickPackUpMidUnload();
	void TickWaitingForPackUpResult();
	void TickExitPending();

	void SpawnHQ();
	/** @brief Spawns a truck already unpacked (converted to a building) on the ground at the location. */
	ANomadicVehicle* SpawnUnpackedTruck(const TCHAR* TruckPath, const FVector& Location) const;
	/** @return The unload station attached to the truck (nullptr until it is spawned). */
	AResourceUnloadStation* FindStation(const ANomadicVehicle* Truck) const;
	AActor* SpawnHarvester(const FVector& Location) const;
	void OrderReturnCargo(FUnloadTestHarvester& TestHarvester, ERTSResourceType Resource, int32 Amount);
	void TrackHarvester(FUnloadTestHarvester& TestHarvester, AResourceUnloadStation& Station);
	void EmptyStores() const;
	int32 GetStored(ERTSResourceType Resource) const;
	int32 GetCargo(const FUnloadTestHarvester& TestHarvester) const;
	void StartGameAndUnpause() const;
	/** @param MaxViews Only the first views when > 0 (sequence frames); all views otherwise. */
	void CaptureViews(const FString& Label, int32 MaxViews = 0) const;

	void EnterPhase(EUnloadStationTestPhase NewPhase);
	float GetPhaseSeconds() const;
	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	void Finish();
	ACPPController* GetController() const;

	EUnloadStationTestPhase M_Phase = EUnloadStationTestPhase::WaitingForStart;
	float M_PhaseStartSeconds = -1.f;
	int32 M_FailedCheckCount = 0;
	bool bM_IsExitPending = false;
	int32 M_ExitFramesLeft = 0;

	TWeakObjectPtr<ANomadicVehicle> M_HQ;
	TWeakObjectPtr<AResourceUnloadStation> M_Station;
	FVector M_Anchor = FVector::ZeroVector;
	TArray<FUnloadTestHarvester> M_Harvesters;
	int32 M_StoredRadixiteBefore = 0;
	int32 M_StoredMetalBefore = 0;
	int32 M_RadixiteStoreChanges = 0;
	int32 M_LastStoredRadixite = 0;
	bool bM_SawBothDocked = false;
	bool bM_SawBothTrolleysBusy = false;
	bool bM_CapturedBusy = false;
	bool bM_PackUpOrdered = false;
	int32 M_PackUpCargoBefore = 0;
	int32 M_PackUpStoredBefore = 0;

	FB4HowitzerCaptureRig M_CaptureRig;

	// HQ run: the third harvester's radixite, sized to what the store can take on top of the first harvester's.
	int32 M_QueuedHarvesterCargo = 0;
	/** @brief HQ run: sends the third harvester home once both bays are reserved, so it has to wait. */
	void TickOrderQueuedHarvester(const AResourceUnloadStation& Station);
	/** @brief The harvester that waited kept its cargo, waited at the waiting spot clear of the docked ones, docked. */
	void CheckQueuedHarvesterResults(const AResourceUnloadStation& Station, int32 ExpectedWaiters);
	/** @brief A second Return Cargo order to a queued harvester: it must keep its waiting slot, not requeue. */
	void CheckReturnCargoKeepsQueuePlace(FUnloadTestHarvester& TestHarvester, const AResourceUnloadStation& Station);
	/** @brief Where cargo dumped from the queue would go, measured while the harvester stands at its waiting slot. */
	void CheckQueueDumpPackSpot(const FUnloadTestHarvester& TestHarvester, const AResourceUnloadStation& Station);

	// Refinery / metal depot run: one bay, both harvesters carry the station's resource, the bay-less one waits at the
	// overflow point and docks after the first.
	EUnloadTestStation M_StationKind = EUnloadTestStation::HQ;
	// Counted in chunks and used for the pack-up trip: radixite on the HQ and the refinery, metal on the depot.
	ERTSResourceType M_TrackedResource = ERTSResourceType::Resource_Radixite;
	int32 M_SingleBayCargoEach = 0;
	bool bM_SawCraneBusy = false;
	// Single-bay capture moments: the rig lowering (apron swing), then frames a set time into the busy phase, when
	// the elevator's bars ride the buckets and land in the bin.
	bool bM_CapturedLowering = false;
	float M_BusyStartWorldSeconds = -1.f;
	int32 M_MidCapturesTaken = 0;
	int32 M_PackUpHarvesterIndex = 0;
	// The pack-up baseline (cargo on board, stored) is taken when the harvester docks, so harvesting on the way in
	// does not count.
	bool bM_HasPackUpBaseline = false;

	void TickSingleBayUnloadResults(AResourceUnloadStation& Station);

	// Single-bay runs: a harvester carrying the cargo the station has no bin for (metal at the refinery, radixite at
	// the depot). The drop-off refuses that cargo, so the harvester must never queue, dock or unload here, and takes it
	// to a second HQ further away instead (docked at its crane, cargo credited).
	FUnloadTestHarvester M_RefusedHarvester;
	ERTSResourceType M_RefusedResource = ERTSResourceType::Resource_None;
	bool bM_RefusedHarvesterQueued = false;
	bool bM_RefusedHarvesterDocked = false;
	bool bM_RefusedHarvesterDockedAtRerouteHQ = false;
	TWeakObjectPtr<ANomadicVehicle> M_RerouteHQ;
	TWeakObjectPtr<AResourceUnloadStation> M_RerouteStation;
	// What the second HQ held of the refused resource when the refused harvester was ordered home.
	int32 M_RerouteStoredBefore = 0;
	int32 GetRerouteStored() const;
	UResourceDropOff* GetRerouteDropOff() const;
	/**
	 * @brief Fills the second HQ's store of the tracked cargo for the queue checks: a full drop-off is no free bay, so
	 * the harvester that waits for the tested station's bay stays queued there instead of driving to the second HQ.
	 */
	void BlockRerouteHQForTrackedCargo();
	// How much BlockRerouteHQForTrackedCargo put in; taken out again for the divert trip.
	int32 M_RerouteTrackedFill = 0;

	// Divert trip (single-bay runs): both harvesters are sent home together. Exactly one must unload at the tested
	// station and the other at the second HQ's free bay, and neither may wait in the tested station's queue for long.
	void StartDivertTrip();
	void TickDivertToFreeBay(const AResourceUnloadStation& Station);
	void CheckDivertResults(const AResourceUnloadStation& Station);
	/** @brief Second trip of one harvester, for the pack-up case; the other one and the second HQ go. */
	void StartSingleBayPackUpTrip();
	int32 M_DivertCargoEach = 0;
	int32 M_DivertStationStoredBefore = 0;
	int32 M_DivertRerouteStoredBefore = 0;
	// Per harvester (index into M_Harvesters): docked at the tested station / at the second HQ during the divert trip.
	TArray<bool> M_DivertDockedAtStation;
	TArray<bool> M_DivertDockedAtReroute;

	// Re-dock from the bay (single-bay runs), after the divert trip.
	void StartRedockTrip();
	void TickRedockFromBay(const AResourceUnloadStation& Station);
	/** @brief Logs the re-docking harvester's status changes, and every few seconds where it is and how it moves. */
	void LogRedockProgress(const UHarvester& Harvester);
	int32 M_RedockHarvesterIndex = INDEX_NONE;
	bool bM_RedockDocked = false;
	uint8 M_RedockLastStatus = MAX_uint8;
	float M_RedockLastLogSeconds = -1.f;
	/** @brief The HQ accepts radixite and metal; a single-bay station only its own resource and refuses the other. */
	void CheckCargoAcceptance(const AResourceUnloadStation& Station, const UResourceDropOff& DropOff);
	void TickRefusedHarvester(const AResourceUnloadStation& Station);
	/** @brief The refused harvester never queued, docked or unloaded at this station; it unloaded at the second HQ. */
	void CheckRefusedHarvesterResults();
	void TickSingleBayCaptures(const AResourceUnloadStation& Station);
	bool GetIsSingleBay() const { return M_StationKind != EUnloadTestStation::HQ; }

	/**
	 * @brief Orders a just-docked harvester away (a move; on the second docked harvester a move then a stop) to prove
	 * the unload lock holds the order instead of abandoning the unload.
	 */
	void GiveLockOrder(FUnloadTestHarvester& TestHarvester);
	void TrackLockedHarvester(FUnloadTestHarvester& TestHarvester, EHarvesterAIAction Status) const;
	void OnLockedHarvesterFinished(FUnloadTestHarvester& TestHarvester) const;
	void CheckLockResults();
	/** @brief Every docked harvester showed a rising unload progress bar that was hidden once it was empty. */
	void CheckUnloadProgressResults();
	// How many docked harvesters got a lock order in the first unload; the second one gets the move + stop variant.
	int32 M_LockOrdersGiven = 0;

	/** @brief -UnloadStationFastUnloadKit: researched through the tech manager before the truck spawns. */
	void ResearchFastUnloadKit();
	/** @brief The deployed building got the kit's speed once; a second apply (redeploy, re-check) must not stack. */
	void CheckFastUnloadKitApplied();
	/** @brief Logs each docked unload's time; with the kit it must be the kit's share of a normal unload. */
	void CheckUnloadTimeResults();
	bool bM_UseFastUnloadKit = false;

	/**
	 * @brief Animation geometry: when a bay's grab starts grabbing it must hang over the pick point (the hopper), and
	 * when it starts releasing over the bay's bin. Trolley and boom stations only (not the depot's elevator).
	 */
	void TickRigGeometry(const AResourceUnloadStation& Station);
	void CheckRigGeometryResults();
	// Last seen rig phase per bay (EUnloadTrolleyPhase as uint8), to act once on entering a phase.
	TArray<uint8> M_LastRigPhases;
	int32 M_GrabMoments = 0;
	int32 M_ReleaseMoments = 0;
	float M_MaxGrabOffPick2DCm = 0.f;
	float M_MaxReleaseOffBin2DCm = 0.f;

	/** @brief -UnloadStationCaptureEvery=<s>: the first two views every few seconds while a harvester is docked. */
	void TickCaptureSequence();
	float M_CaptureEverySeconds = 0.f;
	float M_LastSequenceCaptureWorldSeconds = -1.f;
	int32 M_SequenceFrameIndex = 0;
};
