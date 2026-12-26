// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathUnitDamage.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarIcons/HealthBarIcons.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace PurpleDeathGrowthTests
{
	const FName NestArc(TEXT("Nest_Arc"));
	const FName ArteryArc(TEXT("Artery_Arc"));
	const FName Heart(TEXT("Heart"));
	const FVector NestLocation(5000.f, 0.f, 0.f);
	constexpr float ReferenceHit = 221.4f;
	constexpr float TickSeconds = 0.1f;

	/** A game world without a map: the growth lies on flat ground where no trace hits anything. */
	class FGrowthWorld
	{
	public:
		FGrowthWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			Growth = World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
			// The floor every trace finds.
			AActor* const Floor = World->SpawnActor<AActor>();
			UBoxComponent* const Slab = NewObject<UBoxComponent>(Floor);
			Floor->SetRootComponent(Slab);
			Slab->SetBoxExtent(FVector(60000.f, 60000.f, 100.f));
			Slab->SetWorldLocation(FVector(0.f, 0.f, -100.f));
			Slab->SetCollisionObjectType(ECC_WorldStatic);
			Slab->SetCollisionResponseToAllChannels(ECR_Block);
			Slab->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Slab->RegisterComponent();
			// Units only take damage once they began play.
			World->InitializeActorsForPlay(FURL());
			World->SetBegunPlay(true);
		}

		~FGrowthWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		void Run(const float Seconds) const
		{
			for (float Done = 0.f; Done < Seconds; Done += TickSeconds)
			{
				Growth->Tick(TickSeconds);
			}
		}

		bool Hit(const FName Id, const int32 Times) const
		{
			const FDamageEvent Shell = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
			for (int32 Shot = 0; Shot < Times; ++Shot)
			{
				const FPurpleDeathBody* const Body = Growth->FindBody(Id);
				if (Body == nullptr || not Body->Target.IsValid())
				{
					return false;
				}
				(void)Body->Target->TakeDamage(ReferenceHit, Shell, nullptr, nullptr);
			}
			return true;
		}

		UWorld* World = nullptr;
		UPurpleDeathGrowthSubsystem* Growth = nullptr;
	};

	int32 CountDifferent(const UPurpleDeathGrowthSubsystem& A, const UPurpleDeathGrowthSubsystem& B)
	{
		int32 Different = 0;
		constexpr float HalfSide = 12000.f;
		constexpr float Step = 200.f;
		for (float X = -HalfSide; X < HalfSide; X += Step)
		{
			for (float Y = -HalfSide; Y < HalfSide; Y += Step)
			{
				Different += A.IsCovered(FVector(X, Y, 0.f)) != B.IsCovered(FVector(X, Y, 0.f)) ? 1 : 0;
			}
		}
		return Different;
	}
}

constexpr EAutomationTestFlags PurpleDeathGrowthTestFlags =
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathRowTest, "RTS.PurpleDeath.Rows", PurpleDeathGrowthTestFlags)

bool FPurpleDeathRowTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathGrowthTests;
	// The cut off rows below end in the middle of a name.
	AddExpectedError(TEXT("String is too large"), EAutomationExpectedErrorFlags::Contains, 0);
	FPurpleDeathOp Artery;
	Artery.Type = EPurpleDeathOp::OpenArtery;
	Artery.Time = 12.5f;
	Artery.Id = ArteryArc;
	Artery.Location = FVector(100.f, 200.f, 5.f);
	Artery.Spine = {FVector::ZeroVector, FVector(5000.f, 0.f, 0.f), FVector(9000.f, 4000.f, 0.f)};
	TArray<uint8> Row;
	Artery.Encode(Row);
	FPurpleDeathOp Read;
	TestTrue(TEXT("reads its own row"), FPurpleDeathOp::Decode(Row, Read));
	TestTrue(TEXT("id"), Read.Id == ArteryArc);
	TestTrue(TEXT("spine"), Read.Spine == Artery.Spine && Read.Location == Artery.Location && Read.Time == Artery.Time);
	for (int32 Length = 0; Length < Row.Num(); ++Length)
	{
		TestFalse(TEXT("a cut off row is refused"), FPurpleDeathOp::Decode(MakeArrayView(Row.GetData(), Length), Read));
	}
	Row[0] = 200;
	TestFalse(TEXT("another version is refused"), FPurpleDeathOp::Decode(Row, Read));

	FPurpleDeathOp Holes;
	Holes.Type = EPurpleDeathOp::Cut;
	Holes.Cuts.Add({FVector2D(-16234.f, 1607.f), 350.f, 12.f});
	Holes.Encode(Row);
	AddInfo(FString::Printf(TEXT("one hole is a row of %d bytes"), Row.Num()));
	TestTrue(TEXT("hole row is small"), Row.Num() <= 16);
	TestTrue(TEXT("reads the hole"), FPurpleDeathOp::Decode(Row, Read) && Read.Cuts.Num() == 1);
	TestTrue(TEXT("hole within 10 cm"), FVector2D::Distance(Read.Cuts[0].Location, Holes.Cuts[0].Location) < 10.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathArmourTest, "RTS.PurpleDeath.Armour", PurpleDeathGrowthTestFlags)

bool FPurpleDeathArmourTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("hazmat is immune"), FPurpleDeathUnitDamage::GetRadiationMlt(ETargetTypeIcon::HazmatInfantryArmor), 0.f);
	TestEqual(TEXT("infantry takes all"), FPurpleDeathUnitDamage::GetRadiationMlt(ETargetTypeIcon::BasicInfantryArmor), 1.f);
	const float Light = FPurpleDeathUnitDamage::GetRadiationMlt(ETargetTypeIcon::LightArmor);
	const float Heavy = FPurpleDeathUnitDamage::GetRadiationMlt(ETargetTypeIcon::HeavilyArmored);
	TestTrue(TEXT("vehicles corrode slowly, heavy ones slowest"), Light < 0.5f && Heavy < Light && Heavy > 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathFightTest, "RTS.PurpleDeath.Fight", PurpleDeathGrowthTestFlags)

bool FPurpleDeathFightTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathGrowthTests;
	FGrowthWorld Map;
	UPurpleDeathGrowthSubsystem& Growth = *Map.Growth;
	TArray<FName> Killed;
	Growth.OnKilled.AddLambda([&Killed](const FName Id, int32) { Killed.Add(Id); });
	TestFalse(TEXT("costs nothing before the first call"), Growth.IsTickable());
	Growth.WarnNest(NestArc, NestLocation, 5.f);
	Map.Run(5.f);
	TestFalse(TEXT("a warning covers nothing"), Growth.IsCovered(NestLocation));
	TestTrue(TEXT("nest opens"), Growth.OpenNest(NestArc, NestLocation, 6000.f, 50.f));
	TestFalse(TEXT("only once"), Growth.OpenNest(NestArc, NestLocation, 6000.f, 50.f));
	TestTrue(TEXT("artery opens"), Growth.OpenArtery(ArteryArc, {NestLocation, FVector(-6000.f, 0.f, 0.f)}, FVector(0.f, 300.f, 0.f)));
	TestTrue(TEXT("heart opens"), Growth.OpenHeart(Heart, FVector(-6000.f, 0.f, 0.f), 3000.f, 500.f, 4000.f, 10.f));
	Map.Run(25.f);
	TestTrue(TEXT("covered"), Growth.IsCovered(NestLocation + FVector(900.f, 0.f, 0.f)));
	TestEqual(TEXT("two surges to the cap and no more"), Growth.GetSurgeCount(Heart), 2);
	TestEqual(TEXT("none is due"), Growth.GetSecondsToSurge(Heart), -1.f);
	TestTrue(TEXT("boils grew"), Growth.GetNumBoils() > 0);

	TestFalse(TEXT("closed heart has no target"), Growth.FindBody(Heart)->Target.IsValid());
	TestFalse(TEXT("not hit yet"), Growth.GetHasBeenHit(Heart));
	UPurpleDeathGrowthSubsystem::NoteExplosion(Map.World, FVector(-5300.f, 0.f, 200.f), 75.f);
	TestTrue(TEXT("a harmless hit is noted"), Growth.GetHasBeenHit(Heart));
	TestEqual(TEXT("and does nothing"), Growth.GetHealthShare(Heart), 1.f);

	const float NestHits = UPurpleDeathGrowthSettings::Get().Normal.NestHits;
	TestTrue(TEXT("nest can be shot"), Map.Hit(NestArc, int32(NestHits) - 1));
	TestTrue(TEXT("one hit left"), Growth.GetHealthShare(NestArc) > 0.f && Growth.GetHealthShare(NestArc) < 0.1f);
	(void)Map.Hit(NestArc, 1);
	TestEqual(TEXT("dead"), Growth.GetHealthShare(NestArc), -1.f);
	TestTrue(TEXT("nest first, then its artery"), Killed == TArray<FName>({NestArc, ArteryArc}));

	const int32 HeartHits = FMath::CeilToInt32(UPurpleDeathGrowthSettings::Get().Normal.HeartHits);
	Growth.SetHeartVulnerable(Heart, true);
	(void)Map.Hit(Heart, FMath::Max(1, HeartHits / 4));
	const float Hurt = Growth.GetHealthShare(Heart);
	Growth.SetHeartVulnerable(Heart, false);
	TestTrue(TEXT("a closing heart keeps its wounds"), FMath::IsNearlyEqual(Growth.GetHealthShare(Heart), Hurt, 0.01f) && Hurt < 0.95f);
	Growth.SetHeartVulnerable(Heart, true);
	TestTrue(TEXT("also when it opens again"), FMath::IsNearlyEqual(Growth.GetHealthShare(Heart), Hurt, 0.01f));
	(void)Map.Hit(Heart, HeartHits);
	TestTrue(TEXT("tank fire alone kills it"), Killed.Contains(Heart));
	Map.Run(20.f);
	TestEqual(TEXT("everything is gone after the film"), Growth.GetField().CountCovered(Growth.GetGrowthTime()), 0);
	TestEqual(TEXT("no boil is left"), Growth.GetNumBoils(), 0);
	Map.Run(45.f);
	TestFalse(TEXT("and nothing ticks any more"), Growth.IsTickable());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathFlameTest, "RTS.PurpleDeath.FlameDamage", PurpleDeathGrowthTestFlags)

bool FPurpleDeathFlameTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathGrowthTests;
	const FGrowthWorld Map;
	Map.Growth->OpenNest(NestArc, NestLocation, 6000.f, 50.f);
	const FPurpleDeathBody* const Body = Map.Growth->FindBody(NestArc);
	if (not TestTrue(TEXT("nest has a target"), Body != nullptr && Body->Target.IsValid()))
	{
		return false;
	}
	APurpleDeathTarget& Nest = *Body->Target;
	const UHealthComponent* const Health = Nest.FindComponentByClass<UHealthComponent>();
	constexpr float Damage = 10.f;
	const auto GetLoss = [&Nest, Health](const ERTSDamageType Type)
	{
		const float Before = Health->GetCurrentHealth();
		(void)Nest.TakeDamage(Damage, FRTSWeaponHelpers::MakeBasicDamageEvent(Type), nullptr, nullptr);
		return Before - Health->GetCurrentHealth();
	};
	constexpr ERTSDamageType Others[] = {ERTSDamageType::Kinetic, ERTSDamageType::Laser, ERTSDamageType::Radiation};
	constexpr float Tolerance = 0.01f;
	// Fire only heats a cold target, as on every unit; from here on each hit costs health.
	constexpr float Heat = 100.f;
	(void)Nest.TakeDamage(Heat, FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Fire), nullptr, nullptr);
	TestEqual(TEXT("fire counts once by default"), GetLoss(ERTSDamageType::Fire), Damage, Tolerance);
	for (const ERTSDamageType Type : Others)
	{
		TestEqual(TEXT("so does everything else"), GetLoss(Type), Damage, Tolerance);
	}
	Nest.SetFlameDamageMultiplier(2.f);
	TestEqual(TEXT("fire counts twice"), GetLoss(ERTSDamageType::Fire), 2.f * Damage, Tolerance);
	for (const ERTSDamageType Type : Others)
	{
		TestEqual(TEXT("everything else still counts once"), GetLoss(Type), Damage, Tolerance);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathGuestTest, "RTS.PurpleDeath.HostToGuest", PurpleDeathGrowthTestFlags)

bool FPurpleDeathGuestTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathGrowthTests;
	FGrowthWorld Host;
	FGrowthWorld Guest;
	FGrowthWorld Late;
	int32 NumRows = 0;
	int32 NumBytes = 0;
	bool bAllRead = true;
	bool bLateIsIn = false;
	Host.Growth->OnHostEvent.AddLambda([&](const TConstArrayView<uint8> Row)
	{
		++NumRows;
		NumBytes += Row.Num();
		bAllRead &= Guest.Growth->ApplyHostEvent(Row);
		if (bLateIsIn)
		{
			bAllRead &= Late.Growth->ApplyHostEvent(Row);
		}
	});
	(void)Host.Growth->OpenNest(NestArc, NestLocation, 6000.f, 80.f);
	(void)Host.Growth->OpenHeart(Heart, FVector(-5000.f, 0.f, 0.f), 3000.f, 500.f, 4000.f, 15.f);
	TArray<uint8> State;
	for (int32 Second = 0; Second < 60; ++Second)
	{
		Host.Run(1.f);
		Guest.Run(1.f);
		if (bLateIsIn)
		{
			Late.Run(1.f);
		}
		UPurpleDeathGrowthSubsystem::NoteExplosion(Host.World, NestLocation + FVector(1500.f, 60.f * Second, 0.f), 75.f);
		if (Second == 30)
		{
			Host.Growth->CaptureState(State);
			bLateIsIn = Late.Growth->ApplyState(State);
		}
		if (Second == 45)
		{
			Host.Growth->KillGrowth(NestArc);
		}
	}
	const int32 Covered = Host.Growth->GetField().CountCovered(Host.Growth->GetGrowthTime());
	const int32 GuestDiffers = CountDifferent(*Host.Growth, *Guest.Growth);
	const int32 LateDiffers = CountDifferent(*Host.Growth, *Late.Growth);
	AddInfo(FString::Printf(TEXT("%d rows, %d bytes in 60 s; state %d bytes; %d cells covered, guest differs in %d, late guest in %d"),
	                        NumRows, NumBytes, State.Num(), Covered, GuestDiffers, LateDiffers));
	TestTrue(TEXT("every row is read"), bAllRead);
	TestTrue(TEXT("the late guest gets the state"), bLateIsIn);
	TestTrue(TEXT("something is covered"), Covered > 200);
	TestTrue(TEXT("the guest sees the same"), GuestDiffers <= Covered / 100);
	TestTrue(TEXT("the late guest too"), LateDiffers <= Covered / 100);
	TestTrue(TEXT("few bytes"), NumBytes < 60 * 100);
	TestEqual(TEXT("the guest owns no targets"), Guest.Growth->GetNumBoils(), 0);
	State.SetNum(State.Num() / 2);
	TestFalse(TEXT("half a state is refused"), Late.Growth->ApplyState(State));
	TestTrue(TEXT("and leaves the picture alone"), Late.Growth->FindBody(Heart) != nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathOwnerTest, "RTS.PurpleDeath.OwnerSeat", PurpleDeathGrowthTestFlags)

bool FPurpleDeathOwnerTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathGrowthTests;
	FRTSPlayers::ResetForNewWorld();
	{
		FGrowthWorld Solo;
		(void)Solo.Growth->OpenNest(NestArc, NestLocation, 3000.f, 50.f);
		TestEqual(TEXT("own seat without a match"), Solo.Growth->GetGrowthOwner(), 4);
		TestTrue(TEXT("hostile to the player"), FRTSPlayers::AreHostile(4, 1));
		TestTrue(TEXT("hostile to the Soviets"), FRTSPlayers::AreHostile(4, 2));
	}
	FRTSPlayers::ResetForNewWorld();
	{
		// Seat 4 on the side of the player is no use to the growth: it plays on the enemy's seat then.
		FGrowthWorld Taken;
		// After the world is made: a new world starts with fresh seats.
		FRTSPlayers::MarkPlayerActive(4);
		FRTSPlayers::SetPlayerTeam(4, FRTSPlayers::GetPlayerTeam(1));
		(void)Taken.Growth->OpenNest(NestArc, NestLocation, 3000.f, 50.f);
		TestEqual(TEXT("falls back to the enemy's seat"), Taken.Growth->GetGrowthOwner(), FRTSPlayers::EnemySeat());
		const FPurpleDeathBody* const Nest = Taken.Growth->FindBody(NestArc);
		const bool bHasTarget = Nest != nullptr && Nest->Target.IsValid();
		TestTrue(TEXT("and has a target there"), bHasTarget);
		TestEqual(TEXT("owned by that seat"), bHasTarget ? FRTSPlayers::GetOwningPlayerOfActor(Nest->Target.Get()) : -1,
		          FRTSPlayers::EnemySeat());
	}
	FRTSPlayers::ResetForNewWorld();
	return true;
}

#endif
