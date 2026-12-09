#pragma once

#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "SkirmishEnemyController.generated.h"

class UEnemyBaseTrenchComponent;

UENUM(BlueprintType)
enum class ESkirmishPersonality : uint8
{
	Balanced,
	Aggressive,
	Defensive,
	Steamroller
};

UENUM(BlueprintType)
enum class ESkirmishBuildFocus : uint8
{
	Normal,
	InfantryAndArmoredCars,
	TankLover,
	HeavyTankRoller,
	Turtle
};

/** @brief Place one per skirmish AI player to run that side's strategy through the existing enemy controller. */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API ASkirmishEnemyController : public AEnemyController
{
	GENERATED_BODY()

public:
	ASkirmishEnemyController(const FObjectInitializer& ObjectInitializer);

	/** Applies the opening doctrine before the inherited strategic component copies its mission settings. */
	static void ApplySkirmishProfile(FEnemyAIMissionSettings& Settings, const FEnemyLevelTraining& Roster,
		ESkirmishPersonality Personality, ESkirmishBuildFocus BuildFocus, bool bStrikeDivision);

	ESkirmishPersonality GetPersonality() const { return Personality; }
	ESkirmishBuildFocus GetBuildFocus() const { return BuildFocus; }
	bool GetIsStrikeDivision() const { return bStrikeDivision; }

	/** Configures a deferred spawn before the controller registers with the world. */
	void ConfigureSkirmishPlayer(int32 Player, bool bUseStrikeDivision, ESkirmishPersonality NewPersonality,
		ESkirmishBuildFocus NewFocus);

protected:
	UPROPERTY(EditAnywhere, Category="Skirmish")
	bool bStrikeDivision = false;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, Category="Skirmish")
	ESkirmishPersonality Personality = ESkirmishPersonality::Balanced;

	UPROPERTY(EditAnywhere, Category="Skirmish")
	ESkirmishBuildFocus BuildFocus = ESkirmishBuildFocus::Normal;

private:
	/** @brief Skirmish sides pay building points for their trench positions; the German side digs German trenches. */
	void BeginPlay_SetupTrenchPositions(UEnemyBaseTrenchComponent* BaseTrenches);
	void ApplyTrainingPreference();
	FTimerHandle M_TrainingPreferenceTimer;
};



