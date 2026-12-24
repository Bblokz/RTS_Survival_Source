#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "CoopArrivalDirector.generated.h"

class ACPPResourceMaster;
class ANomadicVehicle;

UENUM()
enum class EBerlinArrivalUnit : uint8
{
	HQ, IIIJ, IIICommander, Wespe, IVF1, IVCommander, Harvester, Scavengers, PaK38, Mortar, Siege
};

/** @brief Author one ordered column list per doctrine, with the Italian fallback shared. */
UCLASS()
class UCoopBerlinArrival final : public UDataAsset
{
	GENERATED_BODY()
public:
	UCoopBerlinArrival();
	UPROPERTY(EditAnywhere)
	TMap<EBerlinArrivalUnit, TSoftClassPtr<AActor>> Classes;
	UPROPERTY(EditAnywhere)
	TArray<EBerlinArrivalUnit> Strike;
	UPROPERTY(EditAnywhere)
	TArray<EBerlinArrivalUnit> Other;

	const TArray<EBerlinArrivalUnit>& PicksFor(ERTSFaction Faction) const;
	bool Ready() const;
	static TArray<EBerlinArrivalUnit> Reviewed(bool bStrike);
	static FString SiegePath();
};

enum class ECoopHQPhase : uint8
{
	Pending, Registered, Deploying, Ready, Mobile, Destroyed
};

struct FCoopStartArea
{
	bool Read(AActor& Start, AActor& Field);
	FTransform Camera;
	FTransform Headquarters;
	FTransform Alternate;
	FTransform Entry[3];
	FTransform Line[3];
	TWeakObjectPtr<ACPPResourceMaster> Resources[2];
	// Maps of players can have too few crystals: a harvester without one waits for an order.
	bool bMayLackResources = false;
	// On maps of players a start can have too little room: then units also arrive where they cannot drive.
	bool bAcceptsAnyGround = false;
};

struct FCoopOpeningSlot
{
	EBerlinArrivalUnit Unit = EBerlinArrivalUnit::HQ;
	FTransform Spawn;
	FTransform Alternate;
	FTransform Goal;
	int64 Due = 0;
	TWeakObjectPtr<AActor> Actor;
	int32 FieldSlot = INDEX_NONE;
	bool bIssued = false;
	bool bOrdered = false;
};

/** What each player gets once the headquarters stands. */
struct FCoopOpeningResources
{
	int32 Radixite = 600;
	int32 Metal = 200;
	int32 Parts = 100;
};

struct FCoopOpening
{
	uint8 Owner = 0;
	ECoopHQPhase Phase = ECoopHQPhase::Pending;
	FCoopStartArea Area;
	TWeakObjectPtr<ANomadicVehicle> Base;
	TArray<FCoopOpeningSlot> Slots;
	bool bGranted = false;
	bool bFinishedColumns = false;
	bool ClaimGrant();
	bool Settled() const;
	static constexpr int32 Radixite = FCoopOpeningResources().Radixite;
	static constexpr int32 Metal = FCoopOpeningResources().Metal;
	static constexpr int32 Parts = FCoopOpeningResources().Parts;
};

/** @brief Keep both deployments on the released host across channel replacement. */
class FCoopArrivalDirector
{
public:
	/** @brief Validate both starts before issuing either column.
	 * @param World Released match world.
	 * @param Data Retained preload.
	 * @param Areas Frozen start assignments in owner order.
	 * @param Now Simulation milliseconds.
	 * @return False aborts setup.
	 */
	bool Start(UWorld& World, const UCoopBerlinArrival& Data, TConstArrayView<FCoopStartArea> Areas, int64 Now);
	/**
	 * @brief Places the headquarters and the columns of one player on the navmesh.
	 * @return False when one of the places has no navmesh nearby; the area does not suit the arrival then.
	 */
	static bool MakeSlots(UWorld& World, const UCoopBerlinArrival& Data, const FCoopStartArea& Area, ERTSFaction Faction,
	                      int64 Start, TArray<FCoopOpeningSlot>& OutSlots);
	bool Step(int64 Now);
	FVector HQ(uint8 Owner) const;
	uint8 AliveMask() const;
	uint8 DeployedMask() const;
	bool OpeningReady() const;
	const FCoopOpening* Seat(uint8 Owner) const;
	TFunction<void(uint8, ECoopHQPhase)> HQChanged;
	FString Failure;
	// Set it before Start; Berlin keeps the default.
	FCoopOpeningResources Resources;
#if RTS_WITH_MAP_TESTS
	bool bDelayFirstBase = false;
#endif

private:
	TWeakObjectPtr<UWorld> M_World;
	TWeakObjectPtr<const UCoopBerlinArrival> M_Data;
	FCoopOpening M_Seats[2];
	int64 M_Start = 0;
	bool bM_Busy = false;
	bool AdvanceColumns(FCoopOpening& Job, int64 Now);
	bool Prepare(FCoopOpening& Job, ERTSFaction Faction) const;
	bool Spawn(FCoopOpening& Job, FCoopOpeningSlot& Slot, int64 Now) const;
	bool Deploy(FCoopOpening& Job, int64 Now) const;
	bool Order(FCoopOpening& Job, FCoopOpeningSlot& Slot, int64 Now) const;
	void Change(FCoopOpening& Job, ECoopHQPhase Phase) const;
	bool Grant(FCoopOpening& Job) const;
};
