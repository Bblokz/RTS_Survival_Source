// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "PDLegsTestTank.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormSolver.h"

namespace PDWormTestPrivate
{
	constexpr double ToDegrees = 57.29578;
	constexpr double LargestBend = 27.0;
	constexpr double LargestCoilBend = 30.0;

	/** The four worms with the numbers of their meshes. */
	struct FKind
	{
		const TCHAR* Name;
		int32 NumSpine;
		double Bone;
		double HeadX;
		double Height;
		int32 NumJaws;
		double Mouth;
		EPDWormWay Way;
	};

	const FKind Kinds[] = {{TEXT("Burrower"), 28, 50.0, 390.0, 78.0, 4, 66.0, EPDWormWay::Humps},
		{TEXT("Reclaimer"), 28, 52.0, 460.0, 114.87, 9, 230.0, EPDWormWay::Humps},
		{TEXT("Lasher"), 32, 80.0, 300.0, 67.0, 3, 172.0, EPDWormWay::Snake},
		{TEXT("Root Runner"), 32, 36.0, 210.0, 47.5, 3, 140.0, EPDWormWay::Screw}};

	FPDWormRig MakeRig(const FKind& Kind)
	{
		TArray<FPDRigBone> Bones;
		const auto Add = [&Bones](const FString& Name, const int32 Parent, const FVector& Place)
		{
			FPDRigBone& Bone = Bones.AddDefaulted_GetRef();
			Bone.Name = Name;
			Bone.Parent = Parent;
			Bone.RestPose = FTransform(Place);
		};
		Add(TEXT("root"), INDEX_NONE, FVector::ZeroVector);
		for (int32 Index = 0; Index < Kind.NumSpine; ++Index)
		{
			const double X = Kind.HeadX - Kind.Bone * (Kind.NumSpine - Index);
			Add(FString::Printf(TEXT("spine_%02d"), Index + 1), Index, FVector(X, 0.0, Kind.Height));
		}
		Add(TEXT("head"), Kind.NumSpine, FVector(Kind.HeadX, 0.0, Kind.Height));
		for (int32 Jaw = 0; Jaw < Kind.NumJaws; ++Jaw)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Jaw / Kind.NumJaws;
			const FVector Out(20.0, 30.0 * FMath::Cos(Angle), 30.0 * FMath::Sin(Angle));
			Add(FString::Printf(TEXT("jaw_%02d"), Jaw + 1), Kind.NumSpine + 1, FVector(Kind.HeadX, 0.0, Kind.Height) + Out);
		}
		FPDWormRig Rig;
		FString Problem;
		Rig.Read(Bones, Problem);
		Rig.HeadLength = Kind.Mouth;
		return Rig;
	}

	/** Runs one worm and keeps its worst numbers. */
	struct FWormScene
	{
		FPDWormSolver Solver;
		double FrameSeconds = 1.0 / 60.0;
		FVector Unit = FVector::ZeroVector;
		double Yaw = 0.0;
		FTransform Hull = FTransform::Identity;
		FPDGrabTarget Tank;

		double Bend = 0.0;
		double Stretch = 0.0;
		double OffRails = 0.0;
		double Jump = 0.0;
		double Roll = 0.0;
		double InTank = 0.0;
		TArray<FVector> Last;
		TArray<FVector> LastSpeed;

		FWormScene(const FKind& Kind, const double FramesPerSecond, const uint32 Seed)
			: FrameSeconds(1.0 / FramesPerSecond)
		{
			Solver.Init(MakeRig(Kind), Kind.Way, Seed);
			Solver.Restart(GetPlace());
		}

		FTransform GetPlace() const
		{
			return FTransform(FQuat(FVector::UpVector, Yaw), Unit);
		}

		FVector GetAhead(const double Forward, const double Side, const double Up) const
		{
			return GetPlace().TransformPosition(FVector(Forward, Side, Up));
		}

		void Run(const double Seconds, const double Speed, const double Turn = 0.0)
		{
			const int32 NumFrames = FMath::RoundToInt32(Seconds / FrameSeconds);
			for (int32 Frame = 0; Frame < NumFrames; ++Frame)
			{
				Yaw += Turn * FrameSeconds;
				Unit += FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0) * (Speed * FrameSeconds);
				TArray<FPDWormQuestion> Questions;
				Solver.GetGroundQuestions(Questions);
				for (const FPDWormQuestion& Question : Questions)
				{
					Solver.AnswerGround(Question.Joint, 0.0);
				}
				if (Solver.GetIsOnVehicle())
				{
					Solver.MoveVehicle(Tank, Hull);
				}
				const bool bCrawled = Solver.GetPhase() == EPDWormPhase::Crawls;
				Solver.Update(GetPlace(), FrameSeconds);
				Look(bCrawled && Solver.GetPhase() == EPDWormPhase::Crawls);
			}
		}

		void Look(const bool bIsOnRails)
		{
			const TArray<FVector>& Joints = Solver.GetPose().Joints;
			const TArray<double>& Lengths = Solver.GetRig().Lengths;
			TArray<FVector> Speeds;
			Bend = FMath::Max(Bend, Solver.GetPose().GetSharpestBend() * ToDegrees);
			for (int32 Joint = 0; Joint < Joints.Num(); ++Joint)
			{
				Speeds.Add(Last.IsEmpty() ? FVector::ZeroVector : (Joints[Joint] - Last[Joint]) / FrameSeconds);
				Jump = LastSpeed.IsEmpty() ? Jump : FMath::Max(Jump, FVector::Dist(Speeds[Joint], LastSpeed[Joint]));
				if (Joint + 1 < Joints.Num())
				{
					Stretch = FMath::Max(Stretch, FMath::Abs(FVector::Dist(Joints[Joint], Joints[Joint + 1]) - Lengths[Joint]));
					Roll = FMath::Max(Roll, GetRoll(Joint));
				}
				OffRails = bIsOnRails ? FMath::Max(OffRails, GetFromTrail(Joints[Joint])) : OffRails;
				InTank = Solver.GetIsOnVehicle() ? FMath::Max(InTank, GetDepth(Joints[Joint])) : InTank;
			}
			LastSpeed = Last.IsEmpty() ? TArray<FVector>() : Speeds;
			Last = Joints;
		}

		/** @return How far a bone is twisted round its own axis against the one before. */
		double GetRoll(const int32 Joint) const
		{
			const TArray<FQuat>& Rotations = Solver.GetPose().Rotations;
			const FVector Before = Rotations[Joint].GetForwardVector();
			const FVector After = Rotations[Joint + 1].GetForwardVector();
			const FVector Carried = FQuat::FindBetweenNormals(Before, After).RotateVector(Rotations[Joint].GetUpVector());
			const double Cosine = FVector::DotProduct(Carried, Rotations[Joint + 1].GetUpVector());
			return FMath::Acos(FMath::Clamp(Cosine, -1.0, 1.0)) * ToDegrees;
		}

		double GetFromTrail(const FVector& Place) const
		{
			const TArray<FPDWormPoint>& Points = Solver.GetTrail().GetPoints();
			double Nearest = 1.0e9;
			for (int32 Index = 1; Index < Points.Num(); ++Index)
			{
				const FVector From = Points[Index - 1].Position;
				const FVector Along = Points[Index].Position - From;
				const double Share = FVector::DotProduct(Place - From, Along) / FMath::Max(FVector::DotProduct(Along, Along), 0.0001);
				Nearest = FMath::Min(Nearest, FVector::Dist(From + Along * FMath::Clamp(Share, 0.0, 1.0), Place));
			}
			return Nearest;
		}

		/** @return How far the axis of the body is below the skin of the tank. */
		double GetDepth(const FVector& Place) const
		{
			bool bIsTurret = false;
			const FVector OnHull = Hull.InverseTransformPosition(Place);
			return Tank.GetHeight(OnHull, bIsTurret) - OnHull.Z;
		}

		double GetMouthMiss(const FVector& Target) const
		{
			return FVector::Dist(Solver.GetMouth(), Target);
		}
	};

	FString Name(const FKind& Kind, const TCHAR* What, const double Number)
	{
		return FString::Printf(TEXT("%s: %s (%.2f)"), Kind.Name, What, Number);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormCrawlTest, "RTS.PurpleDeath.Worm.Crawl",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDWormCrawlTest::RunTest(const FString& Parameters)
{
	using namespace PDWormTestPrivate;
	for (const FKind& Kind : Kinds)
	{
		for (const double Frames : {24.0, 60.0, 144.0})
		{
			FWormScene Scene(Kind, Frames, 3);
			const double Speed = Kind.Way == EPDWormWay::Screw ? 180.0 : 320.0;
			Scene.Run(1.0, 0.0);
			Scene.Run(5.0, Speed);
			Scene.Run(3.0, Speed, 0.5);
			Scene.Run(3.0, 0.0);
			TestTrue(Name(Kind, TEXT("no bone gets longer"), Scene.Stretch), Scene.Stretch < 0.01);
			TestTrue(Name(Kind, TEXT("no kinks"), Scene.Bend), Scene.Bend < LargestBend);
			TestTrue(Name(Kind, TEXT("no twist"), Scene.Roll), Scene.Roll < 15.0);
			const bool bIsScrew = Kind.Way == EPDWormWay::Screw;
			TestTrue(Name(Kind, TEXT("the body follows the way of the head"), Scene.OffRails), bIsScrew || Scene.OffRails < 0.05);
			const double Behind = (Scene.Solver.GetPose().Joints.Last() - Scene.Unit).Size2D();
			TestTrue(Name(Kind, TEXT("it keeps up with its unit"), Behind), Behind < 0.5 * Kind.HeadX + 450.0);
		}
		FWormScene Moved(Kind, 60.0, 1);
		Moved.Run(1.0, 200.0);
		Moved.Unit += FVector(6000.0, 0.0, 0.0);
		Moved.Solver.Update(Moved.GetPlace(), Moved.FrameSeconds);
		const double Off = (Moved.Solver.GetPose().Joints.Last() - Moved.Unit).Size2D();
		TestTrue(Name(Kind, TEXT("a unit that is put elsewhere has its worm there at once"), Off), Off < 0.6 * Kind.HeadX + 150.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormStrikeTest, "RTS.PurpleDeath.Worm.RisesAndStrikes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDWormStrikeTest::RunTest(const FString& Parameters)
{
	using namespace PDWormTestPrivate;
	for (const FKind& Kind : Kinds)
	{
		for (const double Frames : {24.0, 60.0, 144.0})
		{
			FWormScene Scene(Kind, Frames, 5);
			Scene.Run(1.5, 300.0);
			const FVector Look = Scene.GetAhead(1100.0, 250.0, 0.0);
			TestFalse(Name(Kind, TEXT("it cannot strike from under the ground"), Frames), Scene.Solver.Strike(Look, 1.5));
			if (Kind.Way == EPDWormWay::Screw)
			{
				TestFalse(Name(Kind, TEXT("it only drills"), Frames), Scene.Solver.Surface(Look));
				break;
			}
			TestTrue(Name(Kind, TEXT("it comes up"), Frames), Scene.Solver.Surface(Look));
			Scene.Run(3.0, 0.0);
			const double Height = Scene.Solver.GetPose().Joints.Last().Z;
			TestTrue(Name(Kind, TEXT("it stands"), Height), Scene.Solver.GetPhase() == EPDWormPhase::Raised && Height > 220.0);

			const FVector Target = Scene.GetAhead(850.0, 180.0, 90.0);
			constexpr double StrikeSeconds = 1.6;
			TestTrue(Name(Kind, TEXT("it strikes"), Frames), Scene.Solver.Strike(Target, StrikeSeconds));
			Scene.Run(StrikeSeconds * FPDWormArm::HitShare + 0.05, 0.0);
			const double Miss = Scene.GetMouthMiss(Target);
			TestTrue(Name(Kind, TEXT("its mouth is there when it hits"), Miss), Miss < 90.0);
			Scene.Run(2.0, 0.0);
			Scene.Run(5.0, 300.0);
			TestTrue(Name(Kind, TEXT("it follows its unit again"), Frames), Scene.Solver.GetPhase() == EPDWormPhase::Crawls);
			TestTrue(Name(Kind, TEXT("no kinks"), Scene.Bend), Scene.Bend < LargestBend);
			TestTrue(Name(Kind, TEXT("no bone gets longer"), Scene.Stretch), Scene.Stretch < 0.01);
			TestTrue(Name(Kind, TEXT("no twist"), Scene.Roll), Scene.Roll < 25.0);
			TestTrue(Name(Kind, TEXT("nothing jumps"), Scene.Jump), Scene.Jump < 3500.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormDragTest, "RTS.PurpleDeath.Worm.Drags",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDWormDragTest::RunTest(const FString& Parameters)
{
	using namespace PDWormTestPrivate;
	const FKind& Kind = Kinds[1];
	FWormScene Scene(Kind, 60.0, 2);
	Scene.Run(1.5, 300.0);
	Scene.Solver.Surface(Scene.GetAhead(900.0, 0.0, 0.0));
	Scene.Run(3.0, 0.0);
	FVector Wreck = Scene.GetAhead(800.0, 0.0, 90.0);
	Scene.Solver.Strike(Wreck, 1.6);
	Scene.Run(0.8, 0.0);
	TestTrue(TEXT("it holds the wreck"), Scene.Solver.StartDrag(Wreck));
	double Miss = 0.0;
	for (int32 Frame = 0; Frame < 360; ++Frame)
	{
		Wreck.X -= 150.0 * Scene.FrameSeconds;
		Scene.Solver.MoveDragged(Wreck);
		Scene.Run(Scene.FrameSeconds, -150.0);
		Miss = Frame > 60 ? FMath::Max(Miss, Scene.GetMouthMiss(Wreck)) : Miss;
	}
	TestTrue(Name(Kind, TEXT("its mouth stays at the wreck"), Miss), Miss < 150.0);
	TestTrue(Name(Kind, TEXT("no kinks"), Scene.Bend), Scene.Bend < LargestBend);
	TestTrue(Name(Kind, TEXT("no bone gets longer"), Scene.Stretch), Scene.Stretch < 0.01);
	Scene.Solver.StopDrag();
	Scene.Run(1.0, 0.0);
	TestTrue(TEXT("it stands again"), Scene.Solver.GetPhase() == EPDWormPhase::Raised);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormCoilTest, "RTS.PurpleDeath.Worm.Coils",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDWormCoilTest::RunTest(const FString& Parameters)
{
	using namespace PDWormTestPrivate;
	const FKind& Kind = Kinds[2];
	for (const double Frames : {24.0, 60.0, 144.0})
	{
		FWormScene Scene(Kind, Frames, 4);
		Scene.Tank = PDLegsTestTank::MakeTank();
		Scene.Hull = FTransform(FQuat::Identity, FVector(1500.0, 200.0, 0.0));
		Scene.Run(1.5, 250.0);
		if (not TestTrue(TEXT("it finds a way up"), Scene.Solver.StartCoil(Scene.Tank, Scene.Hull)))
		{
			return false;
		}
		Scene.Run(5.0, 0.0);
		TestTrue(Name(Kind, TEXT("it is wound round the tank"), Frames), Scene.Solver.GetCoilFraction() >= 1.0);
		double Stab = 0.0;
		for (int32 Frame = 0; Frame < 4.0 * Frames; ++Frame)
		{
			Scene.Hull.AddToTranslation(FVector(-120.0 * Scene.FrameSeconds, 0.0, 0.0));
			Scene.Run(Scene.FrameSeconds, 0.0);
			Stab = FMath::Max(Stab, Scene.Solver.GetStylet());
		}
		TestTrue(Name(Kind, TEXT("it stabs at the roof"), Stab), Stab > 0.95);
		TestTrue(Name(Kind, TEXT("its body never goes through the tank"), Scene.InTank), Scene.InTank < 1.0);
		Scene.Solver.StopCoil();
		Scene.Run(9.0, 0.0);
		TestTrue(Name(Kind, TEXT("it goes back to its unit"), Frames), Scene.Solver.GetPhase() == EPDWormPhase::Crawls);
		TestTrue(Name(Kind, TEXT("no kinks"), Scene.Bend), Scene.Bend < LargestCoilBend);
		TestTrue(Name(Kind, TEXT("no bone gets longer"), Scene.Stretch), Scene.Stretch < 0.01);
		TestTrue(Name(Kind, TEXT("nothing jumps"), Scene.Jump), Scene.Jump < 3500.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormDeathTest, "RTS.PurpleDeath.Worm.Dies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDWormDeathTest::RunTest(const FString& Parameters)
{
	using namespace PDWormTestPrivate;
	for (const FKind& Kind : Kinds)
	{
		for (const bool bIsRaised : {false, true})
		{
			FWormScene Scene(Kind, 60.0, 7);
			Scene.Run(1.5, 250.0);
			if (bIsRaised)
			{
				Scene.Solver.Surface(Scene.GetAhead(900.0, 0.0, 0.0));
				Scene.Run(3.0, 0.0);
			}
			Scene.Jump = 0.0;
			Scene.Solver.StartDeath(false);
			Scene.Run(0.1, 0.0);
			const double Start = Scene.Jump;
			TestTrue(Name(Kind, TEXT("it does not jump when it dies"), Start), Start < 1000.0);
			Scene.Run(12.0, 0.0);
			TestTrue(Name(Kind, TEXT("it lies still"), 0.0), Scene.Solver.GetFall().GetIsLying());
			double Highest = -1.0e9;
			for (const FVector& Joint : Scene.Solver.GetPose().Joints)
			{
				Highest = FMath::Max(Highest, Joint.Z);
			}
			TestTrue(Name(Kind, TEXT("it lies on the ground"), Highest), Highest < 2.6 * Kind.Height);
			TestTrue(Name(Kind, TEXT("its bones stay as long as they are"), Scene.Stretch), Scene.Stretch < 0.5);
			TestTrue(Name(Kind, TEXT("it does not fold"), Scene.Bend), Scene.Bend < 45.0);
			const FVector Lies = Scene.Solver.GetPose().Joints.Last();
			Scene.Run(2.0, 300.0);
			TestTrue(Name(Kind, TEXT("it stays where it lies"), 0.0), FVector::Dist(Lies, Scene.Solver.GetPose().Joints.Last()) < 1.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormCostTest, "RTS.PurpleDeath.Worm.Cost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDWormCostTest::RunTest(const FString& Parameters)
{
	using namespace PDWormTestPrivate;
	for (const FKind& Kind : Kinds)
	{
		FWormScene Scene(Kind, 60.0, 1);
		constexpr int32 NumFrames = 600;
		double Cheapest = 1.0e9;
		// The best of some rounds: other programs use the same processor.
		for (int32 Round = 0; Round < 5; ++Round)
		{
			const uint64 Start = FPlatformTime::Cycles64();
			for (int32 Frame = 0; Frame < NumFrames; ++Frame)
			{
				Scene.Unit.X += 3.0;
				Scene.Solver.Update(Scene.GetPlace(), Scene.FrameSeconds);
			}
			Cheapest = FMath::Min(Cheapest, 1000.0 * FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start) / NumFrames);
		}
		AddInfo(FString::Printf(TEXT("%s: %.1f microseconds per frame"), Kind.Name, Cheapest));
		TestTrue(Name(Kind, TEXT("microseconds per frame"), Cheapest), Cheapest < 400.0);
	}
	return true;
}

#endif
