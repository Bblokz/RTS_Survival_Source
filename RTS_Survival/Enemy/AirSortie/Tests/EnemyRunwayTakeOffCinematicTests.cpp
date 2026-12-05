// Copyright (C) Bas Blokzijl - All rights reserved.

// RTS.Enemy.RunwaySortie.TakeOffCinematic: the skippable shot of an airstrip's first take-off
// (FEnemyRunwayTakeOffShot, UEnemyRunwaySortieData::FirstTakeOffCinematic). A simulated take-off
// (FAircraftRunwayTakeOff) on the Berlin boulevard runway is flown through the shot with Berlin's own data:
// the shot opens before lift-off, the lift-off happens inside it, the Il-2 stays in frame the whole shot, and at the
// lift-off it passes between the camera and the Reichstag with the Reichstag in the picture.

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "LevelSequence.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieData.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwayTakeOffCinematic.h"
#include "RTS_Survival/Units/Aircraft/AircraftRunway/AircraftRunwayTakeOff.h"

namespace EnemyRunwayTakeOffCinematicTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float StepSeconds = 1.f / 60.f;
	constexpr float MaxSimulatedSeconds = 180.f;
	// Cruise speeds (cm/s) the Berlin shot must work for: the Il-2 (about 25 m/s) up to a fast attack aircraft.
	const float CruiseSpeeds[] = {2500.f, 4000.f};
	// The shot counts as "small" up to this long.
	constexpr float MaxSmallShotSeconds = 15.f;
	// The lift-off must be on screen with at least this much shot before and after it.
	constexpr float MinSecondsAroundLiftOff = 1.f;
	// A subject counts as in frame this many degrees inside the edge of the field of view.
	constexpr float FrameMarginDegrees = 3.f;
	// Placed BLV_SturmovikSorties on Ger_Berlin (Source/Tools/BerlinMap/mission/place_sturmovik_sorties.py).
	const FVector BerlinRollStart(-2210.f, -30170.f, -10.f);
	const FVector BerlinLiftOff(-2360.f, -14740.f, -60.f);
	const TArray<FVector> BerlinClimbOutPoints = {FVector(-2420.f, -8260.f, 3300.f), FVector(-2560.f, 1500.f, 4500.f)};
	// The built Reichstag ruin (DZ_Reichstag in BerlinMissionScripting.md section 6).
	const FVector2D BerlinReichstag(8100.f, -15500.f);
	constexpr float BerlinReichstagMaxDistance = 2500.f;

	const TCHAR* const BerlinSortieDataPath =
		TEXT("/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/DataAssets/DA_Berlin_SturmovikSorties."
			"DA_Berlin_SturmovikSorties");

	FAircraftRunwayTakeOffRoute MakeBerlinRoute(const FAircraftRunwayTakeOffTuning& Tuning)
	{
		FAircraftRunwayTakeOffRoute Route;
		Route.RollStart = BerlinRollStart;
		Route.LiftOff = BerlinLiftOff;
		Route.ClimbOutPoints = BerlinClimbOutPoints;
		Route.Tuning = Tuning;
		return Route;
	}

	/** @return Signed 2D side of Point relative to the runway (positive = left of the direction of travel). */
	float GetSideOfRunway(const FAircraftRunwayTakeOffRoute& Route, const FVector& Point)
	{
		const FVector Forward = FEnemyRunwayTakeOffShot::GetRunwayDirection(Route);
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
		return FVector::DotProduct(Point - Route.LiftOff, Side);
	}

	/** What one simulated take-off looked like through the shot. */
	struct FShotRecord
	{
		bool bOpened = false;
		float OpenSeconds = -1.f;
		float LiftOffSeconds = -1.f;
		float WorstAircraftYawOff = 0.f;
		float BackdropYawOffAtOpen = -1.f;
		float BackdropYawOffAtLiftOff = -1.f;
		float AircraftDistanceAtLiftOff = 0.f;
		float BackdropDistanceAtLiftOff = 0.f;
		FVector CameraAtLiftOff = FVector::ZeroVector;
	};

	/** Flies a take-off and plays the shot the way UEnemyRunwayTakeOffCinematic does (opens, eases, follows). */
	FShotRecord FlyThroughShot(const FAircraftRunwayTakeOffRoute& Route,
	                           const FEnemyRunwayTakeOffCinematicSettings& Settings, const float CruiseSpeed)
	{
		FShotRecord Record;
		FAircraftRunwayTakeOff TakeOff;
		if (not TakeOff.Start(Route, CruiseSpeed))
		{
			return Record;
		}
		float Seconds = 0.f;
		while (TakeOff.GetIsActive() && Seconds < MaxSimulatedSeconds)
		{
			const EAircraftRunwayTakeOffPhase PhaseBefore = TakeOff.GetPhase();
			const FAircraftRunwayTakeOffPose Pose = TakeOff.Tick(StepSeconds);
			Seconds += StepSeconds;
			if (not Record.bOpened && FEnemyRunwayTakeOffShot::GetShouldOpenShot(Route, Settings, Pose.Location))
			{
				Record.bOpened = true;
				Record.OpenSeconds = Seconds;
			}
			if (not Record.bOpened)
			{
				continue;
			}
			const float ShotTime = Seconds - Record.OpenSeconds;
			if (ShotTime > Settings.ShotSeconds)
			{
				break;
			}
			const float Alpha = FMath::InterpEaseInOut(0.f, 1.f, ShotTime / Settings.ShotSeconds, 2.f);
			const FVector Camera = FEnemyRunwayTakeOffShot::GetCameraLocation(Route, Settings, Alpha);
			const FVector LookAt = FEnemyRunwayTakeOffShot::GetLookAt(Pose.Location, Settings);
			Record.WorstAircraftYawOff = FMath::Max(Record.WorstAircraftYawOff,
			                                        FEnemyRunwayTakeOffShot::GetYawOffViewDegrees(
				                                        Camera, LookAt, Pose.Location));
			if (Record.BackdropYawOffAtOpen < 0.f)
			{
				Record.BackdropYawOffAtOpen = FEnemyRunwayTakeOffShot::GetYawOffViewDegrees(
					Camera, LookAt, Settings.BackdropLocation);
			}
			const bool bJustLifted = PhaseBefore == EAircraftRunwayTakeOffPhase::Rolling
				&& TakeOff.GetPhase() != EAircraftRunwayTakeOffPhase::Rolling;
			if (bJustLifted)
			{
				Record.LiftOffSeconds = Seconds;
				Record.CameraAtLiftOff = Camera;
				Record.BackdropYawOffAtLiftOff = FEnemyRunwayTakeOffShot::GetYawOffViewDegrees(
					Camera, LookAt, Settings.BackdropLocation);
				Record.AircraftDistanceAtLiftOff = FVector::Dist(Camera, Pose.Location);
				Record.BackdropDistanceAtLiftOff = FVector::Dist(Camera, Settings.BackdropLocation);
			}
		}
		return Record;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyRunwayTakeOffCinematicCameraSideTest,
                                 "RTS.Enemy.RunwaySortie.TakeOffCinematic.CameraStandsAcrossFromTheBackdrop",
                                 EnemyRunwayTakeOffCinematicTestsPrivate::TestFlags)

bool FEnemyRunwayTakeOffCinematicCameraSideTest::RunTest(const FString& Parameters)
{
	using namespace EnemyRunwayTakeOffCinematicTestsPrivate;
	FAircraftRunwayTakeOffRoute Route;
	Route.RollStart = FVector::ZeroVector;
	Route.LiftOff = FVector(10000.f, 0.f, 0.f);
	Route.ClimbOutPoints = {FVector(20000.f, 0.f, 3000.f)};
	FEnemyRunwayTakeOffCinematicSettings Settings;
	Settings.CameraSideDistance = 4000.f;
	Settings.CameraBackDistance = 2000.f;
	Settings.CameraHeight = 1000.f;
	Settings.CameraDriftDistance = 1000.f;
	Settings.OpenDistanceBeforeLiftOff = 3000.f;

	for (const float BackdropY : {6000.f, -6000.f})
	{
		Settings.BackdropLocation = FVector(10000.f, BackdropY, 500.f);
		const FVector Camera = FEnemyRunwayTakeOffShot::GetCameraLocation(Route, Settings, 0.f);
		TestTrue(FString::Printf(TEXT("backdrop at y %.0f: camera on the other side"), BackdropY),
		         GetSideOfRunway(Route, Camera) * GetSideOfRunway(Route, Settings.BackdropLocation) < 0.f);
		TestEqual(TEXT("camera side distance"), static_cast<float>(FMath::Abs(Camera.Y)), Settings.CameraSideDistance, 0.1f);
		TestEqual(TEXT("camera starts back from the lift-off"), static_cast<float>(Camera.X), 8000.f, 0.1f);
		TestEqual(TEXT("camera height"), static_cast<float>(Camera.Z), 1000.f, 0.1f);
		TestEqual(TEXT("camera drifts along the runway"),
		          static_cast<float>(FEnemyRunwayTakeOffShot::GetCameraLocation(Route, Settings, 1.f).X), 9000.f, 0.1f);
	}
	TestFalse(TEXT("closed while far down the runway"),
	          FEnemyRunwayTakeOffShot::GetShouldOpenShot(Route, Settings, FVector(5000.f, 0.f, 0.f)));
	TestTrue(TEXT("opens inside the open distance"),
	         FEnemyRunwayTakeOffShot::GetShouldOpenShot(Route, Settings, FVector(7500.f, 0.f, 0.f)));
	TestTrue(TEXT("open once past the lift-off point"),
	         FEnemyRunwayTakeOffShot::GetShouldOpenShot(Route, Settings, FVector(12000.f, 0.f, 500.f)));
	TestEqual(TEXT("runway left before lift-off"),
	          FEnemyRunwayTakeOffShot::GetRunwayLeftBeforeLiftOff(Route, FVector(7500.f, 300.f, 0.f)), 2500.f, 0.1f);

	Settings.BackdropLookWeight = 0.f;
	TestEqual(TEXT("weight 0 aims at the aircraft"),
	          FEnemyRunwayTakeOffShot::GetLookAt(FVector(1.f, 2.f, 3.f), Settings), FVector(1.f, 2.f, 3.f), 0.01f);
	TestEqual(TEXT("yaw off view of a point straight ahead"),
	          FEnemyRunwayTakeOffShot::GetYawOffViewDegrees(FVector::ZeroVector, FVector(100.f, 0.f, 0.f),
	                                                        FVector(500.f, 0.f, 50.f)), 0.f, 0.01f);
	TestEqual(TEXT("yaw off view of a point at 90 degrees"),
	          FEnemyRunwayTakeOffShot::GetYawOffViewDegrees(FVector::ZeroVector, FVector(100.f, 0.f, 0.f),
	                                                        FVector(0.f, -500.f, 0.f)), 90.f, 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyRunwayTakeOffCinematicDefaultsTest,
                                 "RTS.Enemy.RunwaySortie.TakeOffCinematic.OffByDefault",
                                 EnemyRunwayTakeOffCinematicTestsPrivate::TestFlags)

bool FEnemyRunwayTakeOffCinematicDefaultsTest::RunTest(const FString& Parameters)
{
	// Airstrips other than Berlin's keep taking off without a shot.
	TestFalse(TEXT("sortie data default has no take-off shot"),
	          GetDefault<UEnemyRunwaySortieData>()->FirstTakeOffCinematic.bEnabled);
	TestTrue(TEXT("skippable by default"), FEnemyRunwayTakeOffCinematicSettings().bAllowSkipping);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyRunwayTakeOffCinematicBerlinTest,
                                 "RTS.Enemy.RunwaySortie.TakeOffCinematic.BerlinFirstSturmovikInFrontOfReichstag",
                                 EnemyRunwayTakeOffCinematicTestsPrivate::TestFlags)

bool FEnemyRunwayTakeOffCinematicBerlinTest::RunTest(const FString& Parameters)
{
	using namespace EnemyRunwayTakeOffCinematicTestsPrivate;
	const UEnemyRunwaySortieData* const SortieData = LoadObject<UEnemyRunwaySortieData>(nullptr,
		BerlinSortieDataPath);
	if (not TestNotNull(TEXT("DA_Berlin_SturmovikSorties loads"), SortieData))
	{
		return false;
	}
	const FEnemyRunwayTakeOffCinematicSettings& Settings = SortieData->FirstTakeOffCinematic;
	TestTrue(TEXT("the first take-off is filmed"), Settings.bEnabled);
	TestTrue(TEXT("the shot can be skipped (hold Space)"), Settings.bAllowSkipping);
	TestTrue(TEXT("the shot is small"), Settings.ShotSeconds > 0.f && Settings.ShotSeconds <= MaxSmallShotSeconds);
	TestNotNull(TEXT("its clock sequence loads"), Settings.Sequence.LoadSynchronous());
	TestTrue(TEXT("the backdrop is the Reichstag"),
	         FVector2D::Distance(FVector2D(Settings.BackdropLocation), BerlinReichstag) <= BerlinReichstagMaxDistance);

	const FAircraftRunwayTakeOffRoute Route = MakeBerlinRoute(SortieData->TakeOffTuning);
	const float HalfFieldOfView = Settings.FieldOfView * 0.5f - FrameMarginDegrees;
	TestTrue(TEXT("camera on the far side of the runway from the Reichstag"),
	         GetSideOfRunway(Route, FEnemyRunwayTakeOffShot::GetCameraLocation(Route, Settings, 0.f))
	         * GetSideOfRunway(Route, Settings.BackdropLocation) < 0.f);
	for (const float CruiseSpeed : CruiseSpeeds)
	{
		const FShotRecord Record = FlyThroughShot(Route, Settings, CruiseSpeed);
		const FString Speed = FString::Printf(TEXT("cruise %.0f cm/s: "), CruiseSpeed);
		AddInfo(Speed + FString::Printf(TEXT("opens %.1f s, lift-off %.1f s, worst aircraft yaw off %.1f, Reichstag "
			                                 "yaw off %.1f / %.1f"), Record.OpenSeconds, Record.LiftOffSeconds,
		                                 Record.WorstAircraftYawOff, Record.BackdropYawOffAtOpen,
		                                 Record.BackdropYawOffAtLiftOff));
		if (not TestTrue(Speed + TEXT("the shot opens"), Record.bOpened))
		{
			continue;
		}
		TestTrue(Speed + TEXT("lift-off inside the shot"), Record.LiftOffSeconds > 0.f);
		const float LiftOffIntoShot = Record.LiftOffSeconds - Record.OpenSeconds;
		TestTrue(Speed + TEXT("the roll is seen before the lift-off"), LiftOffIntoShot >= MinSecondsAroundLiftOff);
		TestTrue(Speed + TEXT("the climb is seen after the lift-off"),
		         LiftOffIntoShot <= Settings.ShotSeconds - MinSecondsAroundLiftOff);
		TestTrue(Speed + TEXT("the aircraft stays in frame"), Record.WorstAircraftYawOff <= HalfFieldOfView);
		TestTrue(Speed + TEXT("the Reichstag is in frame when the shot opens"),
		         Record.BackdropYawOffAtOpen >= 0.f && Record.BackdropYawOffAtOpen <= HalfFieldOfView);
		TestTrue(Speed + TEXT("the Reichstag is in frame at the lift-off"),
		         Record.BackdropYawOffAtLiftOff >= 0.f && Record.BackdropYawOffAtLiftOff <= HalfFieldOfView);
		TestTrue(Speed + TEXT("the aircraft lifts off in front of the Reichstag"),
		         Record.AircraftDistanceAtLiftOff < Record.BackdropDistanceAtLiftOff);
	}
	return true;
}

#endif
