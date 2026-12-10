// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "SkirmishAirDropFieldSettings.h"

#include "AirDropFieldComponent.generated.h"

class AEnemyAirDrop;
class ABuildingExpansion;

/**
 * @brief Sits on the Soviet air drop field (BTX_RusAirDropField: the air control tower with a landing pad beside
 * it). While the field stands and an AI player owns it, a single transport comes every so often and drops units on
 * the pad: squads by parachute or one vehicle lowered on chains. What comes and how often is per difficulty in
 * USkirmishAirDropFieldSettings (DA_SkirmishAirDropField). Destroy the field and no new drop starts; an aircraft
 * already on its way still delivers.
 * Each drop is a runtime AEnemyAirDrop on the pad, so the aircraft, warnings and the hand-over of the landed units to
 * the enemy AI are those of the placed mission air drops. Units left standing on the pad are moved off it.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UAirDropFieldComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAirDropFieldComponent();

	int32 GetDropsStarted() const { return M_DropsStarted; }
	int32 GetDropsFinished() const { return M_DropsFinished; }
	int32 GetParatrooperDrops() const { return M_ParatrooperDrops; }
	int32 GetVehicleDrops() const { return M_VehicleDrops; }
	int32 GetUnitsMovedOffPad() const { return M_UnitsMovedOffPad; }
	bool GetIsDropInFlight() const { return M_ActiveAirDrop.IsValid(); }
	bool GetIsActive() const { return bM_IsActive; }

	/** @return Where the aircraft drop: the pad's centre on its top. */
	FVector GetLandingPoint() const;

	/** @return Half the pad's side; the area units are cleared from. */
	float GetPadHalfExtent() const { return PadHalfExtent; }

#if RTS_WITH_MAP_TESTS
	/** Test only: drops come this many seconds apart from now on (first one included); the jitter is dropped. */
	void SetTestDropInterval(const float IntervalSeconds);
	/** Test only: drops alternate between the kinds, starting with Paratroopers, whatever the weights say. */
	void SetTestAlternateKinds(const bool bAlternate) { bM_TestAlternateKinds = bAlternate; }
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// The tuning; DA_SkirmishAirDropField unless a map's field points elsewhere.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Drop Field")
	TSoftObjectPtr<USkirmishAirDropFieldSettings> Settings;

	// Name of the field Blueprint's landing pad component: drops land on its centre. Without it, LandingPointOffset
	// from the building is used.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Drop Field")
	FName PadComponentName = TEXT("LandingPad");

	// Relative to the building; only used when the Blueprint has no pad component of that name.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Drop Field")
	FVector LandingPointOffset = FVector(2000.f, 0.f, 0.f);

	// Half the pad's side (the Soviet landing pad is 21 m square).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Drop Field", meta = (ClampMin = "100.0"))
	float PadHalfExtent = 1050.f;

	// Units moved off the pad go this far from its centre, on the side away from the tower.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air Drop Field", meta = (ClampMin = "500.0"))
	float ClearPadDistance = 2300.f;

private:
	void Think();

	/** @return The building the component sits on, when it stands and an AI player owns it; else null. */
	ABuildingExpansion* GetActiveField(int32& OutPlayer) const;

	void StartDrops(int32 Player);
	void StopDrops();

	/** @return False when nothing could be launched (no package, no settings); the next try follows the interval. */
	bool TryLaunchDrop(int32 Player);
	const FSkirmishAirDropPackage* PickPackage(const USkirmishAirDropFieldSettings& FieldSettings) const;

	/** @return World yaw the chained-vehicle transport comes from, seen from the pad: from beyond the pad, away from
	 * the tower, so it never flies through it. */
	float GetApproachFromYaw() const;

	UFUNCTION()
	void OnAirDropFinished(AEnemyAirDrop* AirDrop);

	void ScheduleNextDrop(float Now);

	/** Moves units of the owner that stand idle on the pad off it, so the next drop has room. */
	void ClearPad(int32 Player, float Now);
	void ClearPad_MoveOff(AActor& Unit, const FVector& UnitLocation, int32 UnitIndex);

	const USkirmishAirDropFieldSettings* GetSettings() const;

	UPROPERTY()
	TObjectPtr<USkirmishAirDropFieldSettings> M_LoadedSettings;

	TWeakObjectPtr<AEnemyAirDrop> M_ActiveAirDrop;

	FTimerHandle M_ThinkTimerHandle;

	ERTSGameDifficulty M_Difficulty = ERTSGameDifficulty::Normal;
	bool bM_IsActive = false;
	int32 M_ThinkCount = 0;
	float M_NextDropSeconds = 0.f;
	int32 M_DropsStarted = 0;
	int32 M_DropsFinished = 0;
	int32 M_ParatrooperDrops = 0;
	int32 M_VehicleDrops = 0;
	int32 M_UnitsMovedOffPad = 0;

	// Units of the owner seen idle on the pad, with the world time they were first seen there.
	TMap<TWeakObjectPtr<AActor>, float> M_IdleOnPadSince;

#if RTS_WITH_MAP_TESTS
	float M_TestDropInterval = 0.f;
	bool bM_TestAlternateKinds = false;
	mutable ESkirmishAirDropPackageKind M_TestNextKind = ESkirmishAirDropPackageKind::Paratroopers;
#endif
};
