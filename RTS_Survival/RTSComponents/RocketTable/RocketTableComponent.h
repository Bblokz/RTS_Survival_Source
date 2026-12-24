// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RocketTableComponent.generated.h"

class USceneComponent;
class UVehicleTowComponent;

USTRUCT(BlueprintType)
struct FRocketTableSettings
{
	GENERATED_BODY()

	// Roll of the table around its hinge when it is down; folded is roll 0.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	float TableOpenRoll = -90.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	float StaysFoldedRoll = -15.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	float StaysOpenRoll = -61.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0.05", Units="s"))
	float SwingTime = 1.2f;

	// The vehicle must stand still this long without a gun on the hook before the table goes down.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta=(ClampMin="0.0", Units="s"))
	float StandStillTimeToOpen = 1.0f;
};

/**
 * @brief Add to a supply vehicle to fold its loading table down while it stands without a towed gun.
 * @note Looks only: reads the tow state and the velocity on every machine and changes no gameplay state.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API URocketTableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URocketTableComponent();

	/**
	 * @brief Called from the derived blueprint because the meshes only exist there.
	 * @param Table Pivot on the hinge line.
	 * @param Stays Pivot on the line of the stay brackets.
	 * @param RocketsOnTable Only visible while the table is fully down.
	 */
	UFUNCTION(BlueprintCallable)
	void InitRocketTable(USceneComponent* Table, USceneComponent* Stays, USceneComponent* RocketsOnTable);

	/** @return 0 while folded against the hull, 1 when the table is down. */
	float GetOpenAlpha() const { return M_OpenAlpha; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(EditDefaultsOnly, Category="RocketTable")
	FRocketTableSettings M_Settings;

	UPROPERTY()
	TWeakObjectPtr<USceneComponent> M_Table;

	UPROPERTY()
	TWeakObjectPtr<USceneComponent> M_Stays;

	UPROPERTY()
	TWeakObjectPtr<USceneComponent> M_RocketsOnTable;

	// All three come from InitRocketTable; the component does not tick before they are valid.
	bool GetAreTablePartsValid() const;

	// Optional: a vehicle without a hook only looks at its own movement.
	UPROPERTY()
	TWeakObjectPtr<UVehicleTowComponent> M_VehicleTow;

	// 0 = folded against the hull, 1 = down.
	float M_OpenAlpha = 0.0f;
	float M_TimeStandingStill = 0.0f;

	bool GetWantsTableDown(const float DeltaTime);
	bool GetIsTowing(const AActor& Vehicle) const;
	void ApplyOpenAlpha() const;
};
