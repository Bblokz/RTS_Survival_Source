// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderCoopIntro.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderCoopDirector.generated.h"

class ACPPController;
class AWorldBuilderCoopStatus;
class FCoopArrivalDirector;
class FWorldBuilderNetSkirmish;
class UCoopBerlinArrival;
class UW_WorldBuilderCoopHud;
class UWorldBuilderTerrain;
enum class EWorldBuilderCoopResult : uint8;
struct FRTSCoopMatchSetup;
struct FRTSMatchStart;

/**
 * @brief Runs a match of two people on a custom map: the host brings in both headquarters and columns, then the enemy.
 * Co-op is lost with either headquarters and won with every objective done or the enemy's base gone. In a skirmish
 * (FWorldBuilderNetSkirmish) the last team wins. The guest only follows its camera and the status.
 */
UCLASS()
class UWorldBuilderCoopDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/**
	 * @brief Prepares the match on both PCs; call while the map is applied, before any actor begins play.
	 * @param Document The co-op or skirmish map.
	 * @param Terrain Its ground.
	 * @param Objects The actors of its objects.
	 */
	void InitMatch(const TSharedRef<FWorldBuilderDocument>& Document, UWorldBuilderTerrain& Terrain,
	               const TArray<TWeakObjectPtr<AActor>>& Objects);

	/** @return Class paths that a match on the map creates after its start. */
	static TArray<FString> ListClasses(const FWorldBuilderDocument& Document);

	const AWorldBuilderCoopStatus* GetStatus() const { return M_Status; }
	/** @return Whether both columns have arrived and the enemy was brought in. */
	bool GetHasStartedEnemy() const { return bM_HasStartedEnemy; }

	/** @brief Goes back to the menu. A host that leaves before the end first tells the guest why the match stops. */
	void LeaveMatch();

private:
	void SpawnStatus();
	/** @return Index of the start of a human player, 1 or 2. */
	int32 GetStartIndex(int32 Player) const;
	void ShowPlayers();
	void LeaveNow() const;
	/** The host in a skirmish: brings in the AI players and starts to judge. */
	void StartSkirmish();
	/** A rival who left has lost; an ally's army is taken over by the host, as in co-op. */
	void CheckGuestLeft(const FRTSMatchStart& Start) const;
	/** The co-op start finds the start of each player by the tag of a player start; the template has only one, untagged. */
	void SpawnPlayerStarts() const;
	bool GetIsValidStatus() const;
	/** @return False while this PC has no controller of its own yet. */
	bool TryStartView(const FRTSMatchStart& Start);
	void ShowHud(ACPPController& Controller);
	/** Shows what the triggers have brought since the last time; whoever comes back into a match only gets the marks. */
	void ShowNewTriggers();
	/** Lets this PC play the intro, flights and titles. */
	void AllowFilms() const;
	/** Plays the intro when the host begins it, and the flights and titles that ShowNewTriggers has brought. */
	void ShowFilms();
	/** Moves the icons that follow units, and gives the screen back once the match is over. */
	void ShowMarks(float PassedSeconds);
	void StepHost(const FRTSMatchStart& Start);
	bool StartArrival(int64 Now);
	void StartEnemy();
	void ApplyDifficulty(const FRTSCoopMatchSetup& Setup) const;
	void ShareStarts() const;
	void JudgeMatch();
	bool GetIsWon(const TArray<int32>& ObjectivesLeft);
	/** The Soviet production comes and goes while a base is built, so it must have been there and stay away. */
	bool GetIsEnemyBaseGone();
	void EndMatch(EWorldBuilderCoopResult Result, const FString& Reason);

	TSharedPtr<FWorldBuilderDocument> M_Document;
	TSharedPtr<FCoopArrivalDirector> M_Arrival;
	// Null in co-op.
	TSharedPtr<FWorldBuilderNetSkirmish> M_Skirmish;
	TArray<TWeakObjectPtr<AActor>> M_Objects;

	UPROPERTY()
	TObjectPtr<UWorldBuilderTerrain> M_Terrain = nullptr;

	UPROPERTY()
	TObjectPtr<UCoopBerlinArrival> M_ArrivalUnits = nullptr;

	UPROPERTY()
	TObjectPtr<AWorldBuilderCoopStatus> M_Status = nullptr;

	UPROPERTY()
	TObjectPtr<UW_WorldBuilderCoopHud> M_Hud = nullptr;

	bool bM_HasView = false;
	bool bM_HasStartedEnemy = false;
	bool bM_HadEnemyBase = false;
	FWorldBuilderShownReader M_ShownReader;
	FWorldBuilderCoopIntroReader M_IntroReader;
	float M_SecondsUntilMarks = 0.f;
	int32 M_ChecksWon = 0;
	double M_NextJudgeSeconds = 0.0;
	FTimerHandle M_LeaveTimer;
};
