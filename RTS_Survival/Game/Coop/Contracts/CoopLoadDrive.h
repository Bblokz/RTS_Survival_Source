#pragma once

#include "CoopFixture.h"

#if RTS_WITH_MAP_TESTS
/** @brief Supply a small-map battlefield to the same Soviet policy and transport used in Berlin. */
struct FCoopLoadDrive : TSharedFromThis<FCoopLoadDrive>
{
	static constexpr uint32 Muster = 30000;
	static constexpr double Rear = -3100.;
	static constexpr double Flank = 5200.;
	/**
	 * @brief Lets a person play the battle with -NetSmokePlay instead of measuring it.
	 * @return Whether cameras and both armies are left to the players.
	 */
	static bool Played();
	static uint32 War();
	static uint32 Duration();
	/** @brief Keep the opposing policy active for the whole measured interval after both armies assemble.
	 * @param Context Host match owning the policy.
	 * @param Fixture Supplies the two real HQ actors and site.
	 * @param Time Simulation milliseconds since the arrival columns spawned.
	 * @return False when the fixture cannot be constructed or the policy faults.
	 */
	bool Step(FCoopMatchContext& Context, FCoopFixture& Fixture, uint32 Time);
	void Sample(FCoopMatchContext& Context);
private:
	int32 M_Requested = 0;
	bool bM_TrainingSubmitted[2] = {};
	uint32 M_TrainingRefusals[2] = {};
	uint32 M_NextDeploy[2] = {};
	TArray<TWeakObjectPtr<AActor>> M_Force[2];
	TWeakObjectPtr<AActor> M_Bases[2];
	FVector M_Anchor = FVector::ZeroVector;
	FVector M_Home = FVector::ZeroVector;
	uint32 M_NextSpawn = 3000;
	uint32 M_NextTrack = 0;
	uint32 M_NextSample = 0;
	uint32 M_WarStart = 0;
	uint32 M_NextOrder = Muster;
	int32 M_NextUnit = 0;
	TArray<TWeakObjectPtr<AActor>> M_Stand;
	void BeginStand(FCoopMatchContext& Context);
	void Stand(UWorld& World);
	bool bM_Settled = false;
	bool bM_End = false;
	void SubmitProduction(FCoopMatchContext& Context, uint32 Time);
	void March(UWorld& World, uint32 Time);
	void SampleCombat(FCoopMatchContext& Context) const;
	int32 M_Dispatches[2] = {};
	bool bM_Camera = false;
	bool bM_Stopped = false;
	FString M_Error;
	bool Reinforce(UWorld& World);
	int32 M_NextSite[2] = {};
	/** @brief Avoid repeatedly submitting an invalid footprint near a map edge.
	 * @param World Host world with navigation and map bounds.
	 * @param Truck Producing HQ whose own collision is excluded.
	 * @param Seat Determines flank and retry cursor.
	 * @param OutPoint Terrain location for the normal placement request.
	 * @return True for an available footprint.
	 */
	bool FindSite(UWorld& World, class ANomadicVehicle& Truck, int32 Seat, FVector& OutPoint);
	bool Train(UWorld& World, int32 Seat, bool bDeploy);
	bool StartWar(FCoopMatchContext& Context);
	void Bind(FCoopEnemyBindings& Map);
	FCoopDispatch Wave(int32 Number) const;
	void Count(uint8 Seat) const;
};
#endif
