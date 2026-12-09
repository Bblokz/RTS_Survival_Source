// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "InfantryVeterancyTestSubsystem.generated.h"

class ACameraActor;
class ASquadController;
class ASquadUnit;
class UNiagaraComponent;
enum class ESquadSubtype : uint8;

UENUM()
enum class EInfantryVeterancyTestPhase : uint8
{
	WaitingForStart,
	WaitingForSquads,
	Promoting,
	CheckingPromotion,
	CheckingReinforcement,
	Finished
};

// Stats of a squad's first soldier that the infantry level-up behaviours change.
USTRUCT()
struct FInfantryVeterancyTestStats
{
	GENERATED_BODY()

	float MaxHealth = 0.f;
	float WalkSpeed = 0.f;
	float VisionRadius = 0.f;
	int32 Accuracy = 0;
	float ReloadSpeed = 0.f;
	float Damage = 0.f;

	FString ToString() const;
};

USTRUCT()
struct FInfantryVeterancyTestSquad
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ASquadController> Squad;

	// Stats are always read from this soldier: the squad's soldier order can change, and soldiers of one squad may
	// carry different weapons.
	UPROPERTY()
	TWeakObjectPtr<ASquadUnit> TrackedSoldier;

	FString Label;
	// Name part every rank icon of this squad's icon set has, e.g. "InfantryRank_" for German infantry.
	FString ExpectedIconSetName;
	FInfantryVeterancyTestStats BaseStats;
	FInfantryVeterancyTestStats PromotedStats;
};

/**
 * @brief -InfantryVeterancyValidate: spawns two German and a Soviet infantry squad, promotes each through all 5 levels
 * and checks per level the level-up behaviour on the squad, the soldier stat changes (accuracy, speed, reload, health,
 * damage + vision) and the health bar rank icon; then re-runs the reinforcement re-init and checks nothing was lost.
 * Per level it also checks the promotion effect: one drawn Niagara component per promoted player squad, at the squad,
 * handed back to the engine's pool afterwards and handed out again at a later level; pictured from the game's own
 * camera, zoomed in and at its base zoom. The squads hold their fire, so no soldier dies during the checks.
 * Map: RTS_ToCopySmall. Screenshots into Saved/InfantryVeterancyTest. Logs RTS_INFVET_TEST; not in shipping.
 */
UCLASS()
class RTS_SURVIVAL_API UInfantryVeterancyTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	EInfantryVeterancyTestPhase M_Phase = EInfantryVeterancyTestPhase::WaitingForStart;
	float M_StartSeconds = -1.f;
	float M_PhaseStartSeconds = 0.f;
	int32 M_FailedCheckCount = 0;
	int32 M_PassedCheckCount = 0;
	int32 M_ScreenshotCount = 0;
	// Level index the squads were last promoted to (0 = first promotion).
	int32 M_PromotedLevel = INDEX_NONE;
	FVector M_Anchor = FVector::ZeroVector;
	// How many pictures of the promotion effect were taken at the level the squads were last promoted to.
	int32 M_EffectPictureCount = 0;
	// The game's own camera shows the squads instead of the test camera, for the effect as the player sees it.
	bool bM_ShowsGameCamera = false;
	// The game's camera is zoomed in on the squads; otherwise it is at the zoom a game starts with.
	bool bM_IsGameCameraZoomedIn = false;
	// Spring arm length the game's camera started with; read once, before the test zooms.
	float M_GameCameraBaseArmLength = -1.f;
	// Every promotion effect component seen so far, to tell one the pool hands out a second time.
	TArray<TWeakObjectPtr<UNiagaraComponent>> M_SeenEffectComponents;
	int32 M_ReusedEffectComponentCount = 0;

	UPROPERTY()
	TArray<FInfantryVeterancyTestSquad> M_TestSquads;

	UPROPERTY()
	TObjectPtr<ACameraActor> M_Camera;

	void Check(bool bCondition, const FString& Description, const FString& Details = FString());
	float GetNow() const;
	void EnterPhase(EInfantryVeterancyTestPhase NewPhase);
	void Finish();

	void TickWaitingForStart();
	bool FindAnchor(FVector& OutAnchor) const;
	void SpawnTestSquad(ESquadSubtype Subtype, const FString& Label, const FString& ExpectedIconSetName,
	                    const FVector& Location);
	void TickWaitingForSquads();
	void CheckExperienceLevels(const FInfantryVeterancyTestSquad& TestSquad);

	void PromoteAllSquadsOneLevel();
	void PromoteSquadOneLevel(const FInfantryVeterancyTestSquad& TestSquad);
	void TickCheckingPromotion();
	/** @return True while the pictures of this level's promotion effect are still being taken. */
	bool TickPromotionEffectPictures(float SecondsSincePromotion);
	void CheckPromotionEffects();
	void CheckPromotionEffectDrawn(const UNiagaraComponent* Effect, const FString& Prefix);
	void CheckPromotionEffectsReleased();
	void LogPromotionEffectSetup() const;
	/** @return The promotion effect components of this world that are emitting now. */
	TArray<UNiagaraComponent*> FindEmittingPromotionEffects() const;
	int32 GetPlayerSquadCount() const;
	float GetDistanceToNearestPlayerSquadEffectSpot(const FVector& Location) const;
	FVector GetSquadsCentre() const;
	void ViewFromGameCamera(const FVector& Focus);
	/** @brief The German and Soviet test squads stand in each other's range; they would shoot each other dead. */
	void HoldFireOfAllSquads() const;
	void CheckPromotedSquad(FInfantryVeterancyTestSquad& TestSquad);
	void CheckLevelUpBehaviour(const FInfantryVeterancyTestSquad& TestSquad);
	void CheckRankIcon(const FInfantryVeterancyTestSquad& TestSquad);
	/** @brief Compares the squad's stats with the base stats scaled by every bonus up to M_PromotedLevel. */
	void CheckStatsMatchLevel(const FInfantryVeterancyTestSquad& TestSquad, const FInfantryVeterancyTestStats& Stats,
	                          const FString& Prefix);

	void StartReinforcementCheck();
	void TickCheckingReinforcement();

	static bool GetSoldierStats(const ASquadUnit* Soldier, FInfantryVeterancyTestStats& OutStats);
	void ViewFrom(const FVector& Focus, float Distance, float Pitch) const;
	void RequestScreenshot(const FString& Label);
};
