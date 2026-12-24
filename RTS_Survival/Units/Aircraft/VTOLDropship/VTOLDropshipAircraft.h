#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/UnitData/UnitCost.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/RTSVerticalAnimatedText/RTSVerticalAnimatedText.h"
#include "RTS_Survival/Units/Aircraft/AircraftMaster/AAircraftMaster.h"
#include "VTOLDropshipAircraft.generated.h"

class UAnimatedTextWidgetPoolManager;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class UVTOLDropshipDeliveryComponent;

UENUM()
enum class EVTOLDropshipAircraftState : uint8
{
	Uninitialised,
	Descending,
	Landed,
	Ascending,
	Cached,
	PreparingVto,
};


USTRUCT(BlueprintType)
struct FVTOLDropshipVerticalMovementSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship")
	float MaxSpeed = 1000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship")
	float Acceleration = 2000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship")
	float Deceleration = 2000.f;
};

USTRUCT(BlueprintType)
struct FVTOLDropshipResourceDeliveryPolishSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship|Resource Polish")
	FRTSVerticalAnimTextSettings VerticalTextSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship|Resource Polish")
	FVector VerticalTextOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship|Resource Polish")
	bool bAutoWrap = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship|Resource Polish")
	float WrapAt = 300.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship|Resource Polish")
	TEnumAsByte<ETextJustify::Type> Justification = ETextJustify::Center;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship|Resource Polish")
	float DelayBetweenResourcePolish = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship|Resource Polish")
	TObjectPtr<USoundBase> DeliveredResourceSound = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship|Resource Polish")
	TObjectPtr<USoundAttenuation> DeliveredResourceSoundAttenuation = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship|Resource Polish")
	TObjectPtr<USoundConcurrency> DeliveredResourceSoundConcurrency = nullptr;
};

USTRUCT()
struct FVTOLDropshipAircraftPayload
{
	GENERATED_BODY()

	UPROPERTY()
	FUnitCost M_DeliveryResources;

	UPROPERTY()
	TArray<TSoftClassPtr<AActor>> M_ActorsToSpawnWhenLanded;

	UPROPERTY()
	TArray<TSubclassOf<AActor>> M_LoadedActorsToSpawnWhenLanded;

	float M_ActorSpawnSpacing = 0.f;
};

/**
 * @brief Used by UVTOLDropshipDeliveryComponent as a cached VTOL-only delivery actor.
 * It descends onto the provided socket location, delivers payload, then ascends vertically back into cache.
 * @note InitVTOLDropshipAircraft: call after spawn before starting the first delivery run.
 */
UCLASS()
class AVTOLDropshipAircraft : public AAircraftMaster
{
	GENERATED_BODY()

public:
	AVTOLDropshipAircraft(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief Initializes the cached aircraft once so later runs can reuse it without respawning.
	 * @param StartTransform High-air transform used as the cache/ascent destination.
	 * @param LandingTransform Exact socket transform used to lock X/Y and rotation during VTOL.
	 * @param LandedDuration Seconds to stay on the pad before ascending again.
	 * @param DeliveryResources Resources delivered when the aircraft touches down.
	 * @param ActorsToSpawnWhenLanded Actor classes spawned around the pad after touchdown.
	 * @param ActorSpawnOffsetRadius Radius between spawned payload actors around the landing point.
	 * @param OwningDeliveryComponent Component that receives completion callbacks while it is alive.
	 */
	UFUNCTION(BlueprintCallable, Category="VTOL Dropship")
	void InitVTOLDropshipAircraft(
		const FTransform& StartTransform,
		const FTransform& LandingTransform,
		float LandedDuration,
		const FUnitCost& DeliveryResources,
		const TArray<TSoftClassPtr<AActor>>& ActorsToSpawnWhenLanded,
		float ActorSpawnOffsetRadius,
		UVTOLDropshipDeliveryComponent* OwningDeliveryComponent);

	/**
	 * @brief Starts one delivery from the cached high-air position to a freshly calculated socket transform.
	 * @param StartTransform High-air transform for this run.
	 * @param LandingTransform Exact socket transform for this run.
	 */
	void StartDeliveryRun(const FTransform& StartTransform, const FTransform& LandingTransform);

	/**
	 * @brief Refreshes cached payload data before reuse so Blueprint re-init changes apply to the next run.
	 * @param LandedDuration Seconds to stay on the pad before ascending again.
	 * @param DeliveryResources Resources delivered when the aircraft touches down.
	 * @param ActorsToSpawnWhenLanded Actor classes spawned around the pad after touchdown.
	 * @param ActorSpawnOffsetRadius Spacing between spawned payload actors around the landing point.
	 * @param OwningDeliveryComponent Component that receives completion callbacks while it is alive.
	 */
	void ConfigureDeliveryPayload(
		float LandedDuration,
		const FUnitCost& DeliveryResources,
		const TArray<TSoftClassPtr<AActor>>& ActorsToSpawnWhenLanded,
		float ActorSpawnOffsetRadius,
		UVTOLDropshipDeliveryComponent* OwningDeliveryComponent);

	/** @brief Called when the owning delivery component is dying during an active delivery. */
	void AbortDeliveryAndDestroyAfterAscent();

	/** @brief Destroys a hidden cached aircraft when the owner dies between runs. */
	void DestroyCachedAircraft();

	/** @brief The stage of the run, and how long its engine sound and rotor movement last. */
	virtual int32 NetCopy_ReadFlightMode(TArrayView<uint8> Out) const override;
	virtual void NetCopy_ApplyFlightMode(TConstArrayView<uint8> Data) override;

	/**
	 * @brief Writes the two bytes a client is told of a run.
	 * @param Stage Where the run is.
	 * @param Seconds How long that stage lasts.
	 * @param Out At least two bytes.
	 */
	static void NetCopy_PackStage(EVTOLDropshipAircraftState Stage, float Seconds, TArrayView<uint8> Out);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// Do not call AAircraftMaster::Tick from this override; that would re-enable regular aircraft pathing.
	virtual void Tick(float DeltaSeconds) override;
	virtual void PostInitializeComponents() override;

	// The resource shuttle is scripted scenery for its pad, no combat unit: its Blueprint decides its registration.
	virtual bool GetIsTargetableByAntiAir() const override { return false; }
	virtual void OnRTSUnitSpawned(
		bool bSetDisabled,
		float TimeNotSelectable = 0.f,
		FVector MoveTo = FVector::ZeroVector) override;

	virtual void ExecuteMoveCommand(const FVector MoveToLocation) override;
	virtual void TerminateMoveCommand() override;
	virtual void ExecuteAttackCommand(AActor* TargetActor) override;
	virtual void TerminateAttackCommand() override;
	virtual void ExecuteReturnToBase() override;
	virtual void TerminateReturnToBase() override;

private:
	EVTOLDropshipAircraftState M_DropshipState = EVTOLDropshipAircraftState::Uninitialised;

	UPROPERTY()
	FVTOLDropshipAircraftPayload M_Payload;

	UPROPERTY()
	TWeakObjectPtr<UVTOLDropshipDeliveryComponent> M_OwningDeliveryComponent;

	// Owner of the building that called this run in, read when the run is set up: the player the cargo is for.
	// INDEX_NONE for a caller without an RTS component, which counts as player 1.
	int32 M_ReceivingPlayer = INDEX_NONE;

	UPROPERTY()
	FTimerHandle M_LandedTimerHandle;

	UPROPERTY()
	TArray<FTimerHandle> M_ResourcePolishTimerHandles;

	FTransform M_StartTransform = FTransform::Identity;
	FTransform M_LandingTransform = FTransform::Identity;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship", meta=(AllowPrivateAccess="true"))
	FVTOLDropshipVerticalMovementSettings M_DescentMovementSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship", meta=(AllowPrivateAccess="true"))
	FVTOLDropshipVerticalMovementSettings M_AscentMovementSettings;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship", meta=(AllowPrivateAccess="true"))
	float M_VtoPrepTime = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="VTOL Dropship", meta=(AllowPrivateAccess="true"))
	FVTOLDropshipResourceDeliveryPolishSettings M_ResourceDeliveryPolishSettings;

	float M_LandedDuration = 0.f;
	float M_CurrentVerticalSpeed = 0.f;
	bool bM_DestroyAfterAscent = false;
	bool bM_DeliveredPayloadThisRun = false;

	void ForceNeverSelectable() const;
	void TickDescending(float DeltaSeconds);
	void TickAscending(float DeltaSeconds);
	void MoveVerticallyTowardTargetZ(
		float DeltaSeconds,
		float TargetZ,
		const FVTOLDropshipVerticalMovementSettings& MovementSettings);
	void OnTouchdown();
	void OnLandedDurationFinished();
	void StartVtoPrepOrAscent();
	void StartAscentAfterPrep();
	void OnAscentFinished();
	void CacheAtStartLocation();
	void DeliverResources();
	/** @brief The amounts float up from the pad one after the other, each with its sound. */
	void ShowDeliveredResources();
	void NetCopy_ShowDelivery();
	// Duration at the start of the stage, so polling never sends a countdown.
	float M_NetStageSeconds = 0.f;
	void ShowDeliveredResourcePolish(ERTSResourceType ResourceType, int32 ResourceAmount);
	void ClearResourcePolishTimers();
	float GetEstimatedVerticalTravelTime(float TargetZ, const FVTOLDropshipVerticalMovementSettings& MovementSettings) const;
	UAircraftAnimInstance* GetVTOLDropshipAnimInstance() const;
	void CachePayloadActorClasses();
	bool TryLoadPayloadActorClass(const TSoftClassPtr<AActor>& ActorClassSoftPtr, TSubclassOf<AActor>& OutActorClass) const;
	void SpawnPayloadActors() const;
	void SpawnPayloadActor(TSubclassOf<AActor> ActorClass, const FTransform& SpawnTransform) const;
	bool TryGetPayloadSpawnLocation(int32 ActorIndex, int32 ActorAmount, FVector& OutSpawnLocation) const;
	float GetPayloadRingRadius(int32 ActorAmount) const;
	float GetSafeVerticalMoveSpeed(const FVTOLDropshipVerticalMovementSettings& MovementSettings) const;
	float GetSafeVerticalAcceleration(const FVTOLDropshipVerticalMovementSettings& MovementSettings) const;
	float GetSafeVerticalDeceleration(const FVTOLDropshipVerticalMovementSettings& MovementSettings) const;
	bool TryProjectPayloadLocationToNavigation(const FVector& DesiredLocation, FVector& OutProjectedLocation) const;
	bool GetIsValidOwningDeliveryComponent() const;
};
