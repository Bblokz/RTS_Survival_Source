#pragma once

#include "RTS_Survival/Missions/MissionClasses/MissionBase/MissionBase.h"
#include "CoopMissionStage.generated.h"

UENUM(BlueprintType)
enum class ECoopStageEvent : uint8
{
	Activated, Completed, Failed, RoofGuns, LowerFlag, RaiseFlag, RevealPatrols, Lore, Grant
};

/**
 * @brief Author one passive Berlin instance. The host dispatches effects after its step commits.
 * @note CoopEffect: implement the stage's map effects using the supplied seat and occurrence.
 */
UCLASS(Blueprintable, EditInlineNew, DefaultToInstanced)
class UCoopMissionStage : public UMissionBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Coop", meta=(ClampMin="1", ClampMax="16"))
	int32 CoopId = 1;

	UPROPERTY(EditAnywhere, Category="Coop")
	FText CoopTitle;

	UPROPERTY(EditAnywhere, Category="Coop")
	FText CoopDescription;

	UPROPERTY(EditAnywhere, Category="Coop")
	bool bCoopHidden = false;

	UPROPERTY(EditAnywhere, Category="Coop", meta=(ClampMin="0"))
	int32 CompletionMs = 0;

	UPROPERTY(EditAnywhere, Category="Coop")
	FVector2D Centre = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Category="Coop", meta=(ClampMin="0"))
	double RadiusCm = 0;

	/**
	 * @brief Keep placed actor effects in the copy without activating inherited mission services.
	 * @param Event Host transition or committed map operation.
	 * @param Owner Economic recipient or zero for shared operations.
	 * @param Occurrence Grant identity, roof count or transition number.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category="Coop")
	void CoopEffect(ECoopStageEvent Event, int32 Owner, int32 Occurrence);

	virtual UWorld* GetWorld() const override;
};

/** @brief Author both seat labels on the survival plate. */
UCLASS(Blueprintable, EditInlineNew)
class UCoopKeepHQ : public UCoopMissionStage
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Coop")
	TArray<FText> HomeLabels;
};

/** @brief Supply the stealth plate with the authored patrol count format. */
UCLASS(Blueprintable, EditInlineNew)
class UCoopStayUndetected : public UCoopMissionStage
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Coop")
	FText PatrolFormat;
};

/** @brief Configure only Berlin's verified train completion edge. */
UCLASS(Blueprintable, EditInlineNew)
class UCoopCounterattack : public UCoopMissionStage
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Coop")
	bool bCoopVictoryOnClear = false;

	UPROPERTY(EditAnywhere, Category="Coop")
	int32 ReliefDelayMs = 1500;
};

/** @brief Time the intelligence and relief callbacks independently of crew audio. */
UCLASS(Blueprintable, EditInlineNew)
class UCoopForgeStation : public UCoopMissionStage
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Coop")
	int32 IntelDelayMs = 1000;

	UPROPERTY(EditAnywhere, Category="Coop")
	int32 ReliefDelayMs = 8000;
};
