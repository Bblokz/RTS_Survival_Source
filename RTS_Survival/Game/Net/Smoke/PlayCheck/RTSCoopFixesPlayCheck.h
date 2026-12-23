#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSCoopFixesPlayCheck.generated.h"

class ACPPController;
class ANomadicVehicle;

/**
 * @brief Run with -NetSmokeCoopFixes on both peers. Photographs the opening film, the outlines and a pause from each
 * side, and gives orders during both pauses. Pictures and RTS_NET_SMOKE FIXES lines are the evidence.
 */
UCLASS()
class URTSCoopFixesPlayCheck : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

#if RTS_WITH_MAP_TESTS
private:
	// Real time: the match clock stands still during the pauses this check makes.
	double M_Released = 0;
	double M_Free = 0;
	double M_NextPicture = 0;
	int32 M_Step = 0;
	int32 M_Picture = 0;
	bool bM_Host = false;
	uint8 M_Player = 0;
	TWeakObjectPtr<AActor> M_Outlined;
	// Orders are answered over the line, so each placing step waits for the answer to the one before it.
	enum class EPlacing : uint8 { None, Barrier, Truck };
	EPlacing M_Placing = EPlacing::None;
	int32 M_Spot = 0;
	int32 M_Tries = 0;
	int32 M_LinesBefore = 0;
	double M_NextTry = 0;
	bool bM_Solo = false;
	bool bM_Voted = false;
	// The film votes the last lobby picture showed, and when a changed line has been drawn.
	int32 M_LobbyVotes = INDEX_NONE;
	double M_LobbyPictureAt = 0;

	void PhotographOpening(const ACPPController& Controller, double Now);
	/** @brief Without a match: starts the mission and photographs its opening, to lay beside the co-op one. */
	void RunSolo(ACPPController& Controller, double Now);
	/** @brief With -FixesOneSkips only the guest asks to skip, so the host's screen must say so. */
	void VoteAlone(double Now);
	/** @brief Take one picture of the lobby for each combination of film votes. */
	void PhotographLobby(const UWorld& World, double Now);
	void RunSteps(UWorld& World, ACPPController& Controller, double Now);
	void Act(UWorld& World, ACPPController& Controller, int32 Step);
	void SpawnTrucks(UWorld& World);
	void FindOutlined(UWorld& World, ACPPController& Controller, int32 Kind);
	void ShowOutline(UWorld& World, ACPPController& Controller, int32 Kind) const;
	void Place(UWorld& World, ACPPController& Controller, double Now);
	void Barrier(UWorld& World, ACPPController& Controller);
	void Expand(UWorld& World, ACPPController& Controller);
	int32 Lines(UWorld& World, uint8 Player) const;
	AActor* Site(UWorld& World) const;
	void Report(UWorld& World, const TCHAR* Moment) const;
	ANomadicVehicle* Truck(UWorld& World, uint8 Player) const;
	void Picture(const TCHAR* Name) const;
#endif
};
