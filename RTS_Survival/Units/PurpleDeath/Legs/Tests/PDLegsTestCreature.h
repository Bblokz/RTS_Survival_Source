// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Units/PurpleDeath/Legs/PDLegsSolver.h"

class FAutomationTestBase;

/** Measures of a creature in the shape of a star, taken from the sketches of the Purple Death units. */
struct FPDTestCreature
{
	const TCHAR* Name = TEXT("");
	TArray<double> LegAzimuths;
	// Distance from the middle and height of hip and knee, and distance of the claw.
	double HipRadius = 30.0;
	double HipHeight = 62.0;
	double KneeRadius = 82.0;
	double KneeHeight = 107.0;
	double ClawRadius = 122.0;
	bool bHasThreeParts = false;
	// Length of a short upright foot below the leg, or 0.
	double FootLength = 0.0;
	// Fastest speed in cm/s, and how nimble it starts, stops and turns compared to a Crawler.
	double Speed = 500.0;
	double Nimble = 1.0;

	TArray<FPDRigBone> MakeBones() const;

	static FPDTestCreature MakeCrawler();
	static FPDTestCreature MakeQuillWalker();
	/** The Quill Walker as it was modelled: with a short foot under two long parts. */
	static FPDTestCreature MakeFootedWalker();
	static FPDTestCreature MakeMortarBloom();
	static FPDTestCreature MakeFourLegged();
	static TArray<FPDTestCreature> MakeAll();
	/** A body without legs, with four teeth in a ring and a fringe on both sides. */
	static TArray<FPDRigBone> MakeRamBones();
};

/** A way to go: speed, turning and ground, and what happens on the way. */
struct FPDTestCourse
{
	const TCHAR* Name = TEXT("");
	double Seconds = 6.0;
	FPDLegsTuning Tuning;
	TFunction<double(double)> GetSpeed = [](double) { return 0.0; };
	TFunction<double(double)> GetYawRate = [](double) { return 0.0; };
	TFunction<double(double, double)> GetGround = [](double, double) { return 0.0; };
	// Called before each update with the time, the time step, the solver and the place of the creature.
	TFunction<void(double, double, FPDLegsSolver&, FTransform&)> OnFrame;

	/** Straight on, slowly and fast, curves, stops, turns on the spot, kerbs, slopes and standing. */
	static TArray<FPDTestCourse> MakeAll(const FPDTestCreature& Creature);
};

/** Worst values of a walk; distances in cm. */
struct FPDTestResult
{
	double LargestSlide = 0.0;
	double LargestStretch = 0.0;
	// Distance between a planted claw and the place where its leg is drawn.
	double LargestMiss = 0.0;
	// Furthest that a foot on the ground turned away from how it stands at rest, in degrees.
	double LargestFootLean = 0.0;
	int32 MostInAir = 0;
	int32 NumNeighboursInAir = 0;
	int32 NumKneesDown = 0;
	int32 NumSteps = 0;
	int32 NumQuestions = 0;
	// Speeds of what is drawn, relative to the creature: claws (cm/s), knees and body (radians or lengths per second).
	double FastestClaw = 0.0;
	double FastestBody = 0.0;
	double FastestTurn = 0.0;
	double MicrosecondsPerUpdate = 0.0;

	void Merge(const FPDTestResult& Other);
};

/** Drives a solver over a course and measures what a player would see. */
FPDTestResult WalkTestCourse(
	FPDLegRig Rig, const FPDTestCourse& Course, double FrameSeconds, uint32 Seed, const FString& RecordTo = FString());

/** Checks a walk against the numbers that were agreed for these units. */
void CheckTestWalk(FAutomationTestBase& Test, const FString& Where, const FPDTestResult& Result, const FPDLegRig& Rig);

#endif
