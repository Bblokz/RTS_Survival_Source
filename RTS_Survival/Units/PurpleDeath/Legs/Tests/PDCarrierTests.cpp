// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "PDLegsTestWorld.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDCarrierAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDCarrierBody.h"

namespace PDCarrierTestPrivate
{
	using namespace PDLegsTestWorld;

	constexpr double ToDegrees = 57.29578;
	constexpr double Frame = 1.0 / 60.0;
	const TCHAR* const Carrier = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Carrier/SK_PD_Carrier.SK_PD_Carrier");
	const TCHAR* const Crawler = TEXT("/Game/RTS_Survival/Units/PurpleDeath/Crawler/SK_PD_Crawler.SK_PD_Crawler");

	USkeletalMesh* Load(const TCHAR* const Path)
	{
		USkeletalMesh* const Mesh = LoadObject<USkeletalMesh>(nullptr, Path);
		FAssetCompilingManager::Get().FinishAllCompilation();
		return Mesh;
	}

	/** Flies one Carrier and keeps its worst numbers. */
	struct FFlight
	{
		FPDCarrierBody Body;
		FTransform Unit = FTransform::Identity;
		FVector Velocity = FVector::ZeroVector;
		double Stretch = 0.0;
		double Swing = 0.0;
		double Jump = 0.0;
		TArray<FVector> Last;

		explicit FFlight(const USkeletalMesh& Mesh)
		{
			FString Problem;
			Body.Init(FPDLegsAnimProxy::ReadBones(Mesh), 3, Problem);
		}

		void Run(const double Seconds, const FVector& Goal, const double YawPerSecond = 0.0)
		{
			for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Frame); ++Index)
			{
				constexpr double Acceleration = 500.0;
				Velocity += (Goal - Velocity).GetClampedToMaxSize(Acceleration * Frame);
				Unit.AddToTranslation(Velocity * Frame);
				Unit.SetRotation(FQuat(FVector::UpVector, YawPerSecond * Frame) * Unit.GetRotation());
				Body.Update(Unit, Velocity, Frame);
				Look();
			}
		}

		void Look()
		{
			const TArray<FTransform>& Pose = Body.GetPose();
			const TArray<FPDRigBone>& Bones = Body.GetBones();
			TArray<FVector> Places;
			for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
			{
				Places.Add(Pose[Bone].GetLocation());
				Jump = Last.IsEmpty() ? Jump : FMath::Max(Jump, FVector::Dist(Places[Bone], Last[Bone]));
			}
			Last = Places;
			for (const FPDCarrierArm& Arm : Body.GetArms())
			{
				for (int32 Part = 1; Part < FPDCarrierArm::NumParts; ++Part)
				{
					const int32 From = Arm.Parts[Part - 1];
					const int32 To = Arm.Parts[Part];
					const double Rest = FVector::Dist(Bones[From].RestPose.GetLocation(), Bones[To].RestPose.GetLocation());
					Stretch = FMath::Max(Stretch, FMath::Abs(FVector::Dist(Places[From], Places[To]) - Rest));
				}
				Swing = FMath::Max(Swing, GetTurn(Arm.Parts[3]));
			}
		}

		double GetTurn(const int32 Bone) const
		{
			return Body.GetPose()[Bone].GetRotation().AngularDistance(Body.GetBones()[Bone].RestPose.GetRotation()) * ToDegrees;
		}

		int32 FindBone(const TCHAR* const Name) const
		{
			return Body.GetBones().IndexOfByPredicate([Name](const FPDRigBone& Bone) { return Bone.Name == Name; });
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDCarrierFliesTest, "RTS.PurpleDeath.Carrier.Flies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDCarrierFliesTest::RunTest(const FString& Parameters)
{
	using namespace PDCarrierTestPrivate;
	const USkeletalMesh* const Mesh = Load(Carrier);
	if (not TestNotNull(TEXT("mesh"), Mesh))
	{
		return false;
	}
	FFlight Flight(*Mesh);
	if (not TestTrue(TEXT("its skeleton suits"), Flight.Body.GetIsReady()))
	{
		return false;
	}
	Flight.Body.SetNumCarried(4);
	Flight.Run(2.0, FVector::ZeroVector);
	const int32 Shut = Flight.FindBone(TEXT("claw_04_1"));
	const int32 Claw = Flight.FindBone(TEXT("claw_05"));
	const int32 Open = Flight.FindBone(TEXT("claw_05_1"));
	const auto GetGape = [&Flight](const int32 Hook, const int32 Hand)
	{
		return Flight.Body.GetPose()[Hook].GetRotation().AngularDistance(Flight.Body.GetPose()[Hand].GetRotation()) * ToDegrees;
	};
	TestTrue(TEXT("a claw with a Crawler is shut"), GetGape(Shut, Flight.FindBone(TEXT("claw_04"))) < 1.0);
	TestTrue(TEXT("a claw without one is open"), FMath::IsNearlyEqual(GetGape(Open, Claw), 32.0, 1.0));

	const int32 Loaded = Flight.FindBone(TEXT("claw_01"));
	const int32 Elbow = Flight.FindBone(TEXT("arm_01_c"));
	const auto GetTrail = [&Flight, Loaded, Elbow]
	{
		const FVector Rest = Flight.Body.GetBones()[Loaded].RestPose.GetLocation() - Flight.Body.GetBones()[Elbow].RestPose.GetLocation();
		return (Flight.Body.GetPose()[Loaded].GetLocation() - Flight.Body.GetPose()[Elbow].GetLocation() - Rest).X;
	};
	Flight.Run(1.0, FVector(700.0, 0.0, 0.0));
	TestTrue(FString::Printf(TEXT("its arms stay behind when it sets off (%.1f cm)"), GetTrail()), GetTrail() < -5.0);
	Flight.Run(4.0, FVector(700.0, 0.0, 0.0), 0.6);
	Flight.Run(1.0, FVector::ZeroVector);
	Flight.Run(6.0, FVector::ZeroVector);
	TestTrue(FString::Printf(TEXT("the arms swing no further than the Crawlers have room (%.1f)"), Flight.Swing), Flight.Swing < 10.5 && Flight.Swing > 5.0);
	TestTrue(FString::Printf(TEXT("no arm gets longer (%.3f)"), Flight.Stretch), Flight.Stretch < 0.01);
	TestTrue(FString::Printf(TEXT("nothing jumps (%.1f cm in a frame)"), Flight.Jump), Flight.Jump < 12.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDCarrierDiesTest, "RTS.PurpleDeath.Carrier.Dies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDCarrierDiesTest::RunTest(const FString& Parameters)
{
	using namespace PDCarrierTestPrivate;
	const USkeletalMesh* const Mesh = Load(Carrier);
	if (not TestNotNull(TEXT("mesh"), Mesh))
	{
		return false;
	}
	for (const FVector& Push : {FVector::ZeroVector, FVector(-1.0, 0.0, 0.0), FVector(0.0, 1.0, 0.0), FVector(0.5, -1.0, 0.0)})
	{
		FFlight Flight(*Mesh);
		Flight.Run(2.0, FVector(400.0, 0.0, 0.0));
		Flight.Body.StartDeath(Push);
		Flight.Run(FPDCarrierBody::DeathSeconds + 0.5, FVector::ZeroVector);
		const FString Case = Push.ToCompactString();
		const double Bag = Flight.Body.GetBagPlace().Z;
		TestTrue(FString::Printf(TEXT("%s: the bag lies on the ground (%.0f cm)"), *Case, Bag), Bag > 100.0 && Bag < 170.0);
		double Lowest = 1.0e9;
		double Highest = 0.0;
		for (const FPDCarrierArm& Arm : Flight.Body.GetArms())
		{
			for (const int32 Bone : Arm.Parts)
			{
				Lowest = FMath::Min(Lowest, Flight.Body.GetPose()[Bone].GetLocation().Z);
				Highest = FMath::Max(Highest, Flight.Body.GetPose()[Bone].GetLocation().Z);
			}
		}
		TestTrue(FString::Printf(TEXT("%s: no arm is under the ground (%.0f cm)"), *Case, Lowest), Lowest > 0.0);
		TestTrue(FString::Printf(TEXT("%s: no arm stands up (%.0f cm)"), *Case, Highest), Highest < 200.0);
		TestTrue(FString::Printf(TEXT("%s: no arm gets longer (%.3f)"), *Case, Flight.Stretch), Flight.Stretch < 0.01);
		TestTrue(FString::Printf(TEXT("%s: nothing jumps (%.1f cm in a frame)"), *Case, Flight.Jump), Flight.Jump < 45.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDCarrierMeshTest, "RTS.PurpleDeath.Carrier.InTheEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPDCarrierMeshTest::RunTest(const FString& Parameters)
{
	using namespace PDCarrierTestPrivate;
	USkeletalMesh* const Mesh = Load(Carrier);
	USkeletalMesh* const Load1 = Load(Crawler);
	if (not TestNotNull(TEXT("mesh"), Mesh) || not TestNotNull(TEXT("load"), Load1))
	{
		return false;
	}
	const FFloorWorld Floor;
	USkeletalMeshComponent* const Component = Floor.AddCreature(Mesh, UPDCarrierAnimInstance::StaticClass());
	Component->SetWorldLocation(FVector(0.0, 0.0, 900.0));
	UPDCarrierAnimInstance* const Anim = Cast<UPDCarrierAnimInstance>(Component->GetAnimInstance());
	USkeletalMeshComponent* const Hung = Floor.AddCreature(Load1, UPDSquadLegsAnimInstance::StaticClass());
	if (not TestNotNull(TEXT("anim instance"), Anim))
	{
		return false;
	}
	Anim->SetNumCarried(1);
	const auto Run = [&Floor, Component, Hung](const double Seconds)
	{
		for (int32 Index = 0; Index < Seconds / FFloorWorld::FrameSeconds; ++Index)
		{
			Floor.Advance();
			MakePose(*Component);
			MakePose(*Hung);
		}
	};
	const auto GetTip = [Hung]
	{
		return Hung->GetComponentTransform().InverseTransformPosition(Hung->GetBoneLocation(TEXT("leg_01_tip")));
	};
	Run(1.0);
	const FVector Stands = GetTip();
	TestTrue(TEXT("on the ground its claws are down"), FMath::Abs(Stands.Z) < 15.0);
	Hung->GetOwner()->AttachToComponent(Component, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Cargo_01"));
	Run(1.0);
	const FVector Hangs = GetTip();
	TestTrue(FString::Printf(TEXT("its legs fold inward while it hangs (%.0f -> %.0f cm)"), Stands.Size2D(), Hangs.Size2D()),
		Hangs.Size2D() < Stands.Size2D() - 25.0);
	Hung->GetOwner()->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Hung->GetOwner()->SetActorLocation(FVector(3000.0, 0.0, 0.0));
	Run(1.0);
	const FVector Again = GetTip();
	TestTrue(FString::Printf(TEXT("it stands again (%.0f cm high, %.0f out)"), Again.Z, Again.Size2D()),
		FMath::Abs(Again.Z) < 15.0 && Again.Size2D() > Stands.Size2D() - 25.0);
	Anim->StartDeath(FVector::ZeroVector);
	Run(3.0);
	TestTrue(TEXT("it is dead"), Anim->GetIsDead());
	const double Hub = Component->GetComponentTransform().InverseTransformPosition(Component->GetBoneLocation(TEXT("body"))).Z;
	TestTrue(FString::Printf(TEXT("the drawn hub lies on the ground (%.0f cm)"), Hub), Hub < 110.0);
	return true;
}

#endif
