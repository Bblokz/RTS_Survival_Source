// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "PDLegsTestCreature.h"
#include "PDLegsTestDeath.h"
#include "PDLegsTestWorld.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDLegsAnimProxy.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDSquadLegsAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"

namespace PDLegsMeshTestPrivate
{
	using namespace PDLegsTestWorld;

	const TCHAR* const MeshFolder = TEXT("/Game/RTS_Survival/Units/PurpleDeath");
	const TCHAR* const RecordFolder = TEXT("PurpleFaction/units/legs/plots/csv");
	constexpr double FrameSeconds = FFloorWorld::FrameSeconds;
	const TCHAR* const PartOfTank = TEXT("HuskTank");
	// Creatures with longer legs than this are vehicles.
	constexpr double LongestSquadLeg = 260.0;

	TArray<USkeletalMesh*> LoadMeshes()
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		Registry.ScanPathsSynchronous({MeshFolder});
		FARFilter Filter;
		Filter.PackagePaths.Add(MeshFolder);
		Filter.ClassPaths.Add(USkeletalMesh::StaticClass()->GetClassPathName());
		Filter.bRecursivePaths = true;
		TArray<FAssetData> Assets;
		Registry.GetAssets(Filter, Assets);
		TArray<USkeletalMesh*> Meshes;
		for (const FAssetData& Asset : Assets)
		{
			USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Asset.GetAsset());
			if (IsValid(Mesh) && Mesh->GetRefSkeleton().FindBoneIndex(TEXT("body")) != INDEX_NONE)
			{
				Meshes.Add(Mesh);
			}
		}
		// A mesh that is still being compiled is not animated.
		FAssetCompilingManager::Get().FinishAllCompilation();
		return Meshes;
	}

	/** How such a mesh moves in the game. */
	FPDTestCreature GetMover(const FPDLegRig& Rig)
	{
		const bool bIsSquad = Rig.Size < LongestSquadLeg;
		FPDTestCreature Creature = bIsSquad ? FPDTestCreature::MakeCrawler() : FPDTestCreature::MakeQuillWalker();
		return Creature;
	}

	/** Worst distances in cm between the bones as they are drawn, the solver and the ground. */
	struct FBoneCheck
	{
		double Error = 0.0;
		double Slide = 0.0;
		double FromGround = 0.0;
		int32 NumChecked = 0;
		TArray<FVector> LastClaws;

		void Look(const USkeletalMeshComponent& Component)
		{
			const FPDLegsSolver& Solver = FSquadAccess::Get(Component);
			const FPDLegRig& Rig = Solver.GetRig();
			LastClaws.SetNum(Rig.Legs.Num());
			for (int32 Leg = 0; Leg < Rig.Legs.Num(); ++Leg)
			{
				const FPDLeg& RigLeg = Rig.Legs[Leg];
				const FPDFoot& Foot = Solver.GetFeet()[Leg];
				const FVector Claw = Component.GetBoneLocation(FName(*Rig.Bones[RigLeg.Bones[RigLeg.NumParts]].Name));
				Error = FMath::Max(Error, FVector::Dist(Claw, Solver.GetDrawnJoint(Leg, RigLeg.NumParts)));
				if (Foot.State == EPDFootState::Planted && Foot.PlantedSeconds > FrameSeconds * 1.5)
				{
					++NumChecked;
					Slide = FMath::Max(Slide, FVector::Dist(Claw, LastClaws[Leg]));
					FromGround = FMath::Max(FromGround, FMath::Abs(Claw.Z));
				}
				LastClaws[Leg] = Claw;
			}
		}
	};

	/** Walks a creature four seconds over the floor. bMovesLate: it is moved after its pose, as hulls and co-op guests are. */
	FBoneCheck WalkOverFloor(USkeletalMesh* Mesh, const bool bMovesLate)
	{
		constexpr int32 NumFrames = 240;
		constexpr double Speed = 300.0;
		const FFloorWorld Floor;
		USkeletalMeshComponent* const Component = Floor.AddCreature(Mesh, UPDSquadLegsAnimInstance::StaticClass());
		FBoneCheck Check;
		double Way = 0.0;
		for (int32 Frame = 0; Frame < NumFrames; ++Frame)
		{
			Floor.Advance();
			Way += FMath::Clamp((Frame - 40) / 30.0, 0.0, 1.0) * Speed * FrameSeconds;
			if (bMovesLate)
			{
				MakePose(*Component);
			}
			Component->SetWorldLocation(FVector(Way, 0.0, 0.0));
			if (not bMovesLate)
			{
				MakePose(*Component);
			}
			Check.Look(*Component);
		}
		return Check;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsMeshWalkTest, "RTS.PurpleDeath.Legs.MeshesWalk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsMeshWalkTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsMeshTestPrivate;
	const TArray<USkeletalMesh*> Meshes = LoadMeshes();
	AddInfo(FString::Printf(TEXT("%d meshes with a body bone in %s"), Meshes.Num(), MeshFolder));
	for (const USkeletalMesh* const Mesh : Meshes)
	{
		FPDLegRig Rig;
		FString Problem;
		Rig.Read(FPDLegsAnimProxy::ReadBones(*Mesh), Problem);
		TestTrue(Mesh->GetName() + TEXT(": the skeleton suits the legs. ") + Problem, Problem.IsEmpty());
		AddInfo(FString::Printf(TEXT("%s: %d legs, longest %.0f cm, %d hairs, %d tail bones, %d jaws, head %d"),
			*Mesh->GetName(), Rig.Legs.Num(), Rig.Size, Rig.Fringe.Num(), Rig.Tail.Num(), Rig.Jaws.Num(), Rig.Head));
		for (const FPDLeg& Leg : Rig.Legs)
		{
			AddInfo(FString::Printf(TEXT("  leg %d: length %.0f, rest reach %.0f, shortest %.0f, claw at %s"), Leg.Number,
				Leg.Length, FVector::Dist(Leg.GetHip(), Leg.GetRestTip()), Leg.MinReach, *Leg.GetRestTip().ToCompactString()));
		}
		for (const FPDTestCourse& Course : FPDTestCourse::MakeAll(GetMover(Rig)))
		{
			const FString Record = FPaths::Combine(FPaths::ProjectSavedDir(), RecordFolder,
				Mesh->GetName() + TEXT("_") + Course.Name + TEXT(".csv"));
			FPDTestResult Result = WalkTestCourse(Rig, Course, FrameSeconds, 1, Record);
			Result.Merge(WalkTestCourse(Rig, Course, FrameSeconds / 4.0, 2));
			Result.Merge(WalkTestCourse(Rig, Course, FrameSeconds * 3.0, 3));
			if (Rig.Legs.Num() > 0)
			{
				CheckTestWalk(*this, Mesh->GetName() + TEXT(" ") + Course.Name, Result, Rig);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsMeshDeathTest, "RTS.PurpleDeath.Legs.DeathsOfTheMeshes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsMeshDeathTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsMeshTestPrivate;
	for (const USkeletalMesh* const Mesh : LoadMeshes())
	{
		if (Mesh->GetName().Contains(PartOfTank))
		{
			// The tank it grows on is what is hit and what dies.
			continue;
		}
		FPDLegRig Rig;
		FString Problem;
		Rig.Read(FPDLegsAnimProxy::ReadBones(*Mesh), Problem);
		const TArray<FPDHullBall> Shapes = FPDLegsAnimProxy::ReadHull(*Mesh, Rig.Bones);
		Rig.SetHull(Shapes);
		AddInfo(FString::Printf(TEXT("%s: %d shapes in its physics asset, %d of them are its body"),
			*Mesh->GetName(), Shapes.Num(), Rig.Hull.Num()));
		TestTrue(Mesh->GetName() + TEXT(": its physics asset tells how big its body is"), Shapes.Num() > 0);
		// Without a head on top it is too squat to lie on its side in every case.
		if (Rig.Legs.IsEmpty() || Rig.Head == INDEX_NONE)
		{
			continue;
		}
		for (uint32 Seed = 1; Seed <= 10; ++Seed)
		{
			FPDTestDeath Death;
			Death.Seed = Seed;
			Death.Speed = Seed % 2 == 0 ? 120.0 : 0.0;
			Death.bIsSquad = Rig.Size < LongestSquadLeg;
			const FPDTestDeathResult Result = WatchTestDeath(Rig, Death);
			CheckTestDeath(*this, FString::Printf(TEXT("%s, seed %d"), *Mesh->GetName(), Seed), Death, Result);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsBonesTest, "RTS.PurpleDeath.Legs.BonesInTheEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsBonesTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsMeshTestPrivate;
	for (USkeletalMesh* const Mesh : LoadMeshes())
	{
		FPDLegRig Rig;
		FString Problem;
		Rig.Read(FPDLegsAnimProxy::ReadBones(*Mesh), Problem);
		for (const bool bMovesLate : {false, true})
		{
			const FBoneCheck Check = WalkOverFloor(Mesh, bMovesLate);
			const FString What = Mesh->GetName() + (bMovesLate ? TEXT(", moved after its pose") : TEXT(""));
			AddInfo(FString::Printf(TEXT("%s: %d claws checked, %.3f cm from the solver, %.3f cm slide, %.3f cm from the floor"),
				*What, Check.NumChecked, Check.Error, Check.Slide, Check.FromGround));
			TestTrue(What + TEXT(": claws stood on the floor"), Rig.Legs.IsEmpty() || Check.NumChecked > 300);
			TestTrue(What + TEXT(": the bones are where the solver wants them"), Check.Error < (bMovesLate ? 0.5 : 0.1));
			TestTrue(What + TEXT(": the claw bones do not slide"), Check.Slide < 1.0);
			TestTrue(What + TEXT(": the claws stand on the floor"), Check.FromGround < 1.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsUnitCallsTest, "RTS.PurpleDeath.Legs.ShotAndDeathInTheEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsUnitCallsTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsMeshTestPrivate;
	// Of the length of a leg: a lunge is quick, but it is no jump.
	constexpr double FastestBodyFrame = 0.15;
	for (USkeletalMesh* const Mesh : LoadMeshes())
	{
		const FFloorWorld Floor;
		USkeletalMeshComponent* const Component = Floor.AddCreature(Mesh, UPDSquadLegsAnimInstance::StaticClass());
		UPDSquadLegsAnimInstance* const Legs = Cast<UPDSquadLegsAnimInstance>(Component->GetAnimInstance());
		const FPDLegsSolver& Solver = FSquadAccess::Get(*Component);
		if (not TestNotNull(TEXT("anim instance"), Legs) || Solver.GetRig().Legs.IsEmpty())
		{
			continue;
		}
		TestFalse(Mesh->GetName() + TEXT(": every frame has its own pose"), Component->bEnableUpdateRateOptimizations);
		FVector LastBody = FVector::ZeroVector;
		double FastestBody = 0.0;
		const auto Run = [&](const int32 NumFrames, TFunctionRef<void(const FVector&)> OnFrame)
		{
			for (int32 Frame = 0; Frame < NumFrames; ++Frame)
			{
				Floor.Advance();
				MakePose(*Component);
				const FVector Body = Component->GetBoneLocation(TEXT("body"));
				FastestBody = LastBody.IsZero() ? 0.0 : FMath::Max(FastestBody, FVector::Dist(Body, LastBody));
				LastBody = Body;
				OnFrame(Body);
			}
		};
		Run(60, [](const FVector&) {});
		const FVector Standing = LastBody;

		Legs->PlaySingleFireAnim();
		TestTrue(Mesh->GetName() + TEXT(": a shot of the unit makes it lunge"), Solver.GetIsLunging());
		double Forward = 0.0;
		Run(90, [&](const FVector& Body) { Forward = FMath::Max(Forward, Body.X - Standing.X); });
		TestTrue(FString::Printf(TEXT("%s: the body goes forward in the lunge (%.0f cm)"), *Mesh->GetName(), Forward), Forward > 15.0);
		TestFalse(Mesh->GetName() + TEXT(": the lunge ends"), Solver.GetIsLunging());

		bool bHasEnded = false;
		float Expected = 0.f;
		const bool bPlays = Legs->PlayDeathMontage(
			false, FOnSquadUnitDeathMontageFinished::CreateLambda([&bHasEnded]() { bHasEnded = true; }), Expected);
		TestTrue(Mesh->GetName() + TEXT(": the unit's own death makes it topple"), bPlays && Solver.GetIsDead());
		Run(FMath::CeilToInt32(0.6 * Expected / FrameSeconds), [](const FVector&) {});
		const FVector Up = Component->GetBoneQuaternion(TEXT("body")).GetUpVector();
		// As in DeathsOfTheMeshes: without a head on top it is too squat to lie on its side in every case.
		TestTrue(FString::Printf(TEXT("%s: the body bone lies on its side (up %.2f)"), *Mesh->GetName(), Up.Z),
			Up.Z < 0.5 || Solver.GetRig().Head == INDEX_NONE);
		Run(FMath::CeilToInt32(0.4 * Expected / FrameSeconds) + 30, [](const FVector&) {});
		AddInfo(FString::Printf(TEXT("%s: forward %.0f cm, death %.2f s, body from %.0f to %.0f cm, fastest %.1f cm in a frame, unit told: %d"),
			*Mesh->GetName(), Forward, Expected, Standing.Z, LastBody.Z, FastestBody, bHasEnded ? 1 : 0));
		TestTrue(Mesh->GetName() + TEXT(": the body lies lower than it stood"), LastBody.Z < Standing.Z * 0.6);
		TestTrue(Mesh->GetName() + TEXT(": the body never jumps"), FastestBody < FastestBodyFrame * Solver.GetRig().Size);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsEngineCostTest, "RTS.PurpleDeath.Legs.CostInTheEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsEngineCostTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsMeshTestPrivate;
	constexpr int32 NumCreatures = 60;
	constexpr int32 NumFrames = 300;
	// The plain instance shows what any skeletal mesh costs. Taking turns every frame, all three meet the same machine.
	const TArray<UClass*> AnimClasses = {
		UAnimInstance::StaticClass(), UPDSquadLegsAnimInstance::StaticClass(), UPDVehicleLegsAnimInstance::StaticClass()};
	for (USkeletalMesh* const Mesh : LoadMeshes())
	{
		const FFloorWorld Floor;
		TArray<TArray<USkeletalMeshComponent*>> Herds;
		TArray<TArray<double>> Ticks;
		TArray<TArray<double>> Poses;
		Ticks.SetNum(AnimClasses.Num());
		Poses.SetNum(AnimClasses.Num());
		for (UClass* const AnimClass : AnimClasses)
		{
			TArray<USkeletalMeshComponent*>& Herd = Herds.AddDefaulted_GetRef();
			for (int32 Index = 0; Index < NumCreatures; ++Index)
			{
				Herd.Add(Floor.AddCreature(Mesh, AnimClass));
			}
		}
		for (int32 Frame = 0; Frame < NumFrames; ++Frame)
		{
			Floor.Advance();
			for (int32 Herd = 0; Herd < Herds.Num(); ++Herd)
			{
				uint64 Tick = 0;
				uint64 Pose = 0;
				for (int32 Index = 0; Index < NumCreatures; ++Index)
				{
					USkeletalMeshComponent* const Component = Herds[Herd][Index];
					Component->SetWorldLocation(FVector(Frame * 6.0, (Index - 30) * 300.0, 0.0));
					const uint64 Start = FPlatformTime::Cycles64();
					Component->TickAnimation(FrameSeconds, false);
					const uint64 Ticked = FPlatformTime::Cycles64();
					Component->RefreshBoneTransforms();
					Tick += Ticked - Start;
					Pose += FPlatformTime::Cycles64() - Ticked;
				}
				Ticks[Herd].Add(FPlatformTime::ToMilliseconds64(Tick));
				Poses[Herd].Add(FPlatformTime::ToMilliseconds64(Pose));
			}
		}
		for (int32 Herd = 0; Herd < Herds.Num(); ++Herd)
		{
			Ticks[Herd].Sort();
			Poses[Herd].Sort();
			AddInfo(FString::Printf(TEXT("%s, %d x %s, middle frame: tick %.3f ms, pose %.3f ms (slowest %.3f and %.3f)"),
				*Mesh->GetName(), NumCreatures, *AnimClasses[Herd]->GetName(), Ticks[Herd][NumFrames / 2], Poses[Herd][NumFrames / 2],
				Ticks[Herd].Last(), Poses[Herd].Last()));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsSwellTest, "RTS.PurpleDeath.Legs.Swells",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsSwellTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsMeshTestPrivate;
	constexpr float Swelling = 1.22f;
	const FName SwellBone(TEXT("swell"));
	int32 NumSwelling = 0;
	for (USkeletalMesh* const Mesh : LoadMeshes())
	{
		if (Mesh->GetRefSkeleton().FindBoneIndex(SwellBone) == INDEX_NONE)
		{
			continue;
		}
		++NumSwelling;
		const FFloorWorld Floor;
		USkeletalMeshComponent* const Component = Floor.AddCreature(Mesh, UPDVehicleLegsAnimInstance::StaticClass());
		Floor.Advance();
		MakePose(*Component);
		TestEqual(Mesh->GetName() + TEXT(": at rest"), Component->GetSocketTransform(SwellBone).GetScale3D().X, 1.0, 0.001);
		const FVector Place = Component->GetSocketLocation(SwellBone);
		Cast<UPDVehicleLegsAnimInstance>(Component->GetAnimInstance())->SetSwelling(Swelling);
		Floor.Advance();
		MakePose(*Component);
		const FVector Scale = Component->GetSocketTransform(SwellBone).GetScale3D();
		TestTrue(Mesh->GetName() + TEXT(": it swells to all sides"), Scale.Equals(FVector(Swelling), 0.001));
		TestTrue(Mesh->GetName() + TEXT(": in its place"), FVector::Dist(Place, Component->GetSocketLocation(SwellBone)) < 5.0);
	}
	TestTrue(TEXT("There is a mesh that swells"), NumSwelling > 0);
	return true;
}

#endif
