// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "WarsawCampaignTestSubsystem.generated.h"

class AFactionPlayerController;
class AWorldPlayerController;
class UWorld;

/**
 * @brief Plays the way a player takes: faction map, world map, Ger_Warschau, back to the world map.
 * -WarsawCampaign=<Breakthrough|Strike> -RTSWorldCampaignSaveSlot=<name> -WarsawScript="..."
 * Ger_Warschau is not on the world map yet, so in memory it takes the place of the Berlin mission. The script plays the
 * mission and must win it. Without an own save slot the run refuses to start: it would replace the real campaign.
 * The log lines start with RTS_WARSAW campaign.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawCampaignTestSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Tick(float Seconds);
	void OpenFactionMap(const UWorld& World);
	/** @brief One choice of the menu per call, in the order of the screens. */
	void ChooseNext(AFactionPlayerController& Controller);
	void OnWorldMap(AWorldPlayerController& Controller);
	/** @brief Logs what the campaign gave the mission, once; then waits for the result screen and presses Continue. */
	void OnMission(const UWorld& World);
	void Quit(const TCHAR* Why) const;

	FTSTicker::FDelegateHandle M_Handle;
	FString M_Doctrine;
	int32 M_Choice = 0;
	float M_SecondsInAll = 0.f;
	float M_SecondsOnWorldMap = 0.f;
	bool bM_HasOpenedFactionMap = false;
	bool bM_WasInMission = false;
	bool bM_HasContinued = false;
};
