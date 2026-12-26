// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawBattleLog.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawBattlePlayer.h"
#include "RTS_Survival/Missions/Warsaw/Tests/WarsawSalvoTest.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "WarsawScriptSubsystem.generated.h"

class AWarsawDirector;

/**
 * @brief Plays a list of skip-forward commands without a person, over several map loads:
 * -WarsawScript="Go Crossing;Wait 8;State;March slip_n;Wait 40;State;Quit"
 * Words that only a script knows: Wait <game seconds>, Ground <seconds> (waits for the navigation), Record (writes the losses of a battle),
 * Fight <layout points> (attacks about as a person does), Quit. Everything else goes to
 * WarsawDeveloper::Run. Each command waits until the mission has started. The log lines start with RTS_WARSAW script.
 */
UCLASS()
class RTS_SURVIVAL_API UWarsawScriptSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Tick(float Seconds);
	void RunNext(AWarsawDirector& Director);
	/** @return True when nothing has moved for so long that the run is broken. */
	bool GetIsStuck(float Seconds, bool bIsReady);

	TArray<FString> M_Commands;
	FWarsawBattleLog M_Battle;
	FWarsawBattlePlayer M_Attacker;
	FWarsawSalvoTest M_Salvo;
	FTSTicker::FDelegateHandle M_Handle;
	// World time at which the next command runs; negative = as soon as the mission is ready.
	double M_NextAt = -1.0;
	TWeakObjectPtr<AWarsawDirector> M_Director;
	// The director of the map that Go leaves behind.
	TWeakObjectPtr<AWarsawDirector> M_Left;
	float M_SecondsWithoutMission = 0.f;
};
