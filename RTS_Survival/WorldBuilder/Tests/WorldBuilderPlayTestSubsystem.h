// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderPlayTestSubsystem.generated.h"

enum class ERTSResourceType : uint8;
class ANavigationData;
class ANomadicVehicle;
class UEnergyComp;
class UNavigationSystemV1;
struct FMissionCameraTourShot;
struct FWorldBuilderDocument;
struct FWorldBuilderGroup;

/**
 * @brief Plays the map that the builder test saved, started with -RTSWorldBuilderPlayTest on any level: starts a skirmish
 * on it as the lobby does and checks the ground, objects, navmesh and the AI. Pictures go to
 * -RTSWorldBuilderShots=<folder>; logs RTS_WORLDBUILDER_PLAY_TEST RESULT PASS or FAIL.
 */
UCLASS()
class UWorldBuilderPlayTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void Launch();
	void BeginMatchChecks();
	void CheckGround();
	void CheckNavmesh();
	void CheckView();
	void CheckPath(UNavigationSystemV1& Navigation, const ANavigationData& NavData, const FVector& From, const FVector& To);
	void CheckObjects();
	void FinishMatchChecks();
	/** Mission maps, chosen with -RTSWorldBuilderMission. */
	/** Remembers how far patrols and waves have been from their place. */
	void WatchMarches();
	/** Looks for the message and the revealed region of the first trigger. */
	void WatchTriggers();
	/** @return Whether the intro still plays; nothing else is counted before its end. */
	bool WatchIntro();
	/** The camera of the match must look at the shot from the side and distance that its author chose. */
	void CheckIntroView(const FMissionCameraTourShot& Shot, int32 Index);
	/** Only with the switch for it: the headquarters falls while the intro plays. */
	void LoseHQDuringIntro();
	void LoseHQWhileHeld();
	void CheckIntro();
	void CheckForces();
	/** The triggers that happen without the player, once or again and again, and what followed from them. */
	void CheckTriggers();
	/** The trap for an enemy unit: a variable, an If/Then/Else and the unit that set a trigger off. */
	void CheckTrap(const FWorldBuilderDocument& Document);
	/** Remembers what the triggers of the field test show and change for a while. */
	void WatchFieldTest();
	/** Whether the strike, the orders, the planes and the rules of the field test have worked. */
	void CheckFieldTest(const FWorldBuilderDocument& Document);
	/** Remembers what passes in the atmosphere test, and does to the units, the ore and the energy what its triggers wait for. */
	void WatchAtmosphere();
	/** @param Points What the triggers have reached so far: the rest of the ore goes after they have seen that it is little. */
	void EmptyOre(int32 Points);
	void UseUpEnergy(int32 Points);
	/** Ranks, repairs, stops, the freeze strike, ore, energy, the held camera and how the map looks in the end. */
	void CheckAtmosphere(const FWorldBuilderDocument& Document);
	void CheckLook(const FWorldBuilderDocument& Document);
	/** Remembers what the triggers of the film test show and drop, and captures their bunker. */
	void WatchFilms();
	/** The camera flight, the title, the crate, the strikes, the capture point and the words for the end. */
	void CheckFilms(const FWorldBuilderDocument& Document);
	/** Remembers the crates of the place test, and how far the nearest unit was from the place of a search. */
	void WatchPlaces();
	/** Whether random places, places on a line and those of units were where they had to be. */
	void CheckPlaces(const FWorldBuilderDocument& Document);
	void CheckPlacesOfUnits(const FWorldBuilderDocument& Document);
	/** Whether actions found the units that an action had made before them, and who attacked. */
	void CheckValues(const FWorldBuilderDocument& Document);
	/** Whether calculated numbers, a timer, a wait and loops have made the variables what they must be. */
	void CheckFlow(const FWorldBuilderDocument& Document);
	/** Whether units carried out a row of orders, a patrol and its end, and went into a building. */
	void CheckOrders(const FWorldBuilderDocument& Document);
	/** Trains, researches, builds, scavenges and calls a strike for the player, once, for the event test. */
	void DoDeeds();
	void DoDeedsInBase();
	/** Once the base has unfolded. */
	void TrainForEvents();
	/** Without a screen there is no fog of war, and the enemy would never see units of the player. */
	void ShowDuelToEnemy() const;
	void DoDeedsInField();
	/** Whether each of those events happened as often as it should, and what a tank route and a duel look like when they fail. */
	void CheckEvents(const FWorldBuilderDocument& Document);
	void ReportUnitsNear(const FVector2D& Place, const TCHAR* Name) const;
	/** In these tests every value is known, so no action may be left out. */
	void CheckNothingSkipped(const FWorldBuilderDocument& Document);
	/** Call while the end screen shows. */
	void CheckEndWords();
	/** @param Gift What triggers have added to the storage at the start; the player spends nothing in this test. */
	void CheckGift(ERTSResourceType Resource, int32 AtStart, int32 Gift);
	void CheckForce(const FWorldBuilderGroup& Group);
	/** The starting resources, the units that cannot be trained, the marks of the regions and whose the buildings are. */
	void CheckPlayerRules();
	/** Destroys what the enemy must lose, or with -RTSWorldBuilderLose what the player must protect. */
	void DestroyTargets();
	/** Destroys the protected units but one: as long as that one lives the match must go on. */
	void DestroyProtectedForce();
	void DestroyLastProtected();
	/** Keeps a unit of the player in the regions of the objectives, so they are reached and held. */
	void KeepPlayerAlive();
	void VisitRegions();
	void CheckEnd();
	void CheckObjectivesAtEnd();
	TSharedPtr<FWorldBuilderDocument> LoadTestMap() const;
	void Check(bool bCondition, const FString& Name, const FString& Details = FString());
	void TakePicture(const FString& Name) const;
	void Finish();

	bool bM_IsFinished = false;
	bool bM_ChecksStarted = false;
	bool bM_HasPictureOfBase = false;
	int32 M_FailedChecks = 0;
	// By key of the group.
	TMap<int32, double> M_FarthestCm;
	TSharedPtr<FWorldBuilderDocument> M_WatchedMap;
	int32 M_AIActorsAtStart = 0;
	double M_FirstTickSeconds = 0.0;
	double M_MatchStartSeconds = 0.0;
	double M_MatchSeconds = 0.0;
	// Mission maps: when the targets were destroyed.
	double M_TargetsDestroyedSeconds = 0.0;
	// The last unit of the protected force; it falls a little later than the others.
	TWeakObjectPtr<AActor> M_LastProtected;
	TWeakObjectPtr<AActor> M_Visitor;
	TSet<int32> M_SeenShots;
	int32 M_WatchedShot = INDEX_NONE;
	double M_WatchedShotSeconds = 0.0;
	bool bM_HasIntroWaited = true;
	// The intro of the test map has a piece that changes the light.
	bool bM_HasSeenFilmLight = false;
	bool bM_HasHeardOwnSound = false;
	bool bM_HasDoneDeeds = false;
	bool bM_HasTrained = false;
	TWeakObjectPtr<ANomadicVehicle> M_BuildingTruck;
	bool bM_HasSeenMessage = false;
	// The clearest that a portrait was before that, and what it said.
	float M_MessageOpacity = 0.f;
	FString M_MessageSeen;
	bool bM_HasSeenReveal = false;
	// The message with the value of the variable.
	bool bM_HasSeenVariable = false;
	bool bM_HasSeenCountdown = false;
	bool bM_HasSeenBlockedPlanes = false;
	// Whether somebody stood in the drop zone when its trigger happened; not set before that.
	TOptional<bool> bM_WereDownInDropZone;
	bool bM_HasSeenLightChange = false;
	bool bM_HasSeenHeldCamera = false;
	bool bM_HasSeenStop = false;
	bool bM_HasSeenFreezeStrike = false;
	bool bM_HasHurtUnits = false;
	bool bM_HasTakenOre = false;
	bool bM_HasSeenFlight = false;
	bool bM_HasSeenTitle = false;
	double M_TitleSeenSeconds = 0.0;
	bool bM_HasTitlePicture = false;
	bool bM_HasSeenCrate = false;
	bool bM_HasSeenFlares = false;
	bool bM_HasSeenMines = false;
	bool bM_HasSeenFire = false;
	bool bM_HasBegunCapture = false;
	// By the metal in them: where crates came down.
	TMap<int32, FVector2D> M_SeenCrates;
	// Above which places a crate was falling.
	TSet<FIntPoint> M_FallingCrates;
	TOptional<double> M_DistanceToFound;
	double M_NearestToGift = 0.0;
	int32 M_EnergyTaken = 0;
	// Unset again once it has its energy back.
	TWeakObjectPtr<UEnergyComp> M_EnergyTakenFrom;
	// Set once the result is logged; the process exits when it is reached, so the last picture is written.
	double M_ExitSeconds = 0.0;
};
