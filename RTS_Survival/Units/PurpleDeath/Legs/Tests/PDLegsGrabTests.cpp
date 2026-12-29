// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "PDLegsTestCreature.h"
#include "PDLegsTestTank.h"

namespace PDLegsGrabTestPrivate
{
	using namespace PDLegsTestTank;

	/** What happens to the creature on the vehicle. */
	struct FGrabScene
	{
		const TCHAR* Name = TEXT("");
		double Seconds = 7.0;
		double DriveSpeed = 0.0;
		double TurretSpeed = 0.0;
		// It lets go at this time; below 0 never.
		double LetsGoAt = -1.0;
		bool bDies = false;
	};

	struct FResult
	{
		bool bHasStarted = false;
		double AllHeldAt = -1.0;
		double Slide = 0.0;
		double Miss = 0.0;
		double DeepestLeg = 0.0;
		double ShallowSting = 1.0;
		double DeepSting = 0.0;
		double FastestBody = 0.0;
		int32 NumLetGo = 0;
		double LastFraction = 0.0;
		// How high the hips are at the end, and how far outside of the vehicle.
		double HipHeight = 0.0;
		double FromVehicle = 0.0;
		bool bStandsAtTheEnd = false;
	};

	void Aim(FPDGrabTarget& Tank, const double Yaw)
	{
		const FQuat Turn(FVector::UpVector, Yaw);
		Tank.Axis = FVector(10.0, 0.0, Deck);
		Tank.TurretYaw = Yaw;
		Tank.Parts[1].Place = FTransform(Turn, Tank.Axis);
		Tank.GunFrom = Tank.Axis + FVector(0.0, 0.0, 45.0);
		Tank.GunTo = Tank.GunFrom + Turn.RotateVector(FVector(420.0, 0.0, 0.0));
	}

	FPDLegRig MakeLatcher()
	{
		FPDTestCreature Latcher = FPDTestCreature::MakeFourLegged();
		Latcher.LegAzimuths = {-32.0, 32.0, -90.0, 90.0, -148.0, 148.0};
		Latcher.HipRadius = 40.0;
		Latcher.HipHeight = 155.0;
		Latcher.KneeRadius = 150.0;
		Latcher.KneeHeight = 265.0;
		Latcher.ClawRadius = 262.0;
		Latcher.bHasThreeParts = true;
		FPDLegRig Rig;
		FString Problem;
		Rig.Read(Latcher.MakeBones(), Problem);
		return Rig;
	}

	void AnswerGround(FPDLegsSolver& Solver)
	{
		TArray<FPDGroundQuestion> Questions;
		Solver.GetGroundQuestions(Questions);
		for (const FPDGroundQuestion& Question : Questions)
		{
			Solver.AnswerGround(Question.Leg, true, FVector(Question.From.X, Question.From.Y, 0.0));
		}
	}

	/** @return How deep a leg runs through the vehicle, in cm. A claw may touch what it holds. */
	double GetDepth(const FPDLegsSolver& Solver, const FPDGrabTarget& Tank, const FTransform& Hull, const int32 Leg)
	{
		constexpr double LastShare = 0.7;
		double Deepest = 0.0;
		const int32 NumParts = Solver.GetRig().Legs[Leg].NumParts;
		for (int32 Part = 0; Part < NumParts; ++Part)
		{
			for (double Share = 0.1; Share <= (Part == NumParts - 1 ? LastShare : 1.0); Share += 0.1)
			{
				const FVector Point = Hull.InverseTransformPosition(
					FMath::Lerp(Solver.GetDrawnJoint(Leg, Part), Solver.GetDrawnJoint(Leg, Part + 1), Share));
				bool bIsTurret = false;
				Deepest = FMath::Max(Deepest, Tank.GetHeight(Point, bIsTurret) - Point.Z);
			}
		}
		return Deepest;
	}

	/** Watches the claws and the body while the creature sits on the vehicle. */
	void LookAtHold(const FPDLegsSolver& Solver, const FPDGrabTarget& Tank, const FTransform& Hull, TArray<FVector>& LastOnHull,
		FResult& Result)
	{
		const FPDLegsGrab& Grab = Solver.GetGrab();
		int32 NumHooked = 0;
		for (int32 Leg = 0; Leg < Solver.GetFeet().Num(); ++Leg)
		{
			const FVector Claw = Solver.GetDrawnJoint(Leg, Solver.GetRig().Legs[Leg].NumParts);
			const FVector OnHull = Hull.InverseTransformPosition(Claw);
			const bool bIsHooked = Grab.GetIsOnVehicle() && Grab.GetIsHooked(Leg);
			NumHooked += bIsHooked ? 1 : 0;
			if (bIsHooked)
			{
				Result.Miss = FMath::Max(Result.Miss, FVector::Dist(Claw, Solver.GetFeet()[Leg].Position));
				Result.Slide = LastOnHull[Leg].IsZero() ? Result.Slide
					: FMath::Max(Result.Slide, FVector::Dist(OnHull, LastOnHull[Leg]));
			}
			Result.NumLetGo += not bIsHooked && not LastOnHull[Leg].IsZero() && Grab.GetIsOnVehicle() ? 1 : 0;
			LastOnHull[Leg] = bIsHooked ? OnHull : FVector::ZeroVector;
			if (Grab.GetIsOnVehicle())
			{
				Result.DeepestLeg = FMath::Max(Result.DeepestLeg, GetDepth(Solver, Tank, Hull, Leg));
			}
		}
		Result.AllHeldAt = Result.AllHeldAt < 0.0 && NumHooked == LastOnHull.Num() ? 0.0 : Result.AllHeldAt;
	}

	FResult Watch(const FGrabScene& Scene, const uint32 Seed, const double FrameSeconds)
	{
		constexpr double Waits = 0.5;
		constexpr double PumpsFrom = 2.5;
		FResult Result;
		FPDGrabTarget Tank = MakeTank();
		Aim(Tank, 0.0);
		FPDLegsSolver Solver;
		Solver.Init(MakeLatcher(), FPDLegsTuning(), Seed);
		const double Heading = 2.1 * Seed;
		const FVector From = FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.0) * -550.0;
		FTransform Component(FQuat(FVector::UpVector, Heading), From);
		FTransform Hull;
		Solver.Restart(Component);
		TArray<FVector> LastOnHull;
		LastOnHull.Init(FVector::ZeroVector, Solver.GetFeet().Num());
		FVector LastHips = FVector::ZeroVector;
		bool bHasLetGo = false;
		for (double Time = -Waits; Time < Scene.Seconds; Time += FrameSeconds)
		{
			const double Driving = FMath::Clamp(Time - 2.0, 0.0, 1.0);
			Hull.SetRotation(FQuat(FVector::UpVector, 0.35 * FMath::Sin(Driving * Time) * (Scene.DriveSpeed > 0.0 ? 1.0 : 0.0)));
			Hull.AddToTranslation(Hull.GetRotation().GetForwardVector() * (Scene.DriveSpeed * Driving * FrameSeconds));
			Aim(Tank, Scene.TurretSpeed * FMath::Max(Time - 2.0, 0.0));
			if (Time >= 0.0 && not Result.bHasStarted)
			{
				Result.bHasStarted = Solver.StartGrab(Tank, Hull);
				if (not Result.bHasStarted)
				{
					return Result;
				}
			}
			if (Solver.GetNeedsVehicle())
			{
				Solver.MoveGrabbed(Tank, Hull);
			}
			if (Scene.LetsGoAt >= 0.0 && Time >= Scene.LetsGoAt && not bHasLetGo)
			{
				bHasLetGo = true;
				Component = Scene.bDies || not Solver.GetGrab().GetIsOnVehicle() ? Component
					: FTransform(Hull.GetRotation(), Hull.TransformPosition(FVector(0.0, 620.0, 0.0)));
				Scene.bDies ? Solver.StartDeath(false) : Solver.StopGrab();
			}
			else if (Solver.GetGrab().GetIsOnVehicle() && not bHasLetGo)
			{
				Component = Solver.GetGrabSeat();
			}
			AnswerGround(Solver);
			Solver.Update(Component, FrameSeconds);
			LookAtHold(Solver, Tank, Hull, LastOnHull, Result);
			Result.AllHeldAt = Result.AllHeldAt == 0.0 ? Time : Result.AllHeldAt;
			const FVector Hips = Solver.GetMotion().ToWorld(Solver.GetBodyPose().ToComponent(Solver.GetRig().HipCentre));
			Result.FastestBody = LastHips.IsZero() ? 0.0 : FMath::Max(Result.FastestBody, FVector::Dist(Hips, LastHips) / FrameSeconds);
			LastHips = Hips;
			if (Time > PumpsFrom && Solver.GetGrab().GetPhase() == EPDGrabPhase::Hold)
			{
				Result.ShallowSting = FMath::Min(Result.ShallowSting, Solver.GetGrab().GetStingDepth());
				Result.DeepSting = FMath::Max(Result.DeepSting, Solver.GetGrab().GetStingDepth());
				Result.LastFraction = Solver.GetGrab().GetFraction();
			}
		}
		Result.HipHeight = LastHips.Z;
		const FVector OnHull = Hull.InverseTransformPosition(LastHips);
		Result.FromVehicle = FMath::Max(FMath::Abs(OnHull.Y) - 178.0, FMath::Abs(OnHull.X) - 280.0);
		Result.bStandsAtTheEnd = not Solver.GetIsGrabbing() && Solver.GetFeet().ContainsByPredicate([](const FPDFoot& Foot)
		{
			return Foot.State == EPDFootState::Planted;
		});
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsGrabFieldTest, "RTS.PurpleDeath.Legs.GrabShape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsGrabFieldTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsGrabTestPrivate;
	FPDGrabTarget Tank = MakeTank();
	Aim(Tank, 0.5 * UE_DOUBLE_PI);
	bool bIsTurret = false;
	TestTrue(TEXT("deck"), FMath::Abs(Tank.GetHeight(FVector(200.0, 0.0, 0.0), bIsTurret) - Deck) < 1.0 && not bIsTurret);
	TestTrue(TEXT("fender beside the deck"), FMath::Abs(Tank.GetHeight(FVector(0.0, 140.0, 0.0), bIsTurret) - FenderHeight) < 1.0);
	TestTrue(TEXT("nothing beside the fender"), Tank.GetHeight(FVector(0.0, 166.0, 0.0), bIsTurret) == FPDGrabField::Nothing);
	TestTrue(TEXT("a thin rod is no hold"), Tank.GetHeight(FVector(0.0, 176.0, 0.0), bIsTurret) == FPDGrabField::Nothing);
	TestTrue(TEXT("roof"), FMath::Abs(Tank.GetHeight(Tank.Axis, bIsTurret) - RoofHeight) < 1.0 && bIsTurret);
	// The bin behind the turret points to the right hand side now.
	Tank.GetHeight(FVector(10.0, -150.0, 0.0), bIsTurret);
	TestTrue(TEXT("the turret turns with its bin"), bIsTurret);
	const FPDGrabField Empty = FPDGrabField::Build(TArray<FVector>(), TArray<uint32>());
	TestFalse(TEXT("no triangles, no shape"), Empty.GetIsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsGrabTest, "RTS.PurpleDeath.Legs.GrabHoldsOn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsGrabTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsGrabTestPrivate;
	const FGrabScene Scenes[] = {{TEXT("stands")}, {TEXT("drives and turns"), 7.0, 420.0}, {TEXT("turret turns"), 8.0, 0.0, 0.9},
		{TEXT("turret whirls"), 8.0, 0.0, 2.2}};
	for (const FGrabScene& Scene : Scenes)
	{
		for (uint32 Seed = 1; Seed <= 6; ++Seed)
		{
			const FResult Result = Watch(Scene, Seed, Seed % 3 == 0 ? 1.0 / 24.0 : (Seed % 3 == 1 ? 1.0 / 60.0 : 1.0 / 144.0));
			const FString Who = FString::Printf(TEXT("%s, seed %d"), Scene.Name, Seed);
			if (not TestTrue(Who + TEXT(": it finds a hold"), Result.bHasStarted))
			{
				continue;
			}
			TestTrue(FString::Printf(TEXT("%s: all claws hold (%.2f s)"), *Who, Result.AllHeldAt),
				Result.AllHeldAt > 0.5 && Result.AllHeldAt < 2.5);
			TestTrue(FString::Printf(TEXT("%s: claws do not slide over the hull (%.2f cm)"), *Who, Result.Slide), Result.Slide < 0.5);
			TestTrue(FString::Printf(TEXT("%s: legs reach their claws (%.2f cm)"), *Who, Result.Miss), Result.Miss < 0.5);
			TestTrue(FString::Printf(TEXT("%s: no leg in the vehicle (%.0f cm)"), *Who, Result.DeepestLeg), Result.DeepestLeg < 12.0);
			TestTrue(FString::Printf(TEXT("%s: the sting pumps (%.2f to %.2f)"), *Who, Result.ShallowSting, Result.DeepSting),
				Result.ShallowSting < 0.3 && Result.DeepSting > 0.9);
			TestTrue(Who + TEXT(": it holds fully"), Result.LastFraction > 0.99);
			TestTrue(FString::Printf(TEXT("%s: the body does not jump (%.0f cm/s)"), *Who, Result.FastestBody), Result.FastestBody < 1700.0);
			if (Scene.TurretSpeed > 0.0)
			{
				TestTrue(FString::Printf(TEXT("%s: legs give way to the gun (%d)"), *Who, Result.NumLetGo), Result.NumLetGo >= 3);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsGrabEndTest, "RTS.PurpleDeath.Legs.GrabLetsGo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsGrabEndTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsGrabTestPrivate;
	for (uint32 Seed = 1; Seed <= 8; ++Seed)
	{
		for (const double Speed : {0.0, 350.0})
		{
			// From the first moment of the crouch on: also before it has jumped, and in the air.
			const double LetsGoAt = Seed <= 4 ? 0.3 * Seed : 4.0;
			const FGrabScene Alive{TEXT("jumps off"), LetsGoAt + 4.0, Speed, 0.0, LetsGoAt, false};
			const FResult Off = Watch(Alive, Seed, 1.0 / 60.0);
			const FString Who = FString::Printf(TEXT("seed %d, %.0f cm/s"), Seed, Speed);
			TestTrue(Who + TEXT(": it stands on its feet again"), Off.bStandsAtTheEnd);
			TestTrue(FString::Printf(TEXT("%s: at its own height (%.0f cm)"), *Who, Off.HipHeight), FMath::Abs(Off.HipHeight - 155.0) < 30.0);
			TestTrue(FString::Printf(TEXT("%s: the body does not jump (%.0f cm/s)"), *Who, Off.FastestBody), Off.FastestBody < 1700.0);

			const FGrabScene Dead{TEXT("dies"), 14.0, Speed, 0.0, 4.0 + 0.2 * Seed, true};
			const FResult Fallen = Watch(Dead, Seed, 1.0 / 60.0);
			TestTrue(FString::Printf(TEXT("%s: dead it lies on the ground (%.0f cm)"), *Who, Fallen.HipHeight), Fallen.HipHeight < 130.0);
			TestTrue(FString::Printf(TEXT("%s: and beside the vehicle (%.0f cm)"), *Who, Fallen.FromVehicle),
				Fallen.FromVehicle > 0.0);
			TestTrue(FString::Printf(TEXT("%s: the fall has no jump (%.0f cm/s)"), *Who, Fallen.FastestBody), Fallen.FastestBody < 1700.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsThrowTest, "RTS.PurpleDeath.Legs.Throw",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsThrowTest::RunTest(const FString& Parameters)
{
	constexpr double ThrowSeconds = 2.4;
	constexpr double StartsAt = 3.0;
	for (const double FrameSeconds : {1.0 / 20.0, 1.0 / 60.0, 1.0 / 144.0})
	{
		FPDLegRig Rig;
		FString Problem;
		Rig.Read(FPDTestCreature::MakeMortarBloom().MakeBones(), Problem);
		const double Size = Rig.Size;
		FPDLegsSolver Solver;
		Solver.Init(MoveTemp(Rig), FPDLegsTuning(), 5);
		Solver.SetCarriedWeight(0.8);
		Solver.Restart(FTransform::Identity);
		Solver.SetBraced(true);
		double Braced = 0.0;
		double Lowest = 0.0;
		double Pushed = 0.0;
		double Largest = 0.0;
		double LastTravel = 0.0;
		double SnapsAt = -1.0;
		double Slide = 0.0;
		TArray<FVector> Claws;
		for (double Time = 0.0; Time < StartsAt + ThrowSeconds + 1.0; Time += FrameSeconds)
		{
			if (Time >= StartsAt && Time < StartsAt + FrameSeconds)
			{
				Braced = Solver.GetBodyPose().Offset.Z;
				TestTrue(TEXT("it is braced before it throws"), Solver.GetIsBraceSettled());
				Solver.PlayThrow(FVector::ForwardVector, ThrowSeconds);
				for (int32 Leg = 0; Leg < Solver.GetFeet().Num(); ++Leg)
				{
					Claws.Add(Solver.GetDrawnJoint(Leg, Solver.GetRig().Legs[Leg].NumParts));
				}
			}
			PDLegsGrabTestPrivate::AnswerGround(Solver);
			Solver.Update(FTransform::Identity, FrameSeconds);
			for (int32 Leg = 0; Leg < Claws.Num(); ++Leg)
			{
				Slide = FMath::Max(Slide, FVector::Dist(Claws[Leg], Solver.GetDrawnJoint(Leg, Solver.GetRig().Legs[Leg].NumParts)));
			}
			Lowest = Claws.IsEmpty() ? 0.0 : FMath::Min(Lowest, Solver.GetBodyPose().Offset.Z - Braced);
			Pushed = Claws.IsEmpty() ? 0.0 : FMath::Min(Pushed, Solver.GetBodyPose().Offset.X);
			Largest = FMath::Max(Largest, 1.0 - Solver.GetFringe().GetSacScale().X);
			const double Travel = Solver.GetThrow().GetTravel();
			SnapsAt = LastTravel < -0.8 && Travel > LastTravel + 0.05 && SnapsAt < 0.0 ? Time - StartsAt : SnapsAt;
			LastTravel = Travel;
		}
		const FString Who = FString::Printf(TEXT("%.0f fps"), 1.0 / FrameSeconds);
		const double Wanted = FPDLegsThrow::ReleaseShare * ThrowSeconds;
		TestTrue(FString::Printf(TEXT("%s: the tube snaps when the pod leaves (%.2f s)"), *Who, SnapsAt),
			FMath::Abs(SnapsAt - Wanted) < 0.03 + 2.0 * FrameSeconds);
		TestTrue(FString::Printf(TEXT("%s: the body is pressed down (%.0f cm)"), *Who, Lowest), Lowest < -0.05 * Size);
		TestTrue(FString::Printf(TEXT("%s: and pushed back (%.0f cm)"), *Who, Pushed), Pushed < -0.008 * Size);
		TestTrue(FString::Printf(TEXT("%s: the sac empties (%.2f)"), *Who, Largest), Largest > 0.2);
		TestTrue(FString::Printf(TEXT("%s: the claws stay (%.2f cm)"), *Who, Slide), Slide < 1.0);
		TestTrue(Who + TEXT(": nothing is left of it"), not Solver.GetThrow().GetIsActive() && LastTravel == 0.0);
	}
	return true;
}

#endif
