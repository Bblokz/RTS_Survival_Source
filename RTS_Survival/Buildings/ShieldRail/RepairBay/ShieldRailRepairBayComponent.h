// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBay.h"
#include "ShieldRailRepairCycle.h"
#include "ShieldRailRepairHold.h"
#include "ShieldRailRepairPath.h"
#include "ShieldRailRepairRig.h"
#include "ShieldRailRepairBayComponent.generated.h"

class ABuildingExpansion;
class ATankMaster;
class ATrackedTankMaster;

/** What a vehicle that belongs to the bay is doing, before the rings take it. */
enum class EShieldRailRepairGuest : uint8
{
	// Its turn: on its way to the place before the bay.
	Coming,
	// Beside the way in, until the bay is free.
	Waiting,
	// Too large for the rings: repaired where it stands.
	Outside
};

/** @brief One vehicle that is on its way to the bay or waits for it. */
struct FShieldRailRepairGuest
{
	TWeakObjectPtr<ATrackedTankMaster> Vehicle;
	FShieldRailRepairHull Hull;
	// Where the bay sent it, and the number of that order. A later one means that somebody else gave it an order.
	FVector Goal = FVector::ZeroVector;
	FVector PlaceInBay = FVector::ZeroVector;
	uint64 MoveSerial = 0;
	double SentAt = 0.0;
	EShieldRailRepairGuest Role = EShieldRailRepairGuest::Waiting;
	bool bWasSent = false;
	// Since when, and from where, it follows an order that the bay did not give; negative: it does not.
	double DetourSince = -1.0;
	// When, where and how it stood when it last got on.
	double ProgressAt = 0.0;
	FTransform ProgressPose;
	FVector DetourFrom = FVector::ZeroVector;
	bool bIsThere = false;
};

/**
 * @brief The repair bay "Roll-over rings" of the HQ of a Shield rail base. A damaged vehicle drives up to the place before the
 * bay, the bay reverses it in, two rings roll it on its side while men weld, and it drives out repaired. One at a time; the
 * others wait clear of the track. A vehicle too large for the rings is repaired where it stands before the bay.
 *
 * The bay moves a vehicle only through FShieldRailRepairHold, and gives it back in two ways: driven out level, or all at once
 * when the bay itself is gone. Belongs on the Blueprint of the bay; it does nothing on the clients of a networked match.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UShieldRailRepairBayComponent : public UActorComponent, public IShieldRailHQBay
{
	GENERATED_BODY()

public:
	UShieldRailRepairBayComponent();

	// IShieldRailHQBay
	virtual bool GetCanServe(const AActor& Unit) const override;
	virtual bool OrderInto(AActor& Unit) override;
	virtual void Release(AActor& Unit) override;
	virtual FText GetRefusal(const AActor& Unit) const override;
	virtual bool GetIsWorking() const override;

	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** @return The vehicle in the rings, or on its way in or out; null without one. */
	ATrackedTankMaster* GetVehicleInside() const { return M_Hold.GetVehicle(); }
	const FShieldRailRepairCycle& GetCycle() const { return M_Cycle; }
	const FShieldRailRepairRig& GetRig() const { return M_Rig; }
	int32 GetGuestCount() const { return M_Guests.Num(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	FShieldRailRepairHold M_Hold;
	FShieldRailRepairCycle M_Cycle;
	FShieldRailRepairPath M_Path;
	FShieldRailRepairRig M_Rig;
	// In the order in which they came.
	TArray<FShieldRailRepairGuest> M_Guests;
	// Vehicles that got another order do not come back by themselves before this time.
	TMap<TWeakObjectPtr<ATrackedTankMaster>, double> M_LeftAlone;

	// The bay lines the vehicle up before it reverses in: from where, and how far that is, 0 to 1.
	FTransform M_AlignFrom;
	double M_AlignShare = 0.0;
	double M_AlignSeconds = 1.0;

	// The order that waits for the vehicle in the rings; another one means it has to leave.
	bool bM_HasOwnOrder = false;

	double M_NextLook = 0.0;
	double M_NextSearch = 0.0;
	double M_HealedSeconds = 0.0;
	double M_LastGain = 0.0;
	double M_LaneBlockedSince = -1.0;
	float M_LastHealth = 0.f;

	ABuildingExpansion* GetBuilding() const;
	bool GetIsReady() const;
	double GetNow() const;
	/** @return A place in the axes of the bay as a place in the world. */
	FVector ToWorld(const FVector& InBay) const;
	FVector ToBay(const FVector& World) const;

	/** Swaps the mesh of the building at rest for the one with its moving parts. */
	void Raise();
	void ShowPose();

	bool GetIsOwnVehicle(const AActor& Unit) const;
	void LookAfterGuests();
	/** @return False when the guest does not belong to the bay any more. */
	bool LookAfterGuest(FShieldRailRepairGuest& Guest);
	/** Whether the vehicle still follows the order of the bay, or has ended it at the right place. */
	bool GetFollowsOrder(FShieldRailRepairGuest& Guest);
	/** @return Whether it still gets on: a slow tank from far away needs minutes, one that is stuck must not keep the bay. */
	bool GetIsGettingOn(FShieldRailRepairGuest& Guest) const;
	/** @return Whether a move that the bay did not order can still be the game making way for another vehicle. */
	bool GetIsShortDetour(FShieldRailRepairGuest& Guest) const;
	/** @return Whether a guest without an order stands where it should; sends it again when it was pushed aside. */
	bool GetStandsReady(FShieldRailRepairGuest& Guest);
	void SendGuest(FShieldRailRepairGuest& Guest, const FVector& PlaceInBay);
	void CallNextGuest();
	void SearchDamagedVehicles();
	bool GetMayComeByItself(ATrackedTankMaster& Vehicle) const;
	void LeaveAlone(ATrackedTankMaster& Vehicle);
	void RepairOutside(float Seconds);

	/** @return Whether nothing stands on the way between the plate and X; own idle vehicles there are sent aside. */
	bool GetIsWayFree(double ToX, const ATrackedTankMaster& For);
	bool TryTakeIn(FShieldRailRepairGuest& Guest);
	/** The order that waits while the vehicle is in the bay: away from the way in. */
	void OrderHome(ATrackedTankMaster& Vehicle);
	void Serve(float Seconds);
	/** @return Whether the vehicle got another order while the bay held it. */
	bool GetHasOtherOrder() const;
	/** Lets the health rise while the men weld. @return Whether they are done. */
	bool Weld(float Seconds);
	void AlignVehicle(float Seconds);
	void GiveBack(const FTransform& Place);
	/** Out at once, on free ground before the bay: the bay is no longer there to do it slowly. */
	void FreeAtOnce();
	/** @return Level on the ground beyond the track, nose outwards. */
	FTransform GetPlaceOutside(double Ahead, double Beside) const;
	bool GetIsPlaceFree(const FTransform& Place) const;
	/** @param bIsBesideWay For a wreck, which may not block the way in. */
	FTransform FindFreePlace(bool bIsBesideWay) const;
	void WatchVehicle(ATrackedTankMaster& Vehicle, bool bIsWatched);

	void OnBuildingDies();
	void OnHeldVehicleDies();
};
