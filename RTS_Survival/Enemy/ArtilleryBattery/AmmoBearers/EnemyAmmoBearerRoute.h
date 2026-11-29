// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EnemyAmmoBearerRoute.generated.h"

class AEnemyArtilleryBattery;
class UAnimSequenceBase;
class UFowComp;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** How the shell bearers look and move; set once on the Blueprint. */
USTRUCT(BlueprintType)
struct FEnemyAmmoBearerVisuals
{
	GENERATED_BODY()

	// Looped while walking back empty-handed.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers")
	TObjectPtr<UAnimSequenceBase> WalkAnim = nullptr;

	// Looped while carrying a shell; the walk anim when empty.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers")
	TObjectPtr<UAnimSequenceBase> CarryAnim = nullptr;

	// Looped while standing at the stash.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers")
	TObjectPtr<UAnimSequenceBase> IdleAnim = nullptr;

	// Played once at the stash, fitted to HandleShellSeconds.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers")
	TObjectPtr<UAnimSequenceBase> PickUpAnim = nullptr;

	// Played once at the gun, fitted to HandleShellSeconds.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers")
	TObjectPtr<UAnimSequenceBase> PutDownAnim = nullptr;

	// The shell appears in the arms (pick-up) or leaves them (put-down) at this fraction of HandleShellSeconds.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HandOverFraction = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers", meta = (ClampMin = "10.0"))
	float WalkSpeed = 160.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers", meta = (ClampMin = "10.0"))
	float CarrySpeed = 110.f;

	// Seconds a bearer bends to pick a shell up, and again to put it down at the gun.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers", meta = (ClampMin = "0.1"))
	float HandleShellSeconds = 1.4f;

	// Seconds a bearer stands at the stash between two trips.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers", meta = (ClampMin = "0.0"))
	float RestSecondsAtStash = 2.5f;

	// Added to the walking direction's yaw: skeletal meshes imported from Mannequin-style rigs face +Y (-90).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers")
	float MeshYawOffset = -90.f;

	// The two bearers of one route walk this far to either side of it, so they do not walk through each other.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bearers", meta = (ClampMin = "0.0"))
	float LaneOffset = 60.f;

	// Socket on the bearer mesh the shell hangs on.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shell")
	FName CarrySocketName = TEXT("spine_03");

	// The carried shell relative to CarrySocketName.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shell")
	FTransform CarryTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shell")
	TObjectPtr<UStaticMesh> ShellMesh = nullptr;
};

UENUM()
enum class EEnemyAmmoBearerState : uint8
{
	AtStash,
	PickingUp,
	Carrying,
	PuttingDown,
	Returning
};

/**
 * @brief Scenery for an enemy artillery battery: one or two unarmed soldiers carry shells from a stash to a gun
 * along RoutePoints (local; the first is the stash, the last the gun) and walk back. They are meshes of this actor,
 * not units: they cannot be shot, they hide in the fog with the actor, and they leave when the gun or the battery dies.
 * @note Place it on the map, set RoutePoints, Battery and DeliverToPit; the Blueprint holds the meshes and Visuals.
 */
UCLASS()
class RTS_SURVIVAL_API AEnemyAmmoBearerRoute : public AActor
{
	GENERATED_BODY()

public:
	AEnemyAmmoBearerRoute();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(const float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Local points: [0] = the stash where shells are picked up, last = the gun where they are put down. Two or more.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo Bearers", meta = (MakeEditWidget = "true"))
	TArray<FVector> RoutePoints = {FVector(-300.f, 0.f, 0.f), FVector(300.f, 0.f, 0.f)};

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo Bearers", meta = (ClampMin = "1", ClampMax = "2"))
	int32 BearerCount = 1;

	// The second bearer starts his first trip this much later, so the two do not walk in step.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo Bearers", meta = (ClampMin = "0.0"))
	float SecondBearerDelaySeconds = 6.f;

	// The battery the shells are for: the bearers leave when it is destroyed.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Ammo Bearers")
	TObjectPtr<AEnemyArtilleryBattery> Battery = nullptr;

	// On: shells are carried only while Battery is supplied (ammo trucks arrived); otherwise the bearers wait at the
	// stash. Off: they carry all the time.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo Bearers")
	bool bOnlyWhileSupplied = true;

	// Optional: the gun pit at the end of the route; the bearers leave when it is destroyed.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Ammo Bearers")
	TObjectPtr<AActor> DeliverToPit = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo Bearers")
	FEnemyAmmoBearerVisuals Visuals;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> SceneRoot = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> BearerMeshA = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> BearerMeshB = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CarriedShellA = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CarriedShellB = nullptr;

	// Passive: the whole route (bearers and shells) hides where the player's fog covers it.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UFowComp> FowComponent = nullptr;

private:
	struct FBearer
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		TWeakObjectPtr<UStaticMeshComponent> Shell;
		// The route in world space, shifted to this bearer's side.
		TArray<FVector> Path;
		EEnemyAmmoBearerState State = EEnemyAmmoBearerState::AtStash;
		// Index into Path of the point being walked to.
		int32 TargetIndex = 0;
		float StateStartSeconds = 0.f;
		// Earliest time the next trip may start from the stash.
		float NextTripSeconds = 0.f;
		// The shell has gone into (pick up) or out of (put down) the arms during this handling.
		bool bHandedOver = false;
		TWeakObjectPtr<UAnimSequenceBase> PlayingAnim;
	};

	TArray<FBearer> M_Bearers;
	FTimerHandle M_WatchTimerHandle;
	bool bM_HasLeft = false;
	// DeliverToPit was set at BeginPlay: once it reads null the pit was destroyed.
	bool bM_WatchesPit = false;

	void Constructor_CreateBearers();
	void BeginPlay_InitBearers();
	void BeginPlay_StartFow();

	// Checks the battery and the pit; makes the bearers leave when either is gone.
	void WatchBatteryAndPit();
	bool GetShouldCarryShells() const;
	bool GetIsBatteryOrPitLost() const;
	void LeaveRoute();

	void TickBearer(FBearer& Bearer, const float NowSeconds, const float DeltaSeconds);
	void TickBearerHandling(FBearer& Bearer, const float NowSeconds, const bool bPickingUp);
	void StartNextTripIfDue(FBearer& Bearer, const float NowSeconds);
	void SetBearerState(FBearer& Bearer, const EEnemyAmmoBearerState NewState, const float NowSeconds);
	void PlayBearerAnim(FBearer& Bearer, UAnimSequenceBase* Anim, const bool bLooping) const;

	/**
	 * @brief Walks the bearer toward Path[TargetIndex] and on along the route.
	 * @param Step +1 walks toward the gun, -1 back toward the stash.
	 * @return True once the last point in that direction is reached.
	 */
	bool MoveBearerAlongPath(FBearer& Bearer, const float Speed, const int32 Step, const float DeltaSeconds) const;
	void PlaceBearerAtStash(FBearer& Bearer) const;
	void SetShellInArms(const FBearer& Bearer, const bool bInArms) const;

	TArray<FVector> BuildBearerPath(const float LaneSign) const;
	float GetGroundZ(const FVector& Location) const;
	float GetNowSeconds() const;
	bool GetHasValidRoute() const;
};
