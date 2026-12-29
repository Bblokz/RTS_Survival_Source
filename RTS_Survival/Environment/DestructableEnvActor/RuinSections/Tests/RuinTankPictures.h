// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class ACameraActor;
class ADestructableEnvActor;
class ATankMaster;
struct FRuinSectionEvent;

/**
 * @brief Pictures of one tank that shoots one house (-RTSRuinFallPictures beside -RTSRuinFall=Tank): the street before, every shot, then every
 * second frame from the first crack until some seconds after the wall lies. Use a fixed time step. They land in Saved/Paris/ruins2/fall/show/<tag>.
 */
class FRuinTankPictures
{
public:
	static bool GetIsWanted();
	/** @return Whether materials are still being made: a picture now would show a grey street. */
	static bool GetIsWaitingForMaterials();

	/** @brief Puts the camera beside the tank where it sees both the tank and the wall. */
	void Start(UWorld& World, const ADestructableEnvActor& House, const ATankMaster& Tank);
	/** @brief Once a frame from the attack order on. */
	void Step(UWorld& World, double Seconds);
	void NoteShot() { M_FramesSinceShot = 0; ++M_Shots; }
	void NoteFall(const FRuinSectionEvent& Event, bool bIsLanded, double Seconds);
	/** @return Whether the first wall lies long enough, or none fell in time. */
	bool GetIsDone(double Seconds) const;
	/** @brief Holds the view on the camera; the game would take it back. */
	void HoldView(const UWorld& World) const;

private:
	static bool GetIsClear(const UWorld& World, const FVector& Eye, const FVector& Target, const AActor& Wanted);
	FString GetLabel() const;

	TWeakObjectPtr<ACameraActor> M_Camera;
	TWeakObjectPtr<const AActor> M_House;
	double M_StartedAt = -1.;
	double M_LoosenedAt = -1.;
	double M_LandedAt = -1.;
	int32 M_Frame = 0;
	int32 M_Shots = 0;
	int32 M_FramesSinceShot = INDEX_NONE;
};
