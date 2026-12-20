#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "../Map/CoopBerlinBindings.h"
#include "../Enemy/Policy/CoopEnemyPolicy.h"
#include "../Missions/Host/CoopMissionSession.h"
#include "../Players/CoopPlayers.h"

struct FRTSCoopMatchSetup;
struct FCoopFixture;

/** @brief Retain host services across link replacement. Replicas allocate only local presentation state. */
struct FCoopMatchContext final : ICoopMissionServices
{
	explicit FCoopMatchContext(FRTSMatchStart& InStart) : Start(InStart)
	{
	}
	FRTSMatchStart& Start;
	TSharedPtr<FCoopBerlinGate> Berlin;
	TSharedPtr<FCoopEnemyPolicy> Enemy;
	TSharedPtr<FCoopFixture> Fixture;
	FCoopPlayers Players;
	FCoopMissionSession Missions;
	FBerlinMissionFrame Next;
	FCoopMissionPicture Picture;
	TWeakObjectPtr<ACoopMissionManager> Manager;
	TWeakObjectPtr<UCoopMissionView> View;
	TWeakObjectPtr<class UCoopBerlinHud> BerlinHud;
	TArray<uint8> PendingBay;
	FString Error;
	uint64 Accepted = 0;
	uint32 Now = 0;
	uint32 LastSample = 0;
	uint32 SampleTime = 0;
	TArray<TWeakObjectPtr<AActor>> Fleeing;
	TWeakObjectPtr<AActor> FilmSubject;
	int64 FilmStamp = 0;
	uint64 AircraftAddress = 0;
	void RefreshSubjects();
	uint32 Homes[2] = {};
	bool bFinished = false;
	bool bArriving = true;
	bool bRepair = false;
	bool bInitialized = false;
	bool bFrozen = false;
	TMap<FName,FCoopRecipe> Recipes;
	TMap<TWeakObjectPtr<AActor>,uint64> Targets;
	TArray<FBerlinRunner> Runners;
	TMap<uint32,FBerlinRailProgress> Rail;
	TSet<uint32> ChangedRail;
	uint8 Ended = 0;
	uint8 ForgeSight = 0;
	uint8 Alarm = 0;
	uint8 Phase = 0;
	FName RailSource;
	FName Patrol[3];

	static TSharedPtr<FCoopMatchContext> Install(FRTSMatchStart& Match, UWorld& World);
	static bool Handles(ERTSControl Kind);
	static bool Validate(UWorld& World, FCoopBerlinGate& Gate);
	static bool CheckSources(ACoopBerlinBindings& Root, FCoopBerlinGate& Gate);
	bool Release(UWorld& World, const FRTSCoopMatchSetup& Setup);
	bool BindBerlin(UWorld& World, const FRTSCoopMatchSetup& Setup);
	/**
	 * @brief Install host-only effects after the enemy bridge registers objective identities.
	 * @param Root Validated actor links.
	 * @param Setup Frozen difficulty selection.
	 * @return False when release or event binding fails.
	 */
	bool ReleaseMissions(const ACoopBerlinBindings& Root, const FRTSCoopMatchSetup& Setup);
	bool StartEnemy(ACoopBerlinBindings& Root, const FRTSCoopMatchSetup& Setup);
	bool ConfigureSources(ACoopBerlinBindings& Root, const FRTSCoopMatchSetup& Setup, FCoopEnemyBindings& Map);
	void BindProgress(FCoopEnemyBindings& Map);
	/**
	 * @brief Keep strategic targeting tied to economic seats even when the physical starts swap.
	 * @param Map Callbacks retained for the host policy lifetime.
	 * @param Setup Frozen seat-to-start assignment.
	 */
	void BindCallbacks(FCoopEnemyBindings& Map, const FRTSCoopMatchSetup& Setup);
	void BindPlayers();
	void Begin();
	void Freeze();
	bool Step();
	bool Advance(CoopMissionWire::FParts& Batch);
	bool Sample();
	bool ReadPicture();
	void PresentPicture();
	bool Apply(const FRTSNetWorldRecord& Record);
	bool Read(ECoopRead Status);
	bool Receive(ERTSControl Kind, FRTSStartWire& Body);
	void Vote(FCoopFilmVote Ballot);
	const FCoopMissionJournal* Journal() const;
	TArray<uint8> Snapshot();
	bool Restore(const TArray<uint8>& Bytes);
	bool ApplyBay();
	void Shutdown();

	virtual void Deploy(uint32 Owner, uint32 Stamp) override;
	virtual void RequestFilm(uint32 Cue, EBerlinStage Cause, uint32 Stamp) override;
	virtual void ArmWatch(uint32 Stamp) override;
	virtual void StartSource(uint32 Source, uint32 Occurrence, uint32 Stamp) override;
	virtual void StopSource(uint32 Source, uint32 Occurrence, uint32 Stamp) override;
	virtual void StartRail(uint32 Occurrence, uint32 Stamp) override;
	virtual void StopMatch(ECoopResult Reason, uint32 Stamp) override;
};
