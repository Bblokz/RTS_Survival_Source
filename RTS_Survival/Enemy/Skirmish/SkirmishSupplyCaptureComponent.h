#pragma once

#include "Components/ActorComponent.h"
#include "SkirmishSupplyCaptureComponent.generated.h"

class ASkirmishEnemyController;
class ASupplyPoint;
class UEnemyDirectControlComponent;

namespace SkirmishSupplyCapture
{
	// On a unit while it captures a supply point for its side: base defence and attack waves leave it alone.
	RTS_SURVIVAL_API extern const FName CapturerTag;
}

/** One unit of a skirmish side on its way to, or standing at, a supply point it must take. */
struct FSkirmishSupplyCaptureAssignment
{
	TWeakObjectPtr<ASupplyPoint> SupplyPoint;
	TWeakObjectPtr<AActor> Capturer;
	double OrderedAt = 0.0;
	// Times the capturer was sent closer after it stopped outside the capture radius.
	int32 ReorderCount = 0;
};

/**
 * @brief Lives on ASkirmishEnemyController and makes the side take the map's supply points: it sends one free unit
 * (infantry first) to stand at the nearest point it does not hold, and hands the unit back to the pool once the flag
 * is up. A map without supply points costs one actor search every half minute.
 * Supply points let only the human capture by default; this component turns bEnemyCanCapture on for each point it finds.
 */
UCLASS()
class RTS_SURVIVAL_API USkirmishSupplyCaptureComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	int32 GetKnownSupplyPointCount() const { return M_SupplyPoints.Num(); }
	int32 GetCaptureOrderCount() const { return M_CaptureOrderCount; }
	int32 GetPointsCapturedCount() const { return M_PointsCapturedCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void UpdateCapture();

	/** @brief Finds the map's supply points again and allows AI players to capture the new ones. */
	void RefreshSupplyPoints(int32 Player);

	/**
	 * @brief Closes an assignment that is over: flag up, point or unit gone, or it took too long.
	 * @param Assignment The assignment to judge; a capturer that stopped outside the radius is sent closer.
	 * @param DirectControl The side's pool, which gets the capturer back.
	 * @param Player The capturing side.
	 * @return True when the assignment is over and must be removed.
	 */
	bool TryFinishAssignment(FSkirmishSupplyCaptureAssignment& Assignment, UEnemyDirectControlComponent& DirectControl,
		int32 Player);

	void KeepCapturerInRadius(FSkirmishSupplyCaptureAssignment& Assignment) const;

	/** @return The nearest supply point the side does not hold, has nobody on and may try (again) now; else null. */
	ASupplyPoint* FindPointToCapture(const FVector& From, int32 Player) const;

	/**
	 * @brief Takes the free pool unit nearest to the point (a squad before a vehicle) and sends it there.
	 * @param Controller The capturing side.
	 * @param DirectControl The side's pool.
	 * @param SupplyPoint The point to take.
	 * @return True when a unit is on its way.
	 */
	bool TryStartCapture(const ASkirmishEnemyController& Controller, UEnemyDirectControlComponent& DirectControl,
		ASupplyPoint& SupplyPoint);

	void ReleaseCapturer(AActor* Capturer, UEnemyDirectControlComponent& DirectControl) const;

	FTimerHandle M_UpdateTimer;
	TArray<TWeakObjectPtr<ASupplyPoint>> M_SupplyPoints;
	TArray<FSkirmishSupplyCaptureAssignment> M_Assignments;
	// A point whose capture failed is left alone until this time.
	TMap<TWeakObjectPtr<ASupplyPoint>, double> M_RetryAfter;
	double M_NextRefreshAt = 0.0;
	int32 M_CaptureOrderCount = 0;
	int32 M_PointsCapturedCount = 0;
};
