#pragma once

#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "../Scripts/CoopEnemySources.h"
#include "../Claims/CoopStandstill.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

struct FCoopEnemyStats
{
	int32 Trained = 0;
	int32 FirstFormations = 0;
	int32 SecondFormations = 0;
	int32 Built = 0;
	int32 ChecksFirst = 0;
	int32 ChecksSecond = 0;
	int64 CheckMs = 0;
	int32 Adopted = 0;
	int32 Survivors = 0;
	int32 Planes = 0;
	int32 Ground = 0;
	int32 Followups = 0;
	int32 Transitions = 0;
};

struct FRTSCoopMatchSetup;
struct FEnemyAirDropUnits;
struct FCoopRouteWork;
class AEnemyAirDrop;
class UEnemyStrategicAIComponent;
class UEnemyBuildingTrainerComponent;

/** @brief Owned by the released match context for the entire host world, including guest replacement. */
class FCoopEnemyPolicy : public TSharedFromThis<FCoopEnemyPolicy>
{
public:
	~FCoopEnemyPolicy();
	// S3 admits one playing world per process. Never resolve an actor on the solo fast path.
	static FCoopEnemyPolicy* Active;
	static FORCEINLINE bool AppliesTo(const UObject* Context)
	{
		return Active && Active->Owns(Context);
	}
	bool Owns(const UObject* Context) const;
	int32 EvidenceOwner() const { return M_EvidenceOwner; }
	static void ReadMovement(FCoopSourceSpec& Spec);
	static TArray<FVector> SpawnPoints(const AEnemyWaveSpawner& Spawner);
	static FVector Spread(const AEnemyWaveSpawner& Spawner, const FVector& Location, int32 Used);
	/**
	 * @brief Install before deferred initialization so components observe frozen choices.
	 * @param World Released listen world.
	 * @param Setup Admitted S2 snapshot.
	 * @param Bindings Validated map references and services retained by the match.
	 * @return False blocks match progression.
	 */
	bool Start(UWorld& World, const FRTSCoopMatchSetup& Setup, FCoopEnemyBindings Bindings);
	void Stop();
	void BeginStep(int64 Ms, uint64 Tick);
	void EndStep();
	void Freeze(bool bFrozen);
	void ArmWatch();
	bool StartSource(FName Id, uint32 Occurrence, int64 Due);
	bool StartRail(FName Id, uint32 Occurrence, int64 Due);
	void StopSource(FName Id, uint32 Occurrence);
	void Forecourt(AActor* Unit);
	void PrepareRetreat(AActor& Unit);
	/**
	 * @brief Feed only S4 accepted executions, before the quiet check for this step.
	 * @param Seat Authoritative human owner.
	 * @param Sequence Monotonic accepted command serial for this owner.
	 * @param Ability Executed instance.
	 * @param Start Strip origin.
	 * @param End Strip endpoint.
	 */
	void Aimed(uint8 Seat, uint64 Sequence, UGlobalAbility* Ability, const FVector& Start, const FVector& End);
	const FCoopBerlinAlarm& Alarm() const;
	const FCoopPressureLedger& Pressure() const;
	const TArray<FVector>& Starts() const;
	TArray<FVector> DefenceOrigins() const;
	bool CanHarvest(AActor* Unit, AActor* Field) const;
	bool ConnectAbilities(UGlobalAbilitiesManager& Manager, uint8 Seat);
	int32 Living(FName Id) const;
	bool War() const;
	bool Quiet() const;
	bool Army(AActor* Unit, bool bRegister = false) const;
	bool Watched(AActor* Unit) const;
	bool Promote(AActor* Unit) const;
	void RecordBuilding(AActor& Building);
	void RecordMount(AActor& Turret);
	bool LocalPath(AActor& Unit, FVector Destination) const;
	bool AllowSite(FVector Point, int32 Type) const;
	const TCHAR* SiteRejection(FVector Point, int32 Type) const;
	TOptional<FBox> QuietConstructionBounds() const;
	bool Local(FVector Point) const;
	bool Order(AActor& Unit, FVector Destination, bool bAttack);
	bool ReserveDrop(AEnemyAirDrop& Drop, FEnemyAirDropUnits& Units);
	void TrackParachute(AActor& Drop, UGlobalAbility& Ability);
	void Land(UGlobalAbility* Ability, AActor* Unit);
	void EndDrop(AActor& Drop);
	bool ReserveEscort(AActor& Drop, uint8 Subtype);
	void FinishEscort(AActor& Drop, AActor* Escort);
	uint64 Strike(FName Kind, FVector Destination, UGlobalAbility* Ability = nullptr);
	void EffectEnded(uint64 Ticket);
	bool ReserveJob(UEnemyBuildingTrainerComponent& Trainer, int32 Job, const FTrainingOption& Option);
	void FinishJob(TWeakObjectPtr<UEnemyBuildingTrainerComponent> Trainer, int32 Job, AActor* Unit);
	void Clamp(int32& Points) const;
	ERTSGameDifficulty Difficulty() const;
	bool AirDelivered(AActor* Unit);
	void AirFinished();
	bool AirReleased() const;
	FVector AircraftTarget(AActor* Unit) const;
	bool BindPlaced(FName Source, AActor* Unit, const FTrainingOption& Type, ECoopIssuer Issuer);
	bool BindExternal(FName Id, AActor* Unit, const FTrainingOption& Type);
	/** @return Whether a patrol, wave or army unit may leave its orders for the relay bunker; guards at a post may not. */
	bool MayDefendRelay(AActor* Unit) const;
	/** @brief The relay is taken: patrols walk their route again, waves go on to an HQ, the army returns to its pool. */
	void ReleaseDefenders(const TArray<AActor*>& Units);
	void Perceive(uint8 Seat, UGlobalAbility* Ability, const FVector& Start, const FVector& End);
private:
	friend struct FCoopEnemyDrive;
	friend struct FCoopLoadDrive;
	friend struct FCoopBerlinEffects;
#if RTS_WITH_MAP_TESTS
	friend struct FBerlinInspection;
	friend struct FCoopSourceStopTestAccess;
#if WITH_DEV_AUTOMATION_TESTS
	friend class FCoopQuietTrainerTest;
#endif
#endif
	TWeakObjectPtr<UWorld> M_MatchWorld;
	void GroundSpawned(int32 WaveId, const TArray<AActor*>& Units, FName Source, uint64 Key);
	int32 M_EvidenceOwner = RTSPlayers::HumanPlayer;
	FCoopEnemyStats M_Stats;
	static bool ValidSources(const TArray<FCoopSourceSpec>& Sources);
	bool Spawn(UWorld& World, const FRTSCoopMatchSetup& Setup, FCoopEnemyBindings Bindings);
	FCoopEnemyBindings M_Map;
	FCoopEnemyLimits M_Limits;
	FCoopUnitClaims M_Claims;
	FCoopPressureLedger M_Pressure;
	FCoopPatrolHandoff M_Handoff;
	FCoopTrainRun M_Train;
	// Unloaded units outlive their train and can fall after the next departure.
	TMap<uint32, FCoopRailProgress> M_PriorTrains;
	TWeakObjectPtr<ASkirmishEnemyController> M_Controller;
	TMap<TPair<TWeakObjectPtr<UEnemyBuildingTrainerComponent>,int32>,uint64> M_Paid;
	TMap<FName,TSharedPtr<FCoopScriptJob>> M_Jobs;
	TMap<TWeakObjectPtr<AActor>,uint64> M_Escorts;
	TMap<TWeakObjectPtr<AActor>,TArray<uint64>> M_Drops;
	TMap<TWeakObjectPtr<UGlobalAbility>,TWeakObjectPtr<AActor>> M_Parachutes;
	TMap<TWeakObjectPtr<AActor>,int32> M_Buildings;
	TMap<uint8,uint64> M_Aimed;
	TMap<uint8,TPair<TWeakObjectPtr<UGlobalAbilitiesManager>,FDelegateHandle>> M_Listeners;
	TMap<uint64,TPair<TWeakObjectPtr<UGlobalAbility>,FDelegateHandle>> M_Effects;
	TMap<uint64,int64> M_ColdEnds;
	void TrackEffect(uint64 Ticket, UGlobalAbility* Ability);
	void ReviewEffects();
	void DisconnectAbilities();
	TArray<TWeakObjectPtr<AActor>> M_Runners;
	// Follow individuals because a casualty alone can move a squad's centre.
	TMap<TWeakObjectPtr<AActor>, FCoopRunnerProgress> M_Progress;
	bool RunningSurvivor(AActor& Unit, int64 First);
	/**
	 * @brief Check individual starts after loading and keep the delayed spawn move from undoing placement.
	 * @param Unit A newly claimed unit.
	 * @param bDelivered Only a spawned wave can have the shared spawner's delayed move.
	 */
	void PreparePatrol(AActor* Unit, bool bDelivered);
	void PlacePatrol(class ASquadController* Squad);
	TArray<FTrainingOption> M_Opening;
	FRandomStream M_Random;
	uint32 M_Seed = 0;
	uint64 M_Tick = 0;
	int64 M_Now = 0;
	int64 M_NextTrainingNotice = 0;
	int64 M_NextReview = 0;
	TArray<uint64> M_ReviewKeys;
	TArray<TSharedPtr<FCoopRouteWork>> M_Routes;
	TSet<uint64> M_Routing;
	// Drained by the mission effects, which own the minimap markers.
	TArray<FCoopDeparture> M_Departures;
	void RecordDeparture(const FCoopSourceSpec& Spec, const TArray<uint64>& Tickets, uint8 Seat);
	TSharedPtr<struct FCoopWavePath> M_WavePath;
	bool bM_IssuingMoves = false;
	TArray<TWeakObjectPtr<AActor>> M_FirstMoves;
	bool AdvanceFirstMove();
	void AdvanceRoute();
	void IssueFormation(const TArray<uint64>& Tickets, uint8 Seat, TArray<FVector> RoutePoints);
	int64 M_LastPlane = -1;
	bool bM_Frozen = false;
	uint64 M_GroundTick = MAX_uint64;
	bool bM_Running = false;
	bool bM_Filmed = false;
	bool bM_ScriptsWaiting = false;
	bool GetIsValidController() const;
	bool Configure(ASkirmishEnemyController& Controller);
	void Opening(ASkirmishEnemyController& Controller);
	void BuyOpening();
	void Raise(FCoopDiscoveryFact Evidence);
	void PollRunners();
	void CheckPatrols();
	/**
	 * @brief Sends units to a seat's HQ, or on patrol without a seat.
	 * @param Tickets Claims of the units that go together.
	 * @param Seat Target seat; 0 patrols.
	 * @param bResume The units are already on their way, so points behind them are left out.
	 */
	void Dispatch(const TArray<uint64>& Tickets, uint8 Seat, bool bResume = false);
	/** @return Whether an idle unit only waits for its column at a waypoint; the column moves on by itself. */
	bool IsWaitingForColumn(const AActor& Unit) const;
	void Review(uint64 Ticket);
	void Retire(uint64 Ticket);
	void Transfer(uint64 Ticket);
	void Quarantine(uint64 Ticket);
	void Handoff();
	void Detach(AActor& Actor) const;
	void Recall(AActor& Actor) const;
	uint8 Sector(FVector Point) const;
	void Schedule();
	bool Resolve(FCoopScriptJob& Job);
	bool Gather(FCoopScriptJob& Job);
	/** @return Whether a battalion may gather: the first one, or the one before it is destroyed. */
	bool GetIsNextBattalionDue(FCoopScriptJob& Job);
	void Reserve(FCoopScriptJob& Job);
	bool BatchReady(const FCoopScriptJob& Job) const;
	void Launch(FCoopScriptJob& Job);
	void Finish(FCoopScriptJob& Job);
	void Advance(FCoopScriptJob& Job);
	void Ground(FCoopScriptJob& Job, uint8 Owner);
	void SpawnGround(FCoopScriptJob& Job, uint64 Key);
	void ReleaseBatch(FCoopScriptJob& Job);
	void Delivered(FName Id, uint64 Key, AActor* Unit);
	void Air(FCoopScriptJob& Job);
	void Sortie(FCoopScriptJob& Job);
	/** @return Whether the runway's aircraft class is loaded; starts streaming it and delays the job if not. */
	bool GetIsAircraftClassLoaded(class AEnemyRunwaySortieBase& Base, FCoopScriptJob& Job);
	void Muster(FCoopScriptJob& Job, uint64 Key);
	void Rail(FCoopScriptJob& Job);
	void TrainStep();
	void PublishRail();
	void Route(uint64 Key);
	// Attackers by ticket: where each last stood and since when.
	TMap<uint64, FCoopStandstill> M_Standstill;
	/** @return Whether an attacker holds an order but has neither moved nor fought for so long that it needs a new one. */
	bool StandsStill(uint64 Key, AActor& Unit);
	/**
	 * @brief Gets a unit going that stopped on its way: it attacks the HQ when it stands before it, else it is sent on.
	 * @param Key Its ticket.
	 * @param Seat The player it attacks.
	 */
	void SendOn(uint64 Key, uint8 Seat);
	bool AttackHQ(uint64 Key, AActor& Unit, uint8 Seat);
	/** @brief One soldier on ground without a way out keeps the order of the whole squad from ever ending. */
	void FreeSoldiers(class ASquadController& Squad, const FVector& Goal) const;
	/** @brief Moves a tank out of a dead end or past what holds it, before it is sent on. */
	void FreeTank(class ATankMaster& Tank, uint64 Key, uint8 Seat, int32 Try);
};
