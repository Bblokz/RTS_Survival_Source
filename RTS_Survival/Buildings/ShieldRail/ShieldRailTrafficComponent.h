// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "ShieldRailCar.h"
#include "Roundhouse/ShieldRailTrainRightOfWay.h"
#include "ShieldRailMeetings.h"

#include "ShieldRailTrafficComponent.generated.h"

class AShieldRailBase;
class AShieldRailTrain;
class UShieldRailSettings;

/** @brief A car with what it is told to do. */
USTRUCT()
struct FShieldRailDriver
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<AShieldRailCar> Car;

	// Where it has to be, on the ground; the track is looked up when it drives.
	FVector Goal = FVector::ZeroVector;
	bool bHasGoal = false;
	// The goal comes from a player: guard mode leaves it alone.
	bool bIsOrdered = false;
	// Still in the hall of the HQ: it waits for the doors and does not shoot.
	bool bIsLeavingShed = false;
	// A cart whose goal is in the hall of the HQ.
	bool bIsEnteringShed = false;
	// A cart that is being loaded or emptied: it makes way for nobody.
	bool bIsBusy = false;
	// A cart that stands on open track for its work: when it is not busy it drives off for a car that has no other way.
	bool bMayGoAside = false;
	double HeldSeconds = 0.0;
	// Drives through others for a moment, because no jam may last.
	double PassSeconds = 0.0;
	// Of the track its route was made on.
	int32 RouteRevision = INDEX_NONE;
	// It makes way for the other car, on a passing track or somewhere else off that one's way; its goal has to wait.
	bool bIsWaiting = false;
	TWeakObjectPtr<AShieldRailCar> WaitsFor;
	// How long it has waited for others since it last reached a goal: who waited longest goes first.
	double KeptSeconds = 0.0;
	FVector WaitingPlace = FVector::ZeroVector;
	double WaitSeconds = 0.0;
	// A gun that left its post for this car, which had no other way: it gets no post until that one is past the old place.
	TWeakObjectPtr<AShieldRailCar> MadeWayFor;
	FVector LeftPlace = FVector::ZeroVector;
	double AsideSeconds = 0.0;
	// It is out of the way of the armoured train, or on its way there; its goal has to wait.
	bool bMakesWayForTrain = false;
	// It stands until the train is by.
	bool bIsHeldByTrain = false;
	double TrainSeconds = 0.0;
	// It stands before a crossing that a supply train has.
	bool bIsHeldBySupplyTrain = false;
};

/**
 * @brief Drives the cranes and gun cars of a rail base. The same for the AI and a player:
 * - the crane goes to what is being built and speeds it up; a lost one comes back for free after a while;
 * - guns spread over the track, move to the side where enemies are, and follow orders before that;
 * - two cars that would meet head-on are seen long before: one waits on a passing bay or on other track, see
 *   ShieldRailMeetings, and drives on afterwards. Without such a place they swap their goals or one makes way.
 * Buying a gun car is up to the caller: pay first, then call AddGunCar.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailTrafficComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShieldRailTrafficComponent();

	int32 GetGunCarCount() const;
	/** @return How many gun cars the track has room for. */
	int32 GetGunCarLimit() const;
	bool GetCanAddGunCar() const;
	/**
	 * @brief Lets a gun car come out of the HQ.
	 * @param DesignIndex Of UShieldRailSettings::GunCars; INDEX_NONE takes them in turn.
	 * @return The car, or null when there is no room, no track, or another car in the hall: try again a little later.
	 */
	AShieldRailCar* AddGunCar(int32 DesignIndex = INDEX_NONE);

	/** Sends a car to the track nearest to a place, and keeps it there until ReleaseCar. */
	bool OrderCar(AShieldRailCar& Car, const FVector& Location);
	/** Lets an ammunition car come out of the HQ. @return Null when it cannot start now: try again a little later. */
	AShieldRailCar* AddAmmoCar(const FShieldRailCarDesign& Design);
	/** Lets a drop-off cart come out of the HQ. @return Null when it cannot start now: try again a little later. */
	AShieldRailCar* AddCart(const FShieldRailCarDesign& Design);
	/** Sends a cart to a place on the track. */
	void DriveCart(AShieldRailCar& Car, const FVector& Place);
	/** Sends a cart into the hall of the HQ. Ask GetCanEnterHall first. */
	void DriveCartIntoHall(AShieldRailCar& Car);
	/** @return Whether the hall is free, and there is a way to it. */
	bool GetCanEnterHall(const AShieldRailCar& Car) const;
	bool GetIsInHall(const AShieldRailCar& Car) const;
	/** @return Whether a car waits off its way for another one; it drives on by itself. */
	bool GetIsMakingWay(const AShieldRailCar& Car) const;
	/** @return Whether a cart comes that the door has to open for. */
	bool GetIsCartBeforeDoor() const;
	bool GetHasWay(const AShieldRailCar& Car, const FVector& Place) const;
	void SetIsBusy(const AShieldRailCar& Car, bool bIsBusy);
	/** @brief From now on a parked cart drives off for a car that has no other way. Its owner has to send it back. */
	void LetGoAside(const AShieldRailCar& Car);
	/** @return Whether another car or the armoured train cannot go on because of a car, also one that is busy. */
	bool GetIsHoldingUpOthers(const AShieldRailCar& Car);
	/** @return The nearest place on whole track where a car may stand; unset without track. */
	TOptional<FVector> FindPlaceOnTrack(const FVector& Point) const;
	/** @return Places where a cart can wait for harvesters, with the direction of the track. */
	TArray<FTransform> GetCartPlaces() const;
	/** @return The same places on other track than that of the base, such as track that is planned. */
	TArray<FShieldRailSpot> GetCartSpots(const FShieldRailNetwork& Network) const;
	/** @return Whether a car stands still at the place it was sent to. */
	bool GetHasArrived(const AShieldRailCar& Car) const;
	/** @return Where a car can load at the HQ now; unset without a free place that is near enough. */
	TOptional<FVector> FindLoadingPlace(double LargestDistance) const;
	void ReleaseCar(AShieldRailCar& Car);
	/** The hall came down: whatever still stood in it is gone. */
	void LoseCarsInHall();
	/** @return The car that carries a turret; null for other turrets. */
	AShieldRailCar* FindCarOfTurret(const AActor* Turret) const;
	const TArray<FShieldRailDriver>& GetDrivers() const { return M_Drivers; }

	/** @return How often a car waited for another one. */
	int32 GetWaitCount() const { return M_WaitCount; }
	/** @return How often a car had to drive through another one, because nothing else was left. */
	int32 GetDroveThroughCount() const { return M_DroveThroughCount; }
	/** @return Where cars last met without a place to pass, once; unset when there was no such meeting. */
	TOptional<FVector> TakeWantedPassingPlace();

	/** @return Whether a crane stands at a building that is under construction. */
	bool GetIsCraneAt(const AActor& Building) const;

	/** @param Crossings Where a supply train goes over the track of the base now: cars and the armoured train wait there. */
	void SetHeldCrossings(const UObject* SupplyTrain, const TArray<FVector2D>& Crossings);
	/** @return Whether something stands on a crossing, or can no longer stop before it. */
	bool GetIsCrossingTaken(const FVector2D& Crossing) const;

	virtual void TickComponent(
		float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TArray<FShieldRailDriver> M_Drivers;

	FTimerHandle M_ThinkTimer;
	double M_CraneBackAt = 0.0;
	int32 M_NextGunDesign = 0;
	TArray<FVector> M_Threats;
	bool bM_IsLookingForThreats = false;
	int32 M_WaitCount = 0;
	/** Where guns without an order were in the way, and until when they stay off. They would come back for ever. */
	TArray<TPair<FVector, double>> M_BadPosts;
	int32 M_DroveThroughCount = 0;
	TOptional<FVector> M_WantedPassingPlace;

	TWeakObjectPtr<AShieldRailTrain> M_Train;
	FShieldRailTrainPresence M_TrainPresence;
	// The train stands for this car until it has done what it came for.
	TWeakObjectPtr<AShieldRailCar> M_LetByCar;
	FVector M_LetByGoal = FVector::ZeroVector;
	double M_LetByUntil = 0.0;
	double M_NextLetByAt = 0.0;
	// The track with the part under the train closed; unset without a train.
	TOptional<FShieldRailNetwork> M_ClosedNetwork;

	TMap<TWeakObjectPtr<const UObject>, TArray<FVector2D>> M_HeldCrossings;

	const AShieldRailBase* GetBase() const;
	bool GetMustWaitForSupplyTrain(const FShieldRailDriver& Driver) const;
	double GetTrainRoomToSupplyTrain() const;
	void Think();
	void KeepCrane();
	void LookForThreats();
	void ThinkCrane(FShieldRailDriver& Driver) const;
	/** @return Whether an idle crane made way and stands where it is in nobody's way; it does not keep a passing track. */
	bool GetCanStayWhereItMadeWay(const FShieldRailDriver& Driver) const;
	/** @return Whether a car that stands has nothing to do there, so that it can make way for another one. */
	static bool GetCanBeSentAway(const FShieldRailDriver& Driver);
	/** @return Whether a car stands without work or anybody to wait for, also where a player sent it. */
	static bool GetIsParked(const FShieldRailDriver& Driver);
	/** @brief Two cars with one goal would send each other away from it for ever. */
	void LeaveCartPlace(FShieldRailDriver& Driver) const;
	/** Ends making way for guns whose passer is by, gone, or takes too long. */
	void ThinkMadeWay();
	void ThinkGuns();
	/** @return Places for the guns, the one that matters most first. */
	TArray<FVector> GetGuardPosts(int32 Count) const;
	void SetGoal(FShieldRailDriver& Driver, const FVector& Goal, bool bIsOrdered) const;
	void DriveToGoal(FShieldRailDriver& Driver) const;
	AShieldRailCar* AddCar(EShieldRailCarKind Kind, const FShieldRailCarDesign& Design);
	/** @return Where a new car can start now. In the hall of the HQ, or on the loop where no exit could be laid. */
	FShieldRailSpot FindStart(EShieldRailCarKind Kind) const;
	/** @return The free parking place nearest to a point; not valid without one. */
	FShieldRailSpot FindFreeParking(const FVector2D& Point) const;
	/** @return The spurs of the guns, where only their own ammunition cars go. */
	TArray<FShieldRailObstacle> GetSpurs() const;
	/** @return The exits of a roundhouse that stands, whatever kind of track they are: a car there would shut the train out. */
	TArray<FShieldRailObstacle> GetTrainTracks() const;
	/** @return Whether a car that has nothing to do there stands on an exit of the roundhouse. */
	bool GetStandsOnTrainTrack(const FShieldRailDriver& Driver) const;
	/** @return The place on the track that a driver has to go to. */
	FShieldRailSpot FindGoalSpot(const FShieldRailDriver& Driver) const;
	bool GetIsInHall(const FShieldRailDriver& Driver) const;
	void ThinkLeaving(FShieldRailDriver& Driver) const;

	FShieldRailMover MakeMover(const FShieldRailDriver& Driver) const;
	/** @return A car as it drives on from where it waits; not driving when there is no way. */
	FShieldRailMover MakeOnwardMover(const FShieldRailDriver& Driver) const;
	bool GetIsWaitedFor(const FShieldRailDriver& Driver) const;
	/** Lets cars that wait drive on, or wait for the next one that comes. */
	void ThinkWaiting();
	void ThinkWaiting(FShieldRailDriver& Driver);
	void EndWaiting(FShieldRailDriver& Driver) const;
	void SolveMeetingsAhead();
	/** @return Whether one of the two gets a place to wait. */
	bool TryArrangeMeeting(FShieldRailDriver& First, FShieldRailDriver& Second);
	/** For a car that meets one that makes way for a third. @return Whether one of the two gets a place to wait. */
	bool TryArrangeWithWaiter(FShieldRailDriver& Free, FShieldRailDriver& Waiter);
	/** Another waiting place for a car that stands before one that waits too. @return Whether there is one. */
	bool TryMoveWaiter(FShieldRailDriver& Waiter, const FShieldRailDriver& Other);
	void StartWaiting(
		FShieldRailDriver& Waiter, const FShieldRailDriver& Passer, const FShieldRailWaitingPlace& Place);
	bool FindWaitingPlace(
		const FShieldRailDriver& Waiter, const FShieldRailDriver& Passer, FShieldRailWaitingPlace& OutPlace) const;
	bool GetMustLetIn(const FShieldRailDriver& Driver) const;

	void KeepDistance(double Seconds);
	void HoldBehind(FShieldRailDriver& Driver, FShieldRailDriver& Other, double Seconds);
	/** @return The driver that is in the way of another one; null when it can go on. */
	FShieldRailDriver* FindInTheWay(const FShieldRailDriver& Driver);
	FShieldRailDriver* FindDriver(const AShieldRailCar& Car);
	const FShieldRailDriver* FindDriver(const AShieldRailCar& Car) const;
	/** @return The track for planning, on which nothing drives through the armoured train. */
	const FShieldRailNetwork& GetOpenNetwork() const;
	/** Looks where the armoured train is. */
	void FollowTrain();
	/** Stops the train for the car that it has kept back the longest, once that one's way is free. */
	void LetCarBy();
	bool GetIsStillLetBy() const;
	void ThinkTrain();
	void ThinkTrain(FShieldRailDriver& Driver);
	/** The train brakes for what is still in its way. */
	void HoldTrain() const;
	FShieldRailCarOnTrack MakeCarOnTrack(const FShieldRailDriver& Driver) const;
	/** @return Where the others stand, are going to wait or stop soon. */
	TArray<FVector> GetTakenPlaces(const FShieldRailDriver& Waiter, const FShieldRailDriver* Passer) const;

	bool GetMustWaitForDoor(const FShieldRailDriver& Driver) const;
	void SolveMeeting(FShieldRailDriver& Driver, FShieldRailDriver& Other);
};
