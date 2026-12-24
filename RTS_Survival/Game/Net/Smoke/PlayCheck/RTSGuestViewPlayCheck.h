#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSGuestViewPlayCheck.generated.h"

#if RTS_WITH_MAP_TESTS
enum class ETankSubtype : uint8;
enum class ESquadSubtype : uint8;
enum class ENomadicSubtype : uint8;
enum class EBuildingExpansionType : uint8;
enum class ERTSNetLookField : uint8;
struct FTrainingOption;
struct FStreamableHandle;

enum class EGuestFixture : uint8
{
	Train, Swap, Light, Panther, Assault, NewLight, NewPanther, NewAssault,
	Trench, Scout, Heavy, Rockets, Glider, Pit, Barracks, Refinery, Converter,
	Harvester, Crew, Infantry, Builders, Cannon, Magazine, Ambusher, Bait, SpareRack, SpareMagazine,
	Site, Tower, Splitter, Laser, Dropship, Shrapnel, Bottle, Crane
};

/** @brief Keep each seat independent so a refused order never suppresses the other player's attempt. */
struct FGuestViewSeat
{
	using EUnit = EGuestFixture;
	uint8 Player = 0;
	TMap<EUnit, TWeakObjectPtr<AActor>> Units;
	TMap<EUnit, float> ReadyAt;
	// Null means still waiting. Only a terminal result advances the shared row.
	const TCHAR* Result = nullptr;
	const TCHAR* Waiting = TEXT("spawn_timeout");
	int32 Stage = 0;
	float Next = 0;
	int32 Before = 0;
	TArray<uint8> InitialRack;
	TSharedPtr<FStreamableHandle> Load;
	bool bSawSwapBar = false;
	bool bClickedSite = false;
	bool bClickedRally = false;
	float FirstLook = 0;
	float SeenAt = 0;
	TSet<TWeakObjectPtr<AActor>> OldTrucks;
	TSet<TWeakObjectPtr<AActor>> KnownTanks;

	void Advance(UWorld& World, int32 Row);
	void ResetRow();
	/**
	 * @brief Use the host's own representation to distinguish a request from a visible state change.
	 * @param Actor Subject of the row.
	 * @param Field State compared by the product.
	 * @return Empty if the subject has no reader for that field.
	 */
	static TArray<uint8> Look(const AActor& Actor, ERTSNetLookField Field);
	AActor* Live(EUnit Key) const;
	/**
	 * @brief Keep the formation close enough for vision while allowing for blocked streets.
	 * @param World Match navigation world.
	 * @param Key Fixture whose grid cell to project.
	 * @param Out Usable spot on success.
	 * @return False when no cell can be used.
	 */
	bool Ground(UWorld& World, EUnit Key, FVector& Out) const;
	void Remember(EUnit Key, AActor* Actor);
	bool Failed(EUnit Key) const;
	void Finish(bool bAccepted, const TCHAR* Reason);
	/**
	 * @brief Give the callback and the guest roster time to establish ownership before any one-shot cue.
	 * @param World Match authority.
	 * @param Key Stable slot across ticks, independent of the current row.
	 * @param Option Unit to request from this seat's loadout.
	 * @return True only for a living, settled fixture.
	 */
	bool Begin(UWorld& World, EUnit Key, const FTrainingOption& Option);
	bool Tank(UWorld& World, EUnit Key, ETankSubtype Type);
	bool Squad(UWorld& World, EUnit Key, ESquadSubtype Type);
	bool Expansion(UWorld& World, EUnit Key, EBuildingExpansionType Type);
	bool Deploy(UWorld& World, EUnit Key, ENomadicSubtype Type);

	void Train(UWorld& World);
	void Swap(UWorld& World);
	void Research(UWorld& World);
	void Trench(UWorld& World);
	void Flare(UWorld& World);
	void Grenades(UWorld& World);
	void Airburst(UWorld& World);
	void Rockets(UWorld& World);
	void Glider(UWorld& World);
	void Sell(UWorld& World);
	void Mortar(UWorld& World);
	void Power(UWorld& World);
	void Income(UWorld& World);
	void Harvest(UWorld& World);
	void TeamWeapon(UWorld& World);
	void Bars(UWorld& World);
	void Reload(UWorld& World);
	void Experience(UWorld& World);
	void Ammo(UWorld& World);
	void Converter(UWorld& World);
	void Voice(UWorld& World, bool bStress);
	void Ambush(UWorld& World);
	void HoldFire(UWorld& World) const;
	void Placement(UWorld& World);
	void Rally(UWorld& World);
	/** @brief Leave time for the effect to play before the row ends. */
	void Watch(UWorld& World);
	/** @return True once that time has passed; the row is then finished. */
	bool Watched(UWorld& World);
	void Promotion(UWorld& World);
	void CalledBack(UWorld& World);
	/**
	 * @brief Spawn a unit that no training option leads to.
	 * @param World Match authority.
	 * @param Key Slot of the fixture.
	 * @param Path Blueprint class to load.
	 * @return True once it has settled; it may have died.
	 */
	bool Made(UWorld& World, EUnit Key, const FSoftObjectPath& Path);
	void Splitter(UWorld& World);
	void PiercingLaser(UWorld& World);
	void Dropship(UWorld& World);
	void Shrapnel(UWorld& World);
	void Bottle(UWorld& World);
	void CraneDeath(UWorld& World);
	/** @brief The guest's own machine has to click, so it watches for the truck of the placement row. */
	void GuestClicks(UWorld& World);
	/** @brief The guest's panel only shows the reload and experience bars of the unit that is selected there. */
	void SelectTank(UWorld& World, bool bOnlyRemember);
	/** @brief A unit that has just arrived is not in this machine's sight picture yet and refuses to be selected. */
	static bool Select(UWorld& World, AActor& Unit);
	/**
	 * @brief Runs on the machine of this player: the real preview stands on the spot while the order travels.
	 * @param World World of that machine.
	 * @param Truck Truck to turn into a building.
	 * @return Null when the click became an order, else the step that failed.
	 */
	const TCHAR* ClickSite(UWorld& World, class ANomadicVehicle& Truck);
	/** @brief Send the farthest resource field as the rally target, as a click on it does. */
	void ClickRally(UWorld& World);
};
#endif

/** @brief Run with -NetSmokeGuestView on both peers. compare_guest_view.py checks the product logs. */
UCLASS()
class URTSGuestViewPlayCheck : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

#if RTS_WITH_MAP_TESTS
	FGuestViewSeat& Seat(uint8 Player);
	/** @return Whether this run was started with -NetSmokeGuestView. */
	static bool GetIsAsked();
	/**
	 * @brief The Berlin case calls this every frame of its last step before the rejoin, so the rows neither disturb
	 * its own steps nor lose their one-shot cues while the guest is away.
	 * @return Whether every row has been tried.
	 */
	bool RunAndGetIsDone();

private:
	FGuestViewSeat M_Host;
	FGuestViewSeat M_Guest;
	int32 M_Row = 1;
	int32 M_Passed = 0;
	float M_Elapsed = 0;
	float M_Start = 0;
	bool bM_Started = false;
	bool bM_Done = false;
	bool bM_Released = false;

	void RunRow(UWorld& World);
#endif
};
