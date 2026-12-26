// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Units/Tanks/Net/RTSNetWreck.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckAirFallComponent.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckAirFallMath.h"

namespace WreckAirFallTestsPrivate
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr float EarthGravityZ = -980.f;
	constexpr float DropHeight = 2700.f;
	constexpr float PlaneSpeed = 1500.f;
	constexpr float SinkCm = 6.f;
	constexpr float ToleranceCm = 0.1f;
	const FVector TankExtent(320.f, 160.f, 90.f);

	FWreckAirFallState MakeDrop()
	{
		FWreckAirFallState State;
		State.Centre = FVector(0.f, 0.f, DropHeight);
		State.Velocity = FVector(PlaneSpeed, 0.f, 0.f);
		State.TumbleDegrees = FVector(0.f, 20.f, 5.f);
		return State;
	}

	/** @return Height above the ground plane of the lowest corner of the box. */
	double GetLowestCornerHeight(const FWreckAirFallState& State, const FWreckAirFallGround& Ground)
	{
		double Lowest = TNumericLimits<double>::Max();
		for (const float SignX : {-1.f, 1.f})
		{
			for (const float SignY : {-1.f, 1.f})
			{
				for (const float SignZ : {-1.f, 1.f})
				{
					const FVector Corner = State.Centre
						+ State.Rotation.RotateVector(TankExtent * FVector(SignX, SignY, SignZ));
					Lowest = FMath::Min(Lowest, FVector::DotProduct(Corner - Ground.Point, Ground.Normal));
				}
			}
		}
		return Lowest;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWreckAirFallLandsTest, "RTS.Wreck.AirFall.LandsAtAnyFrameRate",
                                 WreckAirFallTestsPrivate::TestFlags)

bool FWreckAirFallLandsTest::RunTest(const FString& Parameters)
{
	using namespace WreckAirFallTestsPrivate;
	const FWreckAirFallGround Ground;
	constexpr float MaxSeconds = 6.f;
	for (const float StepSeconds : {1.f / 240.f, 1.f / 60.f, 0.2f, 3.f})
	{
		FWreckAirFallState State = MakeDrop();
		while (not FWreckAirFallMath::GetIsTouchingGround(State, TankExtent, Ground) && State.ElapsedSeconds < MaxSeconds)
		{
			FWreckAirFallMath::StepFall(State, StepSeconds, EarthGravityZ);
		}
		TestTrue(FString::Printf(TEXT("lands in time, step %.4f"), StepSeconds), State.ElapsedSeconds < MaxSeconds);
		TestNearlyEqual(TEXT("keeps the speed of the aircraft"), State.Centre.X,
		                static_cast<double>(PlaneSpeed * State.ElapsedSeconds), 1.0);
		FWreckAirFallMath::PlaceOnGround(State, TankExtent, Ground, SinkCm);
		TestNearlyEqual(TEXT("lowest corner lies on the ground"), GetLowestCornerHeight(State, Ground),
		                static_cast<double>(-SinkCm), static_cast<double>(ToleranceCm));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWreckAirFallRestTest, "RTS.Wreck.AirFall.RestsUprightOnSlope",
                                 WreckAirFallTestsPrivate::TestFlags)

bool FWreckAirFallRestTest::RunTest(const FString& Parameters)
{
	using namespace WreckAirFallTestsPrivate;
	FWreckAirFallGround Slope;
	Slope.Point = FVector(100.f, -50.f, 400.f);
	Slope.Normal = FVector(0.2f, 0.1f, 1.f).GetSafeNormal();
	FWreckAirFallState State = MakeDrop();
	State.Rotation = FRotator(35.f, 70.f, -25.f).Quaternion();
	State.Rotation = FWreckAirFallMath::GetRestRotation(State.Rotation, Slope.Normal);
	const FVector Before = State.Centre;
	FWreckAirFallMath::PlaceOnGround(State, TankExtent, Slope, SinkCm);
	TestTrue(TEXT("stands along the ground"), State.Rotation.GetAxisZ().Equals(Slope.Normal, 0.001));
	TestNearlyEqual(TEXT("rests on the slope"), GetLowestCornerHeight(State, Slope), static_cast<double>(-SinkCm),
	                static_cast<double>(ToleranceCm));
	TestTrue(TEXT("does not slide sideways"), FMath::IsNearlyEqual(State.Centre.X, Before.X)
	         && FMath::IsNearlyEqual(State.Centre.Y, Before.Y));

	const FVector WallNormal(1.f, 0.f, 0.f);
	const FQuat BesideWall = FWreckAirFallMath::GetRestRotation(FQuat::Identity, WallNormal);
	TestTrue(TEXT("a wall is no floor"), BesideWall.GetAxisZ().Equals(FVector::UpVector, 0.001));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWreckAirFallNumbersTest, "RTS.Wreck.AirFall.TumbleAndSettle",
                                 WreckAirFallTestsPrivate::TestFlags)

bool FWreckAirFallNumbersTest::RunTest(const FString& Parameters)
{
	using namespace WreckAirFallTestsPrivate;
	const float FallSeconds = FWreckAirFallMath::GetFallSeconds(DropHeight, 0.f, EarthGravityZ);
	TestNearlyEqual(TEXT("fall time"), FallSeconds, FMath::Sqrt(2.f * DropHeight / -EarthGravityZ), 0.001f);
	TestEqual(TEXT("on the ground already"), FWreckAirFallMath::GetFallSeconds(0.f, 0.f, EarthGravityZ), 0.f);
	constexpr float MaxTilt = 50.f;
	TestTrue(TEXT("tilt stays below the limit"),
	         FWreckAirFallMath::LimitTumbleSpeed(90.f, FallSeconds, MaxTilt) * FallSeconds <= MaxTilt + ToleranceCm);
	TestEqual(TEXT("no tumble without a fall"), FWreckAirFallMath::LimitTumbleSpeed(90.f, 0.f, MaxTilt), 0.f);
	TestEqual(TEXT("settle starts at contact"), FWreckAirFallMath::GetSettleAlpha(0.f, 0.5f), 0.f);
	TestEqual(TEXT("settle always ends"), FWreckAirFallMath::GetSettleAlpha(9.f, 0.5f), 1.f);
	TestEqual(TEXT("settle without time"), FWreckAirFallMath::GetSettleAlpha(0.f, 0.f), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWreckAirFallWireTest, "RTS.Wreck.AirFall.WireBitKeepsVariant",
                                 WreckAirFallTestsPrivate::TestFlags)

bool FWreckAirFallWireTest::RunTest(const FString& Parameters)
{
	for (uint8 Variant = 0; Variant <= WreckNet::Engine; ++Variant)
	{
		const uint8 WithBit = static_cast<uint8>(Variant | WreckNet::FallsFromAir);
		TestEqual(TEXT("plain variant unchanged"), static_cast<int32>(WreckNet::GetDeathVariant(Variant)),
		          static_cast<int32>(Variant));
		TestEqual(TEXT("variant below the bit"), static_cast<int32>(WreckNet::GetDeathVariant(WithBit)),
		          static_cast<int32>(Variant));
	}
	return true;
}

namespace WreckAirFallTestsPrivate
{
	/** A flat floor, and the wreck of a tank high above it, in a world with real physics. */
	struct FDropWorld
	{
		UWorld* World = nullptr;
		UStaticMesh* Cube = nullptr;
		AActor* Wreck = nullptr;

		FDropWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			if (not World->HasBegunPlay())
			{
				// Without a game mode nobody else starts play, and nothing ticks before it.
				World->GetWorldSettings()->NotifyBeginPlay();
			}
			Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		}

		~FDropWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		/** @param Size Full size in cm; the engine's cube measures 100 cm. */
		UStaticMeshComponent* AddBox(AActor& Actor, const FVector& Centre, const FVector& Size, const bool bIsGround,
		                             const EComponentMobility::Type Mobility) const
		{
			constexpr double CubeSize = 100.;
			UStaticMeshComponent* const Box = NewObject<UStaticMeshComponent>(&Actor);
			Box->SetMobility(Mobility);
			Box->SetStaticMesh(Cube);
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Box->SetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE, bIsGround ? ECR_Block : ECR_Ignore);
			if (Actor.GetRootComponent())
			{
				Box->SetupAttachment(Actor.GetRootComponent());
			}
			else
			{
				Actor.SetRootComponent(Box);
			}
			Box->SetWorldTransform(FTransform(FQuat::Identity, Centre, Size / CubeSize));
			Box->RegisterComponent();
			return Box;
		}

		UWreckAirFallComponent* Drop(const FVector& Velocity)
		{
			Wreck = World->SpawnActor<ADestructableEnvActor>(FVector(0., 0., DropHeight), FRotator::ZeroRotator);
			if (not IsValid(Wreck))
			{
				return nullptr;
			}
			if (not Wreck->GetRootComponent())
			{
				USceneComponent* const Root = NewObject<USceneComponent>(Wreck);
				Wreck->SetRootComponent(Root);
				Root->RegisterComponent();
				Wreck->SetActorLocation(FVector(0., 0., DropHeight));
			}
			AddBox(*Wreck, FVector(0., 0., DropHeight), 2. * TankExtent, false, EComponentMobility::Movable);
			UWreckAirFallComponent* const AirFall = UWreckAirFallComponent::AddToWreck(Wreck);
			if (IsValid(AirFall))
			{
				AirFall->StartFall(Velocity);
			}
			return AirFall;
		}

		void Run(const float Seconds) const
		{
			constexpr float Step = 1.f / 60.f;
			for (float Passed = 0.f; Passed < Seconds; Passed += Step)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, Step);
			}
		}

		bool GetIsSimulating() const
		{
			const UBoxComponent* const Body = Wreck->FindComponentByClass<UBoxComponent>();
			return IsValid(Body) && Body->IsSimulatingPhysics();
		}

		double GetLowestZ() const
		{
			FWreckAirFallState State;
			State.Centre = Wreck->GetActorLocation();
			State.Rotation = Wreck->GetActorQuat();
			return GetLowestCornerHeight(State, FWreckAirFallGround());
		}
	};

	const FVector FloorSize(40000., 40000., 200.);
	constexpr float SecondsUntilStill = 9.f;
	// Loose contact of a simulated box, and the most a tank may press into the ground.
	constexpr double RestToleranceCm = 15.;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWreckAirFallPhysicsTest, "RTS.Wreck.AirFall.PhysicsDropsItOnTheGround",
                                 WreckAirFallTestsPrivate::TestFlags)

bool FWreckAirFallPhysicsTest::RunTest(const FString& Parameters)
{
	using namespace WreckAirFallTestsPrivate;
	FDropWorld Drop;
	AActor* const Floor = Drop.World->SpawnActor<AActor>();
	Drop.AddBox(*Floor, FVector(0., 0., -FloorSize.Z / 2.), FloorSize, true, EComponentMobility::Static);
	if (not TestNotNull(TEXT("fall"), Drop.Drop(FVector(PlaneSpeed, 0., 0.))))
	{
		return false;
	}
	Drop.Run(1.f);
	TestTrue(TEXT("the physics engine moves it"), Drop.GetIsSimulating());
	const double Fallen = DropHeight - Drop.Wreck->GetActorLocation().Z;
	TestTrue(FString::Printf(TEXT("falls with gravity: %.0f cm in the first second"), Fallen),
	         Fallen > 350. && Fallen < 600.);
	Drop.Run(SecondsUntilStill);
	const FVector Rest = Drop.Wreck->GetActorLocation();
	AddInfo(FString::Printf(TEXT("rests at %s, rotation %s, lowest corner %.1f"), *Rest.ToCompactString(),
	                        *Drop.Wreck->GetActorRotation().ToCompactString(), Drop.GetLowestZ()));
	TestFalse(TEXT("the physics body is gone"), Drop.GetIsSimulating());
	TestNearlyEqual(TEXT("lies on the ground"), Drop.GetLowestZ(), 0., RestToleranceCm);
	TestTrue(TEXT("flew on with the aircraft"), Rest.X > PlaneSpeed);
	Drop.Run(1.f);
	TestTrue(TEXT("lies still"), Drop.Wreck->GetActorLocation().Equals(Rest, 0.1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWreckAirFallRoofTest, "RTS.Wreck.AirFall.NeverStaysOnARoof",
                                 WreckAirFallTestsPrivate::TestFlags)

bool FWreckAirFallRoofTest::RunTest(const FString& Parameters)
{
	using namespace WreckAirFallTestsPrivate;
	FDropWorld Drop;
	AActor* const Floor = Drop.World->SpawnActor<AActor>();
	Drop.AddBox(*Floor, FVector(0., 0., -FloorSize.Z / 2.), FloorSize, true, EComponentMobility::Static);
	AActor* const House = Drop.World->SpawnActor<AActor>();
	const FVector HouseSize(4000., 4000., 1000.);
	Drop.AddBox(*House, FVector(0., 0., HouseSize.Z / 2.), HouseSize, false, EComponentMobility::Static);
	if (not TestNotNull(TEXT("fall"), Drop.Drop(FVector::ZeroVector)))
	{
		return false;
	}
	Drop.Run(2.f);
	TestTrue(FString::Printf(TEXT("hits the roof: %.0f"), Drop.GetLowestZ()), Drop.GetLowestZ() > HouseSize.Z - 100.);
	Drop.Run(SecondsUntilStill + 3.f);
	TestNearlyEqual(TEXT("ends on the ground"), Drop.GetLowestZ(), 0., RestToleranceCm);
	return true;
}

#endif
