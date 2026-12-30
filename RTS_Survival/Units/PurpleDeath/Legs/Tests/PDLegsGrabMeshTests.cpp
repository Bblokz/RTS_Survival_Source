// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "PDLegsTestWorld.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDLegsGrabVehicle.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDThrowTubeAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"

namespace PDLegsGrabMeshTestPrivate
{
	using namespace PDLegsTestWorld;

	const TCHAR* const Latcher = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Latcher/SK_PD_Latcher.SK_PD_Latcher");
	const TCHAR* const Tube = TEXT("/Game/RTS_Survival/Units/PurpleDeath/MortarBloom/SK_PD_MortarBloom_Tube.SK_PD_MortarBloom_Tube");
	const TCHAR* const Vehicles = TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/");
	const TCHAR* const Tanks[] = {TEXT("Rus_Medium/T34/Rus_Vehicle_T3485"), TEXT("Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G"),
		TEXT("Ger_Heavy/Tiger/Ger_Vehicle_TigerH1"), TEXT("Ger_Heavy/Tiger/Ger_Vehicle_TigerE")};

	UClass* LoadTank(const FString& Tank)
	{
		return LoadObject<UClass>(nullptr, *(Vehicles + Tank + TEXT(".") + FPaths::GetBaseFilename(Tank) + TEXT("_C")));
	}

	struct FRide
	{
		int32 NumHooked = 0;
		// Now and then one claw lets go and grips anew. That is meant to be, but only one at a time and not for long.
		int32 FewestHooked = 0;
		int32 LooseFrames = 0;
		int32 MostLooseFrames = 0;
		double Slide = 0.0;
		double Error = 0.0;
		double FarthestHold = 0.0;
		double SlowestFrame = 0.0;
		TArray<FVector> Last;

		/** Looks at the drawn claw bones in the space of the tank. */
		void Look(const USkeletalMeshComponent& Mesh, const AActor& Tank)
		{
			const FPDLegsSolver& Solver = FSquadAccess::Get(Mesh);
			const FPDLegRig& Rig = Solver.GetRig();
			Last.SetNumZeroed(Rig.Legs.Num());
			NumHooked = 0;
			for (int32 Leg = 0; Leg < Rig.Legs.Num(); ++Leg)
			{
				const FVector Claw = Mesh.GetBoneLocation(FName(*Rig.Bones[Rig.Legs[Leg].Bones[Rig.Legs[Leg].NumParts]].Name));
				const FVector OnTank = Tank.GetActorTransform().InverseTransformPosition(Claw);
				Error = FMath::Max(Error, FVector::Dist(Claw, Solver.GetDrawnJoint(Leg, Rig.Legs[Leg].NumParts)));
				const bool bIsHooked = Solver.GetGrab().GetIsOnVehicle() && Solver.GetGrab().GetIsHooked(Leg);
				NumHooked += bIsHooked ? 1 : 0;
				if (bIsHooked)
				{
					Slide = Last[Leg].IsZero() ? Slide : FMath::Max(Slide, FVector::Dist(OnTank, Last[Leg]));
					FarthestHold = FMath::Max(FarthestHold, OnTank.Size2D());
				}
				Last[Leg] = bIsHooked ? OnTank : FVector::ZeroVector;
			}
			FewestHooked = FMath::Min(FewestHooked, NumHooked);
			LooseFrames = NumHooked < Rig.Legs.Num() ? LooseFrames + 1 : 0;
			MostLooseFrames = FMath::Max(MostLooseFrames, LooseFrames);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsGrabTanksTest, "RTS.PurpleDeath.Legs.GrabInTheEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsGrabTanksTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsGrabMeshTestPrivate;
	USkeletalMesh* const Mesh = LoadObject<USkeletalMesh>(nullptr, Latcher);
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (not TestNotNull(TEXT("the Latcher mesh"), Mesh))
	{
		return false;
	}
	for (const TCHAR* const Name : Tanks)
	{
		UClass* const TankClass = LoadTank(Name);
		FAssetCompilingManager::Get().FinishAllCompilation();
		if (not TestNotNull(FString(Name), TankClass))
		{
			continue;
		}
		const FFloorWorld Floor;
		AActor* const Tank = Floor.World->SpawnActor<AActor>(TankClass);
		USkeletalMeshComponent* const Component = Floor.AddCreature(Mesh, UPDVehicleLegsAnimInstance::StaticClass());
		AActor* const Unit = Component->GetOwner();
		Unit->SetActorLocationAndRotation(FVector(-700.0, 90.0, 0.0), FRotator::ZeroRotator);
		UPDVehicleLegsAnimInstance* const Legs = Cast<UPDVehicleLegsAnimInstance>(Component->GetAnimInstance());
		FRide Ride;
		const auto Run = [&](const double Seconds, const double Speed)
		{
			for (int32 Frame = 0; Frame < Seconds / FFloorWorld::FrameSeconds; ++Frame)
			{
				Floor.Advance();
				Tank->SetActorRotation(Tank->GetActorRotation() + FRotator(0.0, Speed * 0.08 * FFloorWorld::FrameSeconds, 0.0));
				Tank->AddActorWorldOffset(Tank->GetActorForwardVector() * (Speed * FFloorWorld::FrameSeconds));
				if (Legs->GetIsOnGrabTarget() && Unit->GetAttachParentActor() == nullptr && not FSquadAccess::Get(*Component).GetIsDead())
				{
					Unit->SetActorTransform(Legs->GetGrabPlace());
					Unit->AttachToActor(Tank, FAttachmentTransformRules::KeepWorldTransform);
				}
				const uint64 Start = FPlatformTime::Cycles64();
				MakePose(*Component);
				Ride.SlowestFrame = FMath::Max(Ride.SlowestFrame, FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start));
				Ride.Look(*Component, *Tank);
			}
		};
		Run(0.5, 0.0);
		FPDGrabVehicle Vehicle;
		TestTrue(FString(Name) + TEXT(": its hull is found"), Vehicle.Read(*Tank));
		TestTrue(FString(Name) + TEXT(": its turret and its gun are found"), Vehicle.GetTarget().bHasTurret && Vehicle.GetTarget().bHasGun);
		if (not TestTrue(FString(Name) + TEXT(": it can be grabbed"), Legs->StartGrab(Tank)))
		{
			continue;
		}
		Run(3.0, 0.0);
		TestEqual(FString(Name) + TEXT(": all six claws hold"), Ride.NumHooked, 6);
		Ride.FewestHooked = Ride.NumHooked;
		Ride.MostLooseFrames = 0;
		Run(4.0, 450.0);
		TestTrue(FString::Printf(TEXT("%s: when it drives at least five always hold (%d)"), Name, Ride.FewestHooked), Ride.FewestHooked >= 5);
		const double Loose = Ride.MostLooseFrames * FFloorWorld::FrameSeconds;
		TestTrue(FString::Printf(TEXT("%s: a loose claw soon holds again (%.2f s)"), Name, Loose), Loose < 0.8);
		TestTrue(FString(Name) + TEXT(": the unit rides along"),
			FVector::Dist2D(Unit->GetActorLocation(), Tank->GetActorLocation()) < 200.0 && Tank->GetActorLocation().Size2D() > 600.0);
		TestTrue(FString(Name) + TEXT(": the claw bones do not slide over the tank"), Ride.Slide < 0.5);
		TestTrue(FString(Name) + TEXT(": the bones are where the solver wants them"), Ride.Error < 0.5);
		TestTrue(FString(Name) + TEXT(": it holds fully"), Legs->GetGrabFraction() > 0.99f);
		AddInfo(FString::Printf(TEXT("%s: %d parts, claws up to %.0f cm from its middle, slide %.3f cm, error %.3f cm, slowest frame %.2f ms"),
			Name, Vehicle.GetTarget().Parts.Num(), Ride.FarthestHold, Ride.Slide, Ride.Error, Ride.SlowestFrame));

		Unit->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Legs->StopGrab(true);
		Run(8.0, 0.0);
		const FVector Body = Component->GetBoneLocation(TEXT("body"));
		TestTrue(FString::Printf(TEXT("%s: dead it lies on the ground (%.0f cm)"), Name, Body.Z), Body.Z < 150.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsGrabLostTest, "RTS.PurpleDeath.Legs.GrabTargetVanishes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsGrabLostTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsGrabMeshTestPrivate;
	USkeletalMesh* const Mesh = LoadObject<USkeletalMesh>(nullptr, Latcher);
	UClass* const TankClass = LoadTank(Tanks[0]);
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (not TestNotNull(TEXT("the Latcher mesh"), Mesh) || not TestNotNull(TEXT("the tank"), TankClass))
	{
		return false;
	}
	const FFloorWorld Floor;
	USkeletalMeshComponent* const Component = Floor.AddCreature(Mesh, UPDVehicleLegsAnimInstance::StaticClass());
	UPDVehicleLegsAnimInstance* const Legs = Cast<UPDVehicleLegsAnimInstance>(Component->GetAnimInstance());
	const auto Run = [&](const double Seconds)
	{
		for (int32 Frame = 0; Frame < Seconds / FFloorWorld::FrameSeconds; ++Frame)
		{
			Floor.Advance();
			MakePose(*Component);
		}
	};
	AActor* const Rock = Floor.World->SpawnActor<AActor>();
	TestFalse(TEXT("nothing to hold on to"), Legs->StartGrab(Rock));
	TestFalse(TEXT("no target"), Legs->StartGrab(nullptr));
	// Before it jumps, in the air, and while it holds.
	for (const double Vanishes : {0.2, 0.75, 3.0})
	{
		AActor* const Tank = Floor.World->SpawnActor<AActor>(TankClass, FVector(600.0, 0.0, 0.0), FRotator::ZeroRotator);
		Component->SetWorldLocation(FVector::ZeroVector);
		Run(0.5);
		TestTrue(TEXT("it grabs"), Legs->StartGrab(Tank));
		TestFalse(TEXT("only one at a time"), Legs->StartGrab(Tank));
		Run(Vanishes);
		Tank->Destroy();
		Run(4.0);
		TestFalse(TEXT("it has let go"), Legs->GetIsGrabbing());
		const double Height = Component->GetBoneLocation(TEXT("body")).Z;
		TestTrue(FString::Printf(TEXT("gone after %.2f s: it stands on the ground (body %.0f cm)"), Vanishes, Height),
			FMath::Abs(Height - Mesh->GetRefSkeleton().GetRefBonePose()[1].GetLocation().Z) < 60.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDLegsTubeTest, "RTS.PurpleDeath.Legs.TubeInTheEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDLegsTubeTest::RunTest(const FString& Parameters)
{
	using namespace PDLegsGrabMeshTestPrivate;
	USkeletalMesh* const Mesh = LoadObject<USkeletalMesh>(nullptr, Tube);
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (not TestNotNull(TEXT("the tube mesh"), Mesh))
	{
		return false;
	}
	const FFloorWorld Floor;
	USkeletalMeshComponent* const Component = Floor.AddCreature(Mesh, UPDThrowTubeAnimInstance::StaticClass());
	UPDThrowTubeAnimInstance* const Anim = Cast<UPDThrowTubeAnimInstance>(Component->GetAnimInstance());
	const auto GetBarrel = [&](const FName Bone)
	{
		return Component->GetBoneLocation(Bone);
	};
	MakePose(*Component);
	const FVector Along = (GetBarrel(TEXT("B_Barrel")) - GetBarrel(TEXT("B_Gun"))).GetSafeNormal();
	AddInfo(FString::Printf(TEXT("the tube points %.0f degrees up at rest"), FMath::RadiansToDegrees(FMath::Asin(Along.Z))));
	TestTrue(TEXT("at rest it points forward and up"), Along.X > 0.3 && Along.Z > 0.3);

	Anim->SetYaw(90.f);
	Anim->SetPitch(70.f);
	Floor.Advance();
	MakePose(*Component);
	const FVector Aimed = (GetBarrel(TEXT("B_Barrel")) - GetBarrel(TEXT("B_Gun"))).GetSafeNormal();
	const double Raised = FMath::RadiansToDegrees(FMath::Asin(Aimed.Z) - FMath::Asin(Along.Z));
	TestTrue(FString::Printf(TEXT("yaw turns it to the right (%s)"), *Aimed.ToCompactString()), Aimed.Y > 0.1 && FMath::Abs(Aimed.X) < 0.05);
	TestTrue(FString::Printf(TEXT("pitch raises it (%.1f degrees)"), Raised), FMath::Abs(Raised - 20.0) < 0.5);

	const double Rest = FVector::Dist(GetBarrel(TEXT("B_Barrel")), GetBarrel(TEXT("B_Gun")));
	double Shortest = Rest;
	Anim->PlayThrow(2.4f);
	for (int32 Frame = 0; Frame < 200; ++Frame)
	{
		Floor.Advance();
		MakePose(*Component);
		Shortest = FMath::Min(Shortest, FVector::Dist(GetBarrel(TEXT("B_Barrel")), GetBarrel(TEXT("B_Gun"))));
	}
	const double End = FVector::Dist(GetBarrel(TEXT("B_Barrel")), GetBarrel(TEXT("B_Gun")));
	AddInfo(FString::Printf(TEXT("mouth %.0f cm from the gun bone, drawn in to %.0f cm"), Rest, Shortest));
	TestTrue(TEXT("a throw draws the mouth in"), Shortest < Rest - 20.0);
	TestTrue(TEXT("and it comes back to its place"), FMath::Abs(End - Rest) < 0.5);
	return true;
}

#endif
