// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RTS_Survival/Missions/Velbert/Tests/VelbertTurnMeter.h"

#include "VelbertScriptSubsystem.generated.h"

class AVelbertDirector;

/**
 * @brief Plays a list of skip-forward commands without a person, over several map loads:
 * -VelbertScript="Go LieTwo;Wait 8;State;March lie_2;Wait 40;State;Quit"
 * Words that only a script knows: Wait <game seconds>, Ground <seconds> (waits for the navigation), Nav, Exec <console command>, Shot <name>,
 * Lamp <seconds> (from then on the blackout is pressed so long before each plane and again after it, and all the time while the column is awaited or on the map; 0 = no more), Save <radixite> <seconds>
 * (waits for so much radixite), Past <text> <count> (when the state holds this text, the next commands are left out), Turns (how long vehicles turned on the spot since the last Turns), Quit. Everything else goes to
 * VelbertDeveloper::Run. Each command waits until the mission has started. The log lines start with RTS_VELBERT script.
 */
UCLASS()
class RTS_SURVIVAL_API UVelbertScriptSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Tick(float Seconds);
	void RunNext(AVelbertDirector& Director);
	/** @brief "Until stage=Lie2 300": waits until the state holds this text, at most so many seconds, and cuts every film. */
	void WaitForState(AVelbertDirector& Director, const TArray<FString>& Words);
	/** @brief "Force 60": waits until the units of the player and the howitzers are loaded, at most so many seconds. */
	void WaitForUnits(const AVelbertDirector& Director, int32 Left);
	/** @brief "Save 300 90": waits until the player owns so much radixite, at most so many seconds. */
	void WaitForRadixite(const AVelbertDirector& Director, const TArray<FString>& Words);
	/** @brief "Past stage=GoHome 6": nobody goes on with the work of a stage that is over; leaves out the next commands. */
	void LeaveOutWhenPast(AVelbertDirector& Director, const TArray<FString>& Words);
	/** @brief What a player does all the time beside the fighting: dark while a plane comes, light for the training queues between them. */
	void StepLamp(AVelbertDirector& Director);
	/** @return True when nothing has moved for so long that the run is broken. */
	bool GetIsStuck(float Seconds, bool bIsReady);

	TArray<FString> M_Commands;
	FTSTicker::FDelegateHandle M_Handle;
	// World time at which the next command runs; negative = as soon as the mission is ready.
	double M_NextAt = -1.0;
	TWeakObjectPtr<AVelbertDirector> M_Director;
	// The director of the map that Go leaves behind.
	TWeakObjectPtr<AVelbertDirector> M_Left;
	// The director whose script runs.
	TWeakObjectPtr<AVelbertDirector> M_Started;
	float M_SecondsWithoutMission = 0.f;
	// Dark so long before a plane; 0 = the script itself presses the blackout.
	float M_LampLead = 0.f;
	double M_NextLampAt = 0.0;
	FVelbertTurnMeter M_TurnMeter;
};
