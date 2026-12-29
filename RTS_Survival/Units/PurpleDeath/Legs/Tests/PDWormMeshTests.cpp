// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "PDLegsTestWorld.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimProxy.h"

namespace PDWormMeshTestPrivate
{
	using namespace PDLegsTestWorld;

	struct FKind
	{
		const TCHAR* Mesh;
		UClass* AnimClass;
	};

	TArray<FKind> GetKinds()
	{
		return {{TEXT("Burrower/SK_PD_Burrower.SK_PD_Burrower"), UPDWormAnimInstance::StaticClass()},
			{TEXT("Reclaimer/SK_PD_Reclaimer.SK_PD_Reclaimer"), UPDWormAnimInstance::StaticClass()},
			{TEXT("Lasher/SK_PD_Lasher.SK_PD_Lasher"), UPDWormSnakeAnimInstance::StaticClass()},
			{TEXT("RootRunner/SK_PD_RootRunner.SK_PD_RootRunner"), UPDWormScrewAnimInstance::StaticClass()}};
	}

	const TCHAR* const Folder = TEXT("/Game/RTS_Survival/Units/PurpleDeath/");
	const TCHAR* const Tank = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/")
		TEXT("Rus_Medium/T34/Rus_Vehicle_T3485.Rus_Vehicle_T3485_C");

	struct FWormAccess : UPDWormAnimInstance
	{
		static const FPDWormSolver& Get(const USkeletalMeshComponent& Component)
		{
			return static_cast<FWormAccess*>(Component.GetAnimInstance())->GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver();
		}
	};

	/** A worm in a world, and how well its drawn bones do. */
	struct FWorm
	{
		const FFloorWorld& Floor;
		USkeletalMeshComponent* Component;
		UPDWormAnimInstance* Anim;
		double Error = 0.0;
		double SlowestFrame = 0.0;
		// How far a joint or the mouth was out of the bounds, and the largest half size of these.
		double OutOfBounds = 0.0;
		FVector LargestBounds = FVector::ZeroVector;

		FWorm(const FFloorWorld& InFloor, USkeletalMesh* Mesh, UClass* AnimClass)
			: Floor(InFloor), Component(InFloor.AddCreature(Mesh, AnimClass)), Anim(Cast<UPDWormAnimInstance>(Component->GetAnimInstance()))
		{
		}

		void Run(const double Seconds, const double Speed)
		{
			for (int32 Frame = 0; Frame < Seconds / FFloorWorld::FrameSeconds; ++Frame)
			{
				Floor.Advance();
				Component->AddWorldOffset(FVector(Speed * FFloorWorld::FrameSeconds, 0.0, 0.0));
				const uint64 Start = FPlatformTime::Cycles64();
				MakePose(*Component);
				SlowestFrame = FMath::Max(SlowestFrame, FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start));
				Look();
			}
		}

		/** Compares the drawn bones with the ones that the solver wants, and the mouth with its socket. */
		void Look()
		{
			const FPDWormSolver& Solver = FWormAccess::Get(*Component);
			const FPDWormRig& Rig = Solver.GetRig();
			const FBox Bounds = Component->Bounds.GetBox();
			OutOfBounds = FMath::Max(OutOfBounds, FMath::Sqrt(Bounds.ComputeSquaredDistanceToPoint(Solver.GetMouth())));
			LargestBounds = LargestBounds.ComponentMax(Component->Bounds.BoxExtent);
			for (int32 Joint = 0; Joint < Solver.GetPose().Joints.Num(); ++Joint)
			{
				const int32 Bone = Joint < Rig.Spine.Num() ? Rig.Spine[Joint] : Rig.Head;
				const FTransform Drawn = Component->GetBoneTransform(FName(*Rig.Bones[Bone].Name));
				Error = FMath::Max(Error, FVector::Dist(Drawn.GetLocation(), Solver.GetPose().Joints[Joint]));
				OutOfBounds = FMath::Max(OutOfBounds, FMath::Sqrt(Bounds.ComputeSquaredDistanceToPoint(Drawn.GetLocation())));
				// A turned bone puts its skin somewhere else: a metre beside its joint it may not be off either.
				const FVector Aside = Solver.GetPose().Rotations[Joint].RotateVector(FVector(50.0, 0.0, 100.0));
				Error = FMath::Max(Error, FVector::Dist(Drawn.GetRotation().RotateVector(FVector(50.0, 0.0, 100.0)), Aside));
			}
		}

		/** @return How far the tips of the jaws are away from the axis of the head, taken a metre along them. */
		double GetGape() const
		{
			const FPDWormRig& Rig = FWormAccess::Get(*Component).GetRig();
			const FTransform Head = Component->GetBoneTransform(TEXT("head"));
			double Gape = 0.0;
			for (const FPDWormJaw& Jaw : Rig.Jaws)
			{
				const FTransform Place = Component->GetBoneTransform(FName(*Rig.Bones[Jaw.Bone].Name));
				const FVector Tip = Head.InverseTransformPosition(Place.TransformPosition(FVector(100.0, 0.0, 0.0)));
				Gape += FVector(0.0, Tip.Y, Tip.Z).Size() / Rig.Jaws.Num();
			}
			return Gape;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormMeshesTest, "RTS.PurpleDeath.Worm.MeshesInTheEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDWormMeshesTest::RunTest(const FString& Parameters)
{
	using namespace PDWormMeshTestPrivate;
	for (const FKind& Kind : GetKinds())
	{
		USkeletalMesh* const Mesh = LoadObject<USkeletalMesh>(nullptr, *(FString(Folder) + Kind.Mesh));
		FAssetCompilingManager::Get().FinishAllCompilation();
		if (not TestNotNull(FString(Kind.Mesh), Mesh))
		{
			continue;
		}
		const FString Name = Mesh->GetName();
		const FFloorWorld Floor;
		FWorm Worm(Floor, Mesh, Kind.AnimClass);
		const FVector Look(4000.0, 300.0, 0.0);
		const bool bIsScrew = Kind.AnimClass == UPDWormScrewAnimInstance::StaticClass();
		TestTrue(Name + TEXT(": it obeys from the start"), Worm.Anim->Surface(Look) != bIsScrew);
		Worm.Run(3.0, 200.0);
		TestTrue(Name + TEXT(": it crawls, because its unit has gone on"), Worm.Anim->GetIsCrawling());
		const double Closed = Worm.GetGape();
		TestTrue(Name + TEXT(": it comes up unless it only drills"), Worm.Anim->Surface(Look) != bIsScrew);
		if (not bIsScrew)
		{
			Worm.Run(3.0, 0.0);
			TestTrue(Name + TEXT(": it stands"), Worm.Anim->GetIsRaised());
			const FVector Target = Worm.Component->GetComponentLocation() + FVector(850.0, 150.0, 90.0);
			TestTrue(Name + TEXT(": it strikes"), Worm.Anim->Strike(Target, 1.6f));
			Worm.Run(1.6 * 0.3, 0.0);
			const double Open = Worm.GetGape();
			TestTrue(FString::Printf(TEXT("%s: its jaws open outwards (%.0f to %.0f cm)"), *Name, Closed, Open), Open > Closed + 20.0);
			Worm.Run(1.6 * (UPDWormAnimInstance::GetStrikeHitFraction() - 0.3) + 0.05, 0.0);
			const FVector Mouth = Worm.Component->GetSocketLocation(TEXT("Mouth"));
			AddInfo(FString::Printf(TEXT("%s: the mouth is %.0f cm from the target when it hits"), *Name, FVector::Dist(Mouth, Target)));
			TestTrue(Name + TEXT(": its mouth is at the target"), FVector::Dist(Mouth, Target) < 110.0);
			TestTrue(Name + TEXT(": there is a hole where it comes out"),
				Worm.Anim->GetHolePlaces().Num() > 0 || Kind.AnimClass != UPDWormAnimInstance::StaticClass());
		}
		Worm.Anim->StartDeath(false);
		Worm.Run(10.0, 0.0);
		TestTrue(Name + TEXT(": dead it lies still"), FWormAccess::Get(*Worm.Component).GetFall().GetIsLying());
		TestTrue(FString::Printf(TEXT("%s: the bones are where the solver wants them (%.3f cm)"), *Name, Worm.Error), Worm.Error < 0.5);
		TestTrue(FString::Printf(TEXT("%s: it stays inside of its bounds (%.0f cm out)"), *Name, Worm.OutOfBounds), Worm.OutOfBounds <= 0.0);
		AddInfo(FString::Printf(TEXT("%s: slowest frame %.2f ms, largest bounds %s"), *Name, Worm.SlowestFrame, *Worm.LargestBounds.ToString()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDWormTankTest, "RTS.PurpleDeath.Worm.CoilsInTheEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDWormTankTest::RunTest(const FString& Parameters)
{
	using namespace PDWormMeshTestPrivate;
	const FKind Kind = GetKinds()[2];
	USkeletalMesh* const Mesh = LoadObject<USkeletalMesh>(nullptr, *(FString(Folder) + Kind.Mesh));
	UClass* const TankClass = LoadObject<UClass>(nullptr, Tank);
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (not TestNotNull(TEXT("the Lasher mesh"), Mesh) || not TestNotNull(TEXT("the tank"), TankClass))
	{
		return false;
	}
	// It lets go when told, and when the tank is gone.
	for (const bool bVanishes : {false, true})
	{
		const FFloorWorld Floor;
		AActor* const Vehicle = Floor.World->SpawnActor<AActor>(TankClass, FVector(1600.0, 150.0, 0.0), FRotator::ZeroRotator);
		FWorm Worm(Floor, Mesh, Kind.AnimClass);
		Worm.Run(1.0, 0.0);
		TestFalse(TEXT("nothing to hold on to"), Worm.Anim->StartCoil(Worm.Component->GetOwner()));
		TestFalse(TEXT("no target"), Worm.Anim->StartCoil(nullptr));
		if (not TestTrue(TEXT("it climbs onto the tank"), Worm.Anim->StartCoil(Vehicle)))
		{
			return false;
		}
		TestFalse(TEXT("only one at a time"), Worm.Anim->StartCoil(Vehicle));
		Worm.Run(6.0, 0.0);
		TestTrue(TEXT("it is wound round the tank"), Worm.Anim->GetIsCoiled() && Worm.Anim->GetCoilFraction() >= 1.f);
		double Stab = 0.0;
		for (int32 Frame = 0; Frame < 240; ++Frame)
		{
			Vehicle->AddActorWorldOffset(FVector(2.0, 0.0, 0.0));
			Worm.Run(FFloorWorld::FrameSeconds, 0.0);
			Stab = FMath::Max<double>(Stab, Worm.Anim->GetStyletDepth());
		}
		TestTrue(TEXT("it stabs at the roof"), Stab > 0.95);
		const FVector Head = Worm.Component->GetBoneLocation(TEXT("head"));
		TestTrue(TEXT("it rides along"), FVector::Dist2D(Head, Vehicle->GetActorLocation()) < 600.0);
		if (bVanishes)
		{
			Vehicle->Destroy();
		}
		else
		{
			Worm.Anim->StopCoil();
		}
		Worm.Run(10.0, 0.0);
		TestTrue(TEXT("it crawls to its unit again"), Worm.Anim->GetIsCrawling());
		TestTrue(FString::Printf(TEXT("the bones are where the solver wants them (%.3f cm)"), Worm.Error), Worm.Error < 0.5);
		TestTrue(FString::Printf(TEXT("it stays inside of its bounds (%.0f cm out)"), Worm.OutOfBounds), Worm.OutOfBounds <= 0.0);
		AddInfo(FString::Printf(TEXT("slowest frame %.2f ms"), Worm.SlowestFrame));
	}
	return true;
}

#endif
