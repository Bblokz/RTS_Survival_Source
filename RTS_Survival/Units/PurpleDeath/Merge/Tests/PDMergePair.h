#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "PDMergePairPaymentTiming.h"
#include "PDMergePair.generated.h"

class ACPPController;
class UWeaponState;
class ARTSAsyncSpawner;
struct FTrainingOption;
class ARTSNetStateChannel;
class FRTSNetClientSquads;
struct FRTSVisionBindings;
class ASquadController;
class ASquadUnit;
struct FHitResult;
struct FPDGiftCast;
class FSceneView;
struct FPDMergeGuestFanCapture;
struct FMapTestDamageReport;
struct FPDMergeSettings;
struct FPDMergeSnapshot;
struct FRTSMatchStart;
struct FRTSOrderIntent;
struct FRTSOrderReceipt;
enum class EPDMergeResult : uint8;

namespace PDMerge::Net
{
	struct FHostState;
}

/** @brief Two-process proof on RTS_ToCopySmall, enabled by -PDMergePass. */
UCLASS()
class UPDMergePair final : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual void Deinitialize() override;

#if RTS_WITH_MAP_TESTS
	static bool AllowsSmokeDrop(UWorld& World);
	static void ObserveGuestPresentation(const ARTSNetStateChannel& Channel, const AActor& Host,
	                                    const FPDMergeSnapshot& Presented);

	// Cursor exists only while aiming or confirming. Shift is read only during confirmation.
	static bool TryReadCursor(const ACPPController& Controller, FHitResult& OutHit);
	static bool TryReadShift(const ACPPController& Controller, bool& bOutHeld);

private:
	enum class EStep : uint8
	{
		Start, Roster, Move, Stop, OrdinaryDone, Meal, StopAtThree, Hold, Resume, SecondMeal, StopAtNine, HoldNine,
		QueueMove, QueueMerge, QueueExit, Exit
	};

	struct FBody
	{
		uint8 Slot = 0;
		uint32 Generation = 0;
		TWeakObjectPtr<AActor> Actor;
	};

	struct FLane
	{
		TWeakObjectPtr<AActor> Actors[4]; // host and three six-body packs in payment order
		TArray<FBody> Originals[3];
		uint32 SquadIds[3] = {};
		uint64 Keys[4] = {};
		float InitialHP = 0.f;
		int32 LastPaid = 0;
		float LastRipe = 0.f;
		int32 LastReserved = INDEX_NONE;
		uint32 LastRevision = 0;
		uint8 LastPhase = 0;
		uint64 LastExecution = 0;
		double LastDue = -1.0;
		double DebitDue = 0.0;
		FBody DebitMember;
		uint32 DebitSquadId = 0;
		float LastLoggedRipe = -1.f;
		uint32 LastInstalledRevision = 0;
		uint32 LastInstalledCoreRevision = 0;
		int32 LastInstalledPaid = INDEX_NONE;
		FVector MoveStart = FVector::ZeroVector;
		FVector QueueGoal = FVector::ZeroVector;
		FVector ExitGoal = FVector::ZeroVector;
		TArray<uint8> ConsentedSlots;
		bool bSawHandoff = false;
		bool bSawDeferred = false;
		bool bSawFeed = false;
		bool bSawExitOrder = false;
		bool bSawStop = false;
		bool bSawNineStop = false;
		bool bPeerReady = false;
	};

	enum class ETakeoverStep : uint8
	{
		Checkpoint, GuestWatching, Probe, DropReady, Lost, Feeding
	};

	struct FTakeover
	{
		ETakeoverStep Step = ETakeoverStep::Checkpoint;
		FBody Original;
		FVector MoveGoal = FVector::ZeroVector;
		uint32 Request = 0;
		uint64 BoundHostKey = 0;
		double FeedDue = 0.0;
		double SettledAt = -1.0;
		bool bSawGuestMove = false;
		bool bTerminal = false;
		bool bAccepted = false;
		bool bSawDebit = false;
	};

	FString M_Case;
	FLane M_Lanes[2];
	FTakeover M_Takeover;
	PDMergePairTiming::FPaymentTiming M_PaymentTiming;
	TWeakObjectPtr<ARTSNetStateChannel> M_TimingChannel;
	uint32 M_TimingAnchor = 0;
	bool bM_TimingAnchorLost = false;
	bool bM_TimingUnknownDonor = false;
	EStep M_Step = EStep::Start;
	FDelegateHandle M_ReceiptHandle;
	TWeakObjectPtr<ACPPController> M_ClickController;
	TWeakObjectPtr<AActor> M_ClickSource;
	TWeakObjectPtr<AActor> M_ClickTarget;
	const TCHAR* M_PairWait = nullptr;
	double M_NextReturnLog = 0.;
	int32 M_BindingLane = INDEX_NONE;
	int32 M_BindingRole = INDEX_NONE;
	double M_BindingDistance = -1.;
	void LogPairWait() const;
	double M_StartWall = 0.0;
	double M_StepWall = 0.0;
	double M_ReleasedAt = -1.0;
	double M_NextPoll = 0.0;
	double M_NextClear = 0.0;
	double M_AimWall = 0.0;
	uint64 M_CursorFrame = 0;
	uint32 M_Epoch = 0;
	uint32 M_Request = 0;
	uint64 M_ExpectedKey = 0;
	uint64 M_ExpectedTarget = 0;
	FVector M_ExpectedMovePoint = FVector::ZeroVector;
	int32 M_ExpectedType = INDEX_NONE;
	int32 M_ExpectedOffer = 0;
	int32 M_NextSpawn = 0;
	int32 M_Seat = 0;
	bool bM_Host = false;
	bool bM_Finished = false;
	TArray<TStrongObjectPtr<UClass>> M_SpawnClasses;
	TSoftClassPtr<AActor> M_PendingClass;
	int32 M_PendingSpawn = INDEX_NONE;
	double M_SpawnStarted = 0.0;
	bool bM_WaitingReceipt = false;
	bool bM_ReadCursor = false;
	bool bM_ClickShift = false;
	bool bM_Confirming = false;
	bool bM_ReadShift = false;

	void Advance(EStep Next);
	void Finish(const TCHAR* Reason = nullptr);
	void ClearEnemies();
	bool PreloadSpawnClass(ARTSAsyncSpawner& Spawner, const FTrainingOption& Option, UClass* Expected);
	void WatchSpawn(ARTSAsyncSpawner& Spawner, const FTrainingOption& Option, int32 Index);
	bool CheckSpawnDeadline(double Wall);
	bool ReceivedSpawn(AActor* Unit, int32 Index);
	void SpawnNext();
	void OnSpawned(AActor* Unit, int32 Index);
	bool GatherRoster(FRTSMatchStart& Start);
	bool ReadBodies(const FRTSMatchStart& Start, AActor& Pack, uint32& SquadId,
	                TArray<FBody>& Out) const;
	void Sample(FRTSMatchStart& Start, ACPPController& Controller);
	void SampleAuthority(FLane& Lane, int32 LaneIndex, const FPDMergeSnapshot& State, double GameSeconds);
	void SampleInstalled(const FRTSMatchStart& Start, const AActor& Host, FLane& Lane, int32 LaneIndex,
	                     const FPDMergeSnapshot& State);
	void Drive(FRTSMatchStart& Start, ACPPController& Controller);
	void CompleteBothLanes(const FRTSMatchStart& Start, int32 LocalLane);
	bool ReadExit(const FRTSMatchStart& Start, int32 LaneIndex, TArray<FBody>& Out);
	bool Move(ACPPController& Controller, AActor& Pack, const FVector& Goal, bool bReplace);
	bool Stop(ACPPController& Controller, AActor& Unit);
	bool Merge(ACPPController& Controller, AActor& Pack, AActor& Host, bool bQueue, int32 Offer);
	void Confirm(ACPPController& Controller);
	bool Expect(AActor& Source, int32 Type, AActor* Target = nullptr, int32 Offer = 0);
	void Receipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Receipt);
	void RecordConsent(const FRTSOrderIntent& Intent, uint32 Request);
	void Log(const TCHAR* Event, const FString& Fields) const;
	void EmitBeforeDrop() const;
	void AdvanceTakeover(ETakeoverStep Step);
	const TCHAR* TakeoverTimeoutReason() const;
	void TickTakeoverGuest(FRTSMatchStart& Start, ACPPController& Controller);
	void TickTakeoverHost(FRTSMatchStart& Start);
	void CheckTakeoverDrop(FRTSMatchStart& Start, ACPPController& Controller, ASquadController& Pack, AActor& Walker);
	void CheckDelegation(FRTSMatchStart& Start, ACPPController& Controller, ASquadController& Pack, AActor& Walker);
	void TakeoverReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result);
	void SubmitTakeoverMerge(ACPPController& Controller, ASquadController& Pack, AActor& Walker);
	void CheckTakeoverDebit(ASquadController& Pack, AActor& Walker, const FPDMergeSnapshot& State, int32 Reserved);
	bool HasTakeoverOriginals(const ASquadController& Pack, bool bAfterDebit = false) const;
	bool MeasuresGuestPayments() const;
	bool BeginGuestPaymentTiming(ARTSNetStateChannel& Channel);
	bool HasTimingAnchor() const;
	PDMergePairTiming::FDonor TimingDonor(int32 Lane, int32 Pack, const FBody& Body) const;
	void RecordGuestPresentation(const AActor& Host, const FPDMergeSnapshot& Presented);
	void UnbindGuestPaymentTiming();
	const TCHAR* FinishGuestPaymentTiming();

	enum class ECastStep : uint8
	{
		PeerReady, FirstMeal, Trial, TrialRelease, SecondMeal, Full, Proof
	};

	struct FCastShot
	{
		uint32 StartMs = 0;
		uint32 EndMs = 0;
		uint32 ReadyMs = 0;
		FVector Aim = FVector::ZeroVector;
		FVector Origin = FVector::ZeroVector;
		bool bArmed = false;
		bool bReleased = false;
	};

	struct FCastLane
	{
		FCastShot Shots[2];
		uint32 ObservedStamp = 0;
		uint32 ObservedSerial = 0;
		TWeakObjectPtr<UObject> NativeData;
		uint64 NativeSerial = 0;
		bool bRecovered = false;
	};

	FCastLane M_CastLanes[2];
	ECastStep M_CastStep = ECastStep::PeerReady;
	FVector M_CastRequestPoint = FVector::ZeroVector;
	uint32 M_CastRequests[2] = {};
	int32 M_CastPendingShot = INDEX_NONE;

	// Separate authority movement and damage evidence from guest installed state.
	struct FSpringBody
	{
		TWeakObjectPtr<ASquadUnit> Original;
		uint8 Slot = 0;
		FVector Feet = FVector::ZeroVector;
		float LastHP = 0.f;
		bool bEntered = false;
		bool bDirect = false;
		bool bPassedFarSide = false;
	};

	enum class ESpringStep : uint8 { Staging, Crossing, Returning, Observing, Complete };

	struct FSpringProof
	{
		TWeakObjectPtr<ASquadController> Squad;
		TSet<TWeakObjectPtr<AActor>> HeldHosts;
		TArray<FSpringBody> Bodies;
		TSet<uint64> PriorRuntimeSquads;
		FDelegateHandle DamageHandle;
		ESpringStep Step = ESpringStep::Staging;
		uint64 NetId = 0;
		uint32 SquadId = 0;
		uint32 InitialMask = 0;
		uint32 LiveMask = 0;
		uint32 ShownMask = 0;
		uint32 LastSightMask = 0;
		double NextSightLog = 0.;
		bool bObservedDrawTime = false;
		TMap<TWeakObjectPtr<UWeaponState>, int32> Magazines;
		FTimerHandle MagazineTimer;
		uint32 LostMask = 0;
		uint32 FirstDirectMs = 0;
		uint32 LastSampleMs = 0;
		uint32 InstalledMs = 0;
		FVector InstalledPoint = FVector::ZeroVector;
		int32 DirectHits = 0;
		int32 PoisonTicks = 0;
		int32 NativePoisonCount = 0;
		bool bRequested = false;
		bool bCapturedPriorSquads = false;
		bool bRosterShown = false;
	};
	FSpringProof M_Spring;
	bool UsesSpring() const;
	bool ProtectSpringActor(const AActor& Actor) const;
	void SampleSpringMagazines();
	void TickSpring(const FRTSMatchStart& Start);
	void SpawnSpringSquad(const AActor& Walker);
	void ObserveSpringRoster(const ARTSNetStateChannel& Channel, const AActor& Walker);
	uint32 FindSpringGuestSquad(const FRTSNetClientSquads& Squads, const AActor& Walker);
	void BindSpringOriginals(ASquadController& Squad, uint32 SquadId, uint64 NetId, uint32 Mask,
	                         const TMap<uint8, ASquadUnit*>& Members);
	void CheckSpringOriginals(const ASquadController* Squad, uint64 NetId, uint32 Live, uint32 Shown,
	                          const TMap<uint8, ASquadUnit*>& Members);
	bool HoldSpringInfantry(ASquadController* Squad);
	bool HoldSpringWeapons();
	bool MoveSpringSquad(ASquadController& Squad, const FVector& Point, const FVector& Direction);
	void TrackSpringCrossing(const FCastShot& Shot, const FPDMergeSettings& Settings, uint32 NowMs);
	void StartSpringCrossing(ASquadController& Squad, const FPDGiftCast& Wire, const FPDMergeSettings& Settings,
	                         const FCastShot& Shot, uint32 NowMs);
	void TrackSpringBodies(ASquadController& Squad, const FPDGiftCast& Wire, const FPDMergeSettings& Settings,
	                       const FCastShot& Shot, uint32 NowMs);
	void LogSpringEntry(FSpringBody& Body, const FVector& Point, uint32 NowMs);
	void OnSpringDamage(const FMapTestDamageReport& Report);
	void CheckSpringVision(const FRTSMatchStart& Start, const ARTSNetStateChannel& Channel);
	void LogSpringDistances(const FRTSMatchStart& Start, const ARTSNetStateChannel& Channel, bool bReceipt);
	void ObserveInstalledSpring(const PDMerge::Net::FHostState& Observation);
	bool AllowSpringRelease(int32 LaneIndex, int32 ShotIndex, uint32 StampMs) const;
	bool HasSpringProof() const;
	void LogSpringSurvivors() const;
	void UnbindSpring(bool bWorldEnding = false);

	bool IsCastCase() const;
	const TCHAR* CastTimeoutReason() const;
	void TickCast(FRTSMatchStart& Start, ACPPController& Controller, bool bPoll);
	void DriveCast(ACPPController& Controller, AActor& Host, int32 LaneIndex);
	void AdvanceCast(ECastStep Step);
	bool StartCastMeal(ACPPController& Controller, AActor& Host, int32 LaneIndex, int32 PackIndex);
	void SubmitCast(ACPPController& Controller, AActor& Host, int32 LaneIndex, int32 ShotIndex);
	void CastReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result);
	void SampleCastLane(const FRTSMatchStart& Start, int32 LaneIndex);
	bool CheckCastNative(AActor& Host, FCastLane& Proof);
	void ObserveCast(int32 LaneIndex, const FPDMergeSnapshot& State, const FPDMergeSettings& Settings,
	                 const PDMerge::Net::FHostState& Observation, EPDMergeResult Availability);
	void ObserveCastStart(int32 LaneIndex, const FPDMergeSnapshot& State, const FPDMergeSettings& Settings,
	                      const PDMerge::Net::FHostState& Observation);

	enum class EContinuityStep : uint8 { Qualify, Pre, Arm, Ready, Watch, Done };

	struct FContinuityWitness
	{
		uint32 SquadId = 0;
		FBody Body;
		FVector Place = FVector::ZeroVector;
	};

	struct FContinuity
	{
		EContinuityStep Step = EContinuityStep::Qualify;
		TWeakObjectPtr<ARTSNetStateChannel> Channel;
		TWeakObjectPtr<ASquadController> Marker;
		TWeakObjectPtr<ASquadController> Pack;
		TMap<uint64, uint8> MarkerStances;
		TArray<FContinuityWitness> Cohort;
		TArray<FBody> CrawlerBodies;
		double StillSince = 0.0;
		double LastSample = 0.0;
		uint64 MarkerKey = 0;
		uint64 PackKey = 0;
		uint64 FirstFrame = 0;
		uint64 LastFrame = 0;
		uint64 FirstUs = 0;
		uint64 RowFrame = 0;
		uint64 RowUs = 0;
		uint64 ReadyUs = 0;
		uint64 DoneUs = 0;
		uint64 MaxGapUs = 0;
		uint32 Connection = 0;
		uint32 ReadyRequest = 0;
		uint32 SquadId = 0;
		uint32 BaselineGeneration = 0;
		int64 Resets = 0;
		uint32 Frames = 0;
		int32 Minimum = 0;
		int32 LastShown = 0;
		TWeakObjectPtr<AActor> Camera;
		double NextReport = 0.;
		int32 PeakCandidates = 0;
		bool bSawMarch = false;
		bool bNativeProjection = false;
		bool bSpawnRequested = false;
		bool bReadyAccepted = false;
	};

	FContinuity M_Continuity;
	void TickContinuity(FRTSMatchStart& Start, ACPPController& Controller, bool bPoll);
	bool TickContinuityHost(FRTSMatchStart& Start);
	bool TickContinuityGuest(FRTSMatchStart& Start, ACPPController& Controller, bool bPoll);
	void FindContinuityCohort(const FRTSMatchStart& Start, const ACPPController& Controller);
	bool SampleContinuity(const FRTSMatchStart& Start, const ACPPController& Controller);
	bool ReadContinuityRow(const FRTSMatchStart& Start);
	bool CheckContinuityPack(const FRTSMatchStart& Start);
	bool ContinuityCrawlerShown(const ARTSNetStateChannel& Channel, uint32 SquadId, TConstArrayView<FBody> Bodies) const;
	bool SendContinuityStance(ACPPController& Controller, uint8 Stance);
	void ContinuityReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result);
	void SpawnContinuityPack();

	enum class EContendOrder : uint8
	{
		None, Mark, Guard, Foreign, Seed, First, Second, Exit, FirstExit, Count
	};

	struct FContend
	{
		EContendOrder Pending = EContendOrder::None;
		uint32 PendingId = 0;
		uint32 Requests[static_cast<uint8>(EContendOrder::Count)] = {};
		uint32 PaidMasks[3] = {};
		uint64 GuardSerial = 0;
		int32 LastPaid = 0;
		int32 AttemptPaid = 0;
		bool bForeignRefused = false;
		bool bMarker = false;
		bool bGuardArrived = false;
		bool bRace = false;
		bool bExitQueued = false;
	};

	FContend M_Contend;
	bool IsContendCase() const;
	int32 ContendRamLane() const;
	void TickContend(FRTSMatchStart& Start, ACPPController& Controller, bool bPoll);
	void ObserveContendAuthority(const FRTSMatchStart& Start, const FPDMergeSnapshot& State, int32 Reserved);
	void DriveContend(FRTSMatchStart& Start, ACPPController& Controller, const FPDMergeSnapshot& State, int32 Reserved);
	void SubmitContend(FRTSMatchStart& Start, ACPPController& Controller, EContendOrder Order);
	void ContendReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Receipt);
	/** @brief Match receiver consent to starting bodies before checking the authority debit trace.
	 * @param Intent The intent echoed by production order feedback.
	 * @param Order The accepted fixture claim.
	 * @param OrderName Name used in the paired evidence.
	 * @param Request The accepted request identifier.
	 */
	void RecordContendConsent(const FRTSOrderIntent& Intent, EContendOrder Order, const TCHAR* OrderName, uint32 Request);
	void CompleteContend(FRTSMatchStart& Start);

	struct FReturnNineState
	{
		TWeakObjectPtr<AActor> Host;
		TWeakObjectPtr<ASquadController> Source;
		TArray<FBody> Remaining;
		TArray<FBody> Rebound;
		FBody Donor;
		uint32 Connection = 0;
		uint32 Request = 0;
		uint32 CutTick = 0;
		uint32 Squad = 0;
		uint32 NextOrder = 0;
		uint64 CutMs = 0;
		uint64 HostKey = 0;
		uint64 SourceKey = 0;
		uint64 Execution = 0;
		double FeedStart = 0.0;
		double FeedDue = 0.0;
		int32 OfferId = 0;
		int32 Submitted = 0;
		int32 Accepted = 0;
		int32 Paid = 0;
		bool bReady = false;
		bool bCut = false;
		bool bReleased = false;
	};
	FReturnNineState M_ReturnNine;

	bool ReturnNineCanDrop() const;
	void TickReturnNineHost(FRTSMatchStart& Start);
	void TickReturnNineGuest(FRTSMatchStart& Start, ACPPController& Controller);
	void TickReturnNineReplacement(FRTSMatchStart& Start);
	void ReturnNineReceipt(UWorld& World, const FRTSOrderIntent& Intent, const FRTSOrderReceipt& Result);
	void LogReturnNine(const TCHAR* Event, uint32 Generation, const FString& Fields);

	enum class EFogStep : uint8
	{
		Setup, Visible, Hidden, Revealed, Expired, ExpiredHidden, Done
	};
	struct FFogCase
	{
		TWeakObjectPtr<AActor> Actors[3];
		TArray<TWeakObjectPtr<AActor>> Offered;
		FVector Origin = FVector::ZeroVector;
		FVector Aim = FVector::ZeroVector;
		FVector Near = FVector::ZeroVector;
		FVector Far = FVector::ZeroVector;
		uint64 WalkerKey = 0;
		uint32 Serial = 0;
		uint32 StartMs = 0;
		uint32 DueMs = 0;
		double NextReport = 0.;
		int32 LastSight = INDEX_NONE;
		uint32 LastRevision = 0;
		EFogStep Step = EFogStep::Setup;
	};
	FFogCase M_Fog;

	bool ProtectFogActor(const AActor& Actor) const;
	void ReleaseFogWeaponLocks();
	void SpawnFogActor();
	void OnFogActorSpawned(AActor* Unit, int32 Index);
	bool ReadFogPair(FRTSMatchStart& Start, AActor*& WalkerActor, AActor*& ScoutActor);
	void TickFog(FRTSMatchStart& Start, ACPPController& Controller);
	bool StartFogTrial(AActor& WalkerActor, const FPDMergeSnapshot& State, const FPDMergeSettings& Settings);
	void MarkFog(EFogStep Next, const AActor& ScoutActor, uint32 Revision);
	/** @brief Spend only when the real trial payment and common sight are established.
	 * @param WalkerActor Authority caster.
	 * @param ScoutActor Guest scout measured at the visible start.
	 * @param State Latest authority intake, refreshed if the native order succeeds.
	 * @param Settings Active Walker catalogue settings.
	 * @param bCasterShown Whether the guest is entitled to see the caster.
	 */
	void TryStartFogWire(AActor& WalkerActor, const AActor& ScoutActor, FPDMergeSnapshot& State,
	                     const FPDMergeSettings& Settings, bool bCasterShown);
	void TickFogAuthority(AActor& WalkerActor, const AActor& ScoutActor);
	void TickFogGuest(const FRTSMatchStart& Start, ACPPController& Controller, AActor& WalkerActor, AActor& ScoutActor);
	void ObserveFogProjection(ACPPController& Controller, const FRTSVisionBindings& Vision, AActor& ScoutActor,
	                          const FPDMergeSnapshot& Presented, const PDMerge::Net::FHostState& State,
	                          const FPDMergeSettings& Settings);
	void AdvanceFogGuest(ACPPController& Controller, const FRTSVisionBindings& Vision, AActor& ScoutActor,
	                     const FPDMergeSnapshot& Presented, const PDMerge::Net::FHostState& State);
	void TraceFog(const AActor& Scout, bool bAimShown, uint32 Serial, uint32 Revision, uint32 NowMs);
	void ReverseFogScout(ACPPController& Controller, AActor& ScoutActor);

	TSharedPtr<FPDMergeGuestFanCapture> M_GuestFanCapture;
	void TickGuestFanCapture(ACPPController& Controller);
	void SampleGuestFanBeforeDraw(const FSceneView& DrawView);
	const TCHAR* GuestFanCaptureFailure() const;
	void ReleaseGuestFanCapture();
#endif

private:
	UFUNCTION()
	void ObserveGuestPuppetDestroyed(AActor* Puppet);
};
