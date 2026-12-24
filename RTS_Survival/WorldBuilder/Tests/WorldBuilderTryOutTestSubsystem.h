// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "WorldBuilderTryOutTestSubsystem.generated.h"

class UW_WorldBuilder;
struct FWorldBuilderTrigger;

/**
 * @brief Tries a map as its maker does, started with -RTSWorldBuilderTryOutTest in the builder: "Play, starting with this
 * trigger", the lobby, the faction selection, the match, the match once more, the main menu and the builder, which then shows
 * what the triggers did. Logs RTS_WORLDBUILDER_TRY_TEST RESULT PASS or FAIL. Needs the map "WB automatic mission".
 */
UCLASS()
class UWorldBuilderTryOutTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	/** @return Whether the stage of this level is done, so that the next level may open. */
	bool TryStage();
	void LeaveStage();
	bool TryPlayFromBuilder();
	bool GetHasChosenTriggerRun() const;
	void OpenLobbyMap();
	void OpenMatch() const;
	void CheckBuilderAgain();
	/** @return The builder's screen once its map is ready, or null. */
	UW_WorldBuilder* FindBuilder() const;
	void Check(bool bCondition, const FString& Name, const FString& Details = FString());
	void Finish();

	bool bM_IsLeft = false;
	double M_FirstTickSeconds = 0.0;
};
