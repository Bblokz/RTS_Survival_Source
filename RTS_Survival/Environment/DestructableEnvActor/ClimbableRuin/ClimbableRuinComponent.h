// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"

#include "ClimbableRuinComponent.generated.h"

class ASquadUnit;
class FWallHoleField;
class UBoxComponent;
class UPrimitiveComponent;
class URTSNavCollisionEnvObstacle;
class URuinFallSettings;
class URuinWalkMeshComponent;
class UStaticMeshComponent;
class UWallHoleDamageComponent;
class UWallTankBreachComponent;
struct FHitResult;

/** One floor, or one flight of stairs, of a climbable ruin: it stands or falls as a whole. */
USTRUCT(BlueprintType)
struct FClimbableRuinZone
{
	GENERATED_BODY()

	// The drawn meshes; each falls as one piece.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zone")
	TArray<FName> MeshNames;

	// The URuinWalkMeshComponent that carries the soldiers here.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zone")
	FName WalkMeshName;

	// Where soldiers stand, in the space of the actor: from the lowest to the highest surface.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zone")
	FBox StandBox = FBox(ForceInit);

	// Stretches of wall (from, to along the path of the hole component, cm) that hold this up. None: only other zones do.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zone")
	TArray<FVector2D> Supports;

	// Height of the wall band that carries it, in the space of the wall mesh.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zone")
	float SupportZ = 0.f;

	// Zones that come down when this one does.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zone")
	TArray<int32> FallsWith;

	// A heavy tank that drives into it brings it down.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zone")
	bool bTanksBreakIt = false;

	// Cover on this floor, in the space of the actor.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zone")
	TArray<FRTSLocalCoverPoint> CoverPoints;
};

/**
 * @brief Upper floors of a Berlin ruin that infantry reaches over stairs and takes cover on. Publishes the cover up there, drops
 * a floor when the wall that holds it is shot or driven away, when a heavy tank breaks its stairs, or when the ruin dies, and
 * whoever stood on it falls to his death.
 * @note Needs a UWallHoleDamageComponent in field mode on the same actor. Costs nothing while the ruin stands.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent), BlueprintType)
class UClimbableRuinComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UClimbableRuinComponent();

	// Component tag of the drawn floors and stairs: the wall's breach leaves these to this component.
	static const FName FloorMeshTag;

	UFUNCTION(BlueprintPure, Category="Climbable Ruin")
	int32 GetZoneCount() const { return Zones.Num(); }

	UFUNCTION(BlueprintPure, Category="Climbable Ruin")
	bool GetHasZoneFallen(int32 ZoneIndex) const;

	/** @return World places of the cover points of this zone, for tests and tools. */
	UFUNCTION(BlueprintCallable, Category="Climbable Ruin")
	TArray<FVector> GetZoneCoverLocations(int32 ZoneIndex) const;

	/** @return Whether this world place is on a floor or on the stairs, above the ground, while they stand. */
	bool GetIsUpstairs(const FVector& Place) const;

	/** @return Whether this place is on the steps between two floors, where nobody should stay. */
	bool GetIsOnSteps(const FVector& Place) const;

	/** @brief Brings this zone down, and the ones that rest on it a moment later. */
	UFUNCTION(BlueprintCallable, Category="Climbable Ruin")
	void DropZone(int32 ZoneIndex);

	const TArray<FClimbableRuinZone>& GetZones() const { return Zones; }

	/**
	 * @brief How much of the wall that holds a zone is gone.
	 * @param Field The wall as it stands now.
	 * @param Zone The floor or stairs.
	 * @return 0..1; zero for a zone that no wall holds.
	 */
	static float GetLostSupportShare(const FWallHoleField& Field, const FClimbableRuinZone& Zone);

	/** @return All zones that come down when this one does, itself first, each once. */
	static TArray<int32> GetFallOrder(TConstArrayView<FClimbableRuinZone> InZones, int32 FirstZone);

	/** @return Whether a soldier with his feet here falls to his death with this zone: on it, and high enough. */
	static bool GetIsStandingOnZone(const FClimbableRuinZone& Zone, const FVector& LocalFeet, float DeadlyHeight);

	/** @return Whether the zone is a flight of stairs or a ramp and the feet are between its ends. */
	static bool GetIsOnStepsOfZone(const FClimbableRuinZone& Zone, const FVector& LocalFeet);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Order matters: FallsWith uses the indices.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climbable Ruin")
	TArray<FClimbableRuinZone> Zones;

	// The ground inside the ruin, in the space of the actor: infantry walks there, light and medium vehicles stay out and heavy
	// tanks come through the wall (UNavAreaMeta_ClimbableRuinInterior). Free for all once everything has fallen.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climbable Ruin")
	TArray<FBox> InteriorBoxes;

	// Dust, smoke, sounds and rubble of falling floors.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climbable Ruin")
	TObjectPtr<URuinFallSettings> Look;

	// A floor falls when more than this share of the wall that holds it is gone.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climbable Ruin", meta=(ClampMin="0.05", ClampMax="1.0"))
	float MaxLostSupport = 0.22f;

	// Seconds between a zone and the ones it takes along.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climbable Ruin", meta=(ClampMin="0.0"))
	float FallDelay = 0.18f;

	// Soldiers this far above the ground die in the fall; lower ones only drop, cm.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Climbable Ruin", meta=(ClampMin="0.0"))
	float DeadlyHeight = 150.f;

private:
	struct FZoneState
	{
		bool bHasFallen = false;
		uint64 CoverRegistration = 0;
		// Which cover points are published: one whose wall is gone is taken out.
		TBitArray<> HasCover;
		FTimerHandle FallTimer;
	};

	void CreateCorpseFloors();
	void CreateInteriorNavigation();
	/** @brief An area on the navmesh that stays where it is, also when the dying ruin sinks. */
	URTSNavCollisionEnvObstacle* AddNavigationArea(const FBox& LocalBox, UClass* AreaClass);
	void CreateStairContact(int32 ZoneIndex);
	void PublishCover(int32 ZoneIndex);
	void WithdrawCover(int32 ZoneIndex);
	void RemoveCoverWithoutWall(int32 ZoneIndex, const FWallHoleField& Field);

	// Many changes of one frame (a breach that widens, a salvo) are looked at once.
	void OnWallChanged();
	void CheckSupports();
	void OnOwnerDied();

	UFUNCTION()
	void OnStairsTouched(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	                     int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void ScheduleDrop(int32 ZoneIndex, float Delay);
	void DropZoneNow(int32 ZoneIndex);
	void DropMeshes(const FClimbableRuinZone& Zone);
	void CloseNavigation(const FClimbableRuinZone& Zone);
	void KillSoldiersOn(const FClimbableRuinZone& Zone);
	FVector GetFallDirection() const;
	UStaticMeshComponent* FindMesh(FName Name) const;

	TArray<FZoneState> M_Zones;
	bool bM_IsCheckPending = false;
	double M_BeganAt = 0.;

	UPROPERTY()
	TObjectPtr<UWallHoleDamageComponent> M_Wall;

	UPROPERTY()
	TObjectPtr<UWallTankBreachComponent> M_Breach;

	// Bodies come to rest on these; they fall with their zone.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> M_CorpseFloors;

	UPROPERTY()
	TArray<TObjectPtr<UBoxComponent>> M_StairContacts;

	UPROPERTY()
	TArray<TObjectPtr<URTSNavCollisionEnvObstacle>> M_ClosedNavigation;

	UPROPERTY()
	TArray<TObjectPtr<URTSNavCollisionEnvObstacle>> M_InteriorNavigation;
};
