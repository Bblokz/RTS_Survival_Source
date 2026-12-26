// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "RTS_Survival/Missions/Warsaw/State/WarsawStateful.h"

#include "WarsawPalmHouse.generated.h"

// State numbers of the build contract (Docs/Campaign/WarsawBuild.md, section 5).
UENUM(BlueprintType)
enum class EWarsawPalmHouseState : uint8
{
	Dark = 0,
	Lit = 1
};

/**
 * @brief The palm house in the south-west of Ger_Warschau: dark until the mission finds it, then its grow lamps come on.
 * @note Everything visible is set in the Blueprint. Components tagged LitOnlyTag show only when lit, DarkOnlyTag only when dark.
 */
UCLASS()
class AWarsawPalmHouse : public AActor, public IWarsawStateful
{
	GENERATED_BODY()

public:
	AWarsawPalmHouse();

	virtual void SetWarsawState_Implementation(int32 State, bool bInstant) override;
	virtual int32 GetWarsawState_Implementation() const override;

	static const FName LitOnlyTag;
	static const FName DarkOnlyTag;

protected:
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Time between two rows of lamps when the house is lit during play. 0 = all at once.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="PalmHouse", meta=(ClampMin="0.0"))
	float SecondsPerLampRow = 0.35f;

private:
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> M_LitComponents;

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> M_DarkComponents;

	EWarsawPalmHouseState M_State = EWarsawPalmHouseState::Dark;
	int32 M_NextLampRow = 0;
	FTimerHandle M_LampRowTimer;

	void CollectSwitchedComponents();
	void ShowEndLook() const;
	void StartLampRows();
	void LightNextLampRow();
	void StopLampRows();
};
