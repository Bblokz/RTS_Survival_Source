// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "WorldBuilderGameMode.generated.h"

/**
 * @brief Opens a template map as the world builder instead of as a match: pass it in the travel URL
 * (?game=/Script/RTS_Survival.WorldBuilderGameMode). It removes the match actors before any of them begins play.
 */
UCLASS()
class AWorldBuilderGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWorldBuilderGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

private:
	/** Fog of war, mission managers, enemy controllers and such; the scenery, light and navmesh stay. */
	void RemoveMatchActors() const;
	static bool GetIsKeptInBuilder(const AActor& Actor);
};
