// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "CoopLookTest.generated.h"

class ACPPController;
class AFowManager;

/** The places whose fog is compared between the maps. */
enum class ECoopLookStep : uint8
{
	WaitForPlayer,
	OwnBase,
	// Ground that only the arrival film showed.
	MapMiddle,
	NeverSeen,
	SeenBefore,
	FullScreen,
	Done
};

/**
 * @brief Takes a picture of the own base, of ground nobody has seen and of ground seen earlier, on any co-op map and on
 * both PCs, and logs what the fog holds there. Start with -RTSCoopLook=<seconds after the arrival film>; add
 * -RTSCoopLookFullScreen to press the full screen key at the end, and -RTSCoopLookTag=<name> to name the pictures. The games close themselves.
 */
UCLASS()
class UCoopLookTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	/** @return Whether the match runs and the screen belongs to the player again. */
	bool GetIsPlayerInCharge(const ACPPController& Controller) const;
	/** Says now and then which of those conditions is missing. */
	void LogWait(const ACPPController* Controller);
	void Begin(ECoopLookStep Step, ACPPController& Controller);
	/** @param bWasSeen True for ground that was seen earlier, false for ground nobody saw. */
	bool FindHiddenGround(bool bWasSeen, FVector& OutPlace) const;
	void LogPlace(const ACPPController& Controller) const;
	void LogFog(const AFowManager& Fog) const;
	/** @return False when the step has to wait for ground of its kind; sets the place to look at. */
	bool ChoosePlace(ECoopLookStep Step, const ACPPController& Controller);
	/** Sends one vehicle of the host far away: with every unit at home no ground is ever left behind. */
	void SendScout(const ACPPController& Controller);
	void TakePicture() const;
	const TCHAR* GetStepName() const;

	FVector M_Home = FVector::ZeroVector;
	FVector M_Place = FVector::ZeroVector;
	double M_StepSeconds = 0.0;
	ECoopLookStep M_Step = ECoopLookStep::WaitForPlayer;
	double M_LastWaitLogSeconds = 0.0;
	bool bM_HasPicture = false;
	bool bM_HasScout = false;
};
