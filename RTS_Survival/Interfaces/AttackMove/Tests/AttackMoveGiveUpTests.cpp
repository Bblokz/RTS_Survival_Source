// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Engine/StaticMeshActor.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Interfaces/AttackMove/AttackMoveGiveUp.h"
#include "RTS_Survival/Interfaces/AttackMove/AttackMoveSight.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"

namespace AttackMoveGiveUpTestsPrivate
{
	// The scan of an attack move.
	constexpr float LookSeconds = 0.8f;
	constexpr float LongSeconds = 120.f;

	/** @return Seconds until the unit leaves, or LongSeconds when it stays. */
	float FightUntilLeft(FAttackMoveGiveUp& Rule, const TFunctionRef<FAttackMoveLook(float)> Look)
	{
		for (float Seconds = 0.f; Seconds < LongSeconds; Seconds += LookSeconds)
		{
			if (Rule.GetMustLeave(Look(Seconds), LookSeconds))
			{
				return Seconds;
			}
		}
		return LongSeconds;
	}

	FAttackMoveLook MakeLook(const float Health, const bool bIsBlocked = false, const bool bIsInReach = true)
	{
		FAttackMoveLook Look;
		Look.TargetHealth = Health;
		Look.bIsLineBlocked = bIsBlocked;
		Look.bIsInReach = bIsInReach;
		return Look;
	}

	/** An empty world for lines of fire: a shooter, a target 20 m away and one box between them. */
	class FCoverWorld
	{
	public:
		FCoverWorld()
		{
			M_World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(M_World);
		}

		~FCoverWorld()
		{
			GEngine->DestroyWorldContext(M_World);
			M_World->DestroyWorld(false);
		}

		UWorld* GetWorld() const { return M_World; }

		/** Something of this height stands half a metre before the target. */
		bool GetIsClearOver(const double CoverHeightCm) const
		{
			return GetIsClear(FVector::ZeroVector, FVector(2000.0, 0.0, 0.0),
			                  FBox(FVector(1930.0, -300.0, 0.0), FVector(1970.0, 300.0, CoverHeightCm)));
		}

		/** The same thing stands half a metre before the shooter. */
		bool GetIsClearFromBehind(const double CoverHeightCm) const
		{
			return GetIsClear(FVector::ZeroVector, FVector(2000.0, 0.0, 0.0),
			                  FBox(FVector(30.0, -300.0, 0.0), FVector(70.0, 300.0, CoverHeightCm)));
		}

		void SetShooterPlayer(const int32 Player) { M_ShooterPlayer = Player; }
		/** From now on the cover stops the shots of this player's side only. */
		void SetCoverStopsOnly(const int32 Player) { M_StoppedPlayer = Player; }

		/** The target stands 5 m below a street that ends 5 m before it; the shooter on the street, this far from its edge. */
		bool GetIsClearDownFrom(const double FromEdgeCm) const
		{
			constexpr double EdgeCm = 1500.0;
			return GetIsClear(FVector(EdgeCm - FromEdgeCm, 0.0, 0.0), FVector(2000.0, 0.0, -500.0),
			                  FBox(FVector(-1000.0, -1000.0, -600.0), FVector(EdgeCm, 1000.0, 0.0)));
		}

	private:
		bool GetIsClear(const FVector& From, const FVector& To, const FBox& Between) const
		{
			AActor* const Shooter = SpawnBox(From, FVector::ZeroVector);
			GiveTo(*Shooter, M_ShooterPlayer);
			AActor* const Target = SpawnBox(To, FVector::ZeroVector);
			AActor* const Cover = SpawnBox(Between.GetCenter(), Between.GetExtent());
			if (UBoxComponent* const Box = Cast<UBoxComponent>(Cover->GetRootComponent()); M_StoppedPlayer != INDEX_NONE && IsValid(Box))
			{
				Box->SetCollisionResponseToAllChannels(ECR_Ignore);
				Box->SetCollisionResponseToChannel(FRTSPlayerCollision::GetWeaponTraceChannel(M_StoppedPlayer), ECR_Block);
			}
			const bool bIsClear = FAttackMoveSight::GetIsLineClear(*Shooter, *Target);
			for (AActor* const Actor : {Shooter, Target, Cover})
			{
				Actor->Destroy();
			}
			return bIsClear;
		}

		/** Without an owner component the actor belongs to nobody. */
		static void GiveTo(AActor& Actor, const int32 Player)
		{
			if (Player == INDEX_NONE)
			{
				return;
			}
			URTSComponent* const Owner = NewObject<URTSComponent>(&Actor);
			// Private; a Blueprint sets it in the editor.
			const FByteProperty* const OwningPlayer = FindFProperty<FByteProperty>(URTSComponent::StaticClass(), TEXT("OwningPlayer"));
			check(OwningPlayer);
			OwningPlayer->SetPropertyValue_InContainer(Owner, static_cast<uint8>(Player));
		}

		/** No extent: a place that stops nothing. */
		AActor* SpawnBox(const FVector& Place, const FVector& Extent) const
		{
			AActor* const Actor = M_World->SpawnActor<AActor>();
			UBoxComponent* const Box = NewObject<UBoxComponent>(Actor);
			Actor->SetRootComponent(Box);
			Box->SetBoxExtent(Extent.IsZero() ? FVector::OneVector : Extent);
			Box->SetCollisionEnabled(Extent.IsZero() ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
			Box->SetCollisionResponseToAllChannels(ECR_Block);
			Box->RegisterComponent();
			Actor->SetActorLocation(Place);
			return Actor;
		}

		UWorld* M_World = nullptr;
		int32 M_ShooterPlayer = INDEX_NONE;
		int32 M_StoppedPlayer = INDEX_NONE;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveRuleIsOnTest, "RTS.Commands.AttackMove.RuleIsOnInANewWorld",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveRuleIsOnTest::RunTest(const FString& Parameters)
{
	const AttackMoveGiveUpTestsPrivate::FCoverWorld World;
	TestTrue(TEXT("on without any map asking for it"), UAttackMoveRule::GetIsOn(World.GetWorld()));
	UAttackMoveRule* const Rule = World.GetWorld()->GetSubsystem<UAttackMoveRule>();
	if (not TestNotNull(TEXT("the rule of the world"), Rule))
	{
		return false;
	}
	Rule->SetIsOn(false);
	TestFalse(TEXT("a test can switch it off"), UAttackMoveRule::GetIsOn(World.GetWorld()));
	const AttackMoveGiveUpTestsPrivate::FCoverWorld Next;
	TestTrue(TEXT("the next world has it on again"), UAttackMoveRule::GetIsOn(Next.GetWorld()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveLowCoverTest, "RTS.Commands.AttackMove.LooksOverLowCover",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveLowCoverTest::RunTest(const FString& Parameters)
{
	const AttackMoveGiveUpTestsPrivate::FCoverWorld World;
	TestTrue(TEXT("nothing between"), World.GetIsClearOver(10.0));
	TestTrue(TEXT("sandbags hide the middle only, so the target stays one"), World.GetIsClearOver(130.0));
	TestFalse(TEXT("a wall hides the target"), World.GetIsClearOver(400.0));
	TestTrue(TEXT("a unit behind its own sandbags still fights"), World.GetIsClearFromBehind(130.0));
	TestFalse(TEXT("a unit right behind a wall does not"), World.GetIsClearFromBehind(400.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveBothSidesTest, "RTS.Commands.AttackMove.TheSameForPlayerAndEnemy",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveBothSidesTest::RunTest(const FString& Parameters)
{
	constexpr int32 Human = 1;
	constexpr int32 Harvest = 2;
	for (const int32 Player : {Human, Harvest})
	{
		AttackMoveGiveUpTestsPrivate::FCoverWorld World;
		World.SetShooterPlayer(Player);
		TestTrue(FString::Printf(TEXT("player %d: nothing between"), Player), World.GetIsClearOver(10.0));
		TestTrue(FString::Printf(TEXT("player %d: target behind sandbags"), Player), World.GetIsClearOver(130.0));
		TestTrue(FString::Printf(TEXT("player %d: behind its own sandbags"), Player), World.GetIsClearFromBehind(130.0));
		TestFalse(FString::Printf(TEXT("player %d: a wall between"), Player), World.GetIsClearOver(400.0));
		// Each side has its own channel for weapons, so what stops the one may let the other through.
		World.SetCoverStopsOnly(Player);
		TestFalse(FString::Printf(TEXT("player %d: a wall that stops its shots"), Player), World.GetIsClearOver(400.0));
		World.SetCoverStopsOnly(Player == Human ? Harvest : Human);
		TestTrue(FString::Printf(TEXT("player %d: a wall that stops the other side only"), Player), World.GetIsClearOver(400.0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveStreetEdgeTest, "RTS.Commands.AttackMove.TakesTheLowerTargetAgainAtTheEdge",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveStreetEdgeTest::RunTest(const FString& Parameters)
{
	using namespace AttackMoveGiveUpTestsPrivate;
	const FCoverWorld World;
	constexpr double BackCm = 1500.0;
	constexpr double AtTheEdgeCm = 100.0;
	TestFalse(TEXT("the edge of the street hides whoever stands 5 m lower"), World.GetIsClearDownFrom(BackCm));
	TestTrue(TEXT("at the edge the unit sees him"), World.GetIsClearDownFrom(AtTheEdgeCm));

	const AActor* const Target = GetDefault<AActor>();
	const auto GetIsLeftAloneAt = [Target, &World](FAttackMoveGiveUp& Rule, const double FromEdgeCm)
	{
		return Rule.GetIsLeftAlone(*Target, FVector::ZeroVector, [&World, FromEdgeCm] { return World.GetIsClearDownFrom(FromEdgeCm); });
	};
	FAttackMoveGiveUp Rule;
	Rule.BeginFight(Target);
	const float Left = FightUntilLeft(Rule, [&World](float) { return MakeLook(160.f, not World.GetIsClearDownFrom(BackCm)); });
	TestTrue(TEXT("the unit leaves him after about 4 seconds"), Left >= 4.f && Left < 5.f);
	TestTrue(TEXT("and drives on"), GetIsLeftAloneAt(Rule, BackCm));
	TestFalse(TEXT("at the edge it takes him again"), GetIsLeftAloneAt(Rule, AtTheEdgeCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveLeavesTest, "RTS.Commands.AttackMove.LeavesTargetsItCannotHurt",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveLeavesTest::RunTest(const FString& Parameters)
{
	using namespace AttackMoveGiveUpTestsPrivate;
	const AActor* const Target = GetDefault<AActor>();
	const auto Time = [Target](const TFunctionRef<FAttackMoveLook(float)> Look)
	{
		FAttackMoveGiveUp Rule;
		Rule.BeginFight(Target);
		return FightUntilLeft(Rule, Look);
	};
	const float Blocked = Time([](float) { return MakeLook(160.f, true); });
	TestTrue(TEXT("behind a wall it leaves after about 4 seconds"), Blocked >= 4.f && Blocked < 5.f);
	const float Armour = Time([](float) { return MakeLook(465.f); });
	TestTrue(TEXT("armour it cannot hurt is left after about 12 seconds"), Armour >= 12.f && Armour < 13.f);
	const float Far = Time([](float) { return MakeLook(465.f, true, false); });
	TestTrue(TEXT("a target out of reach is left after about 12 seconds, not after 4"), Far >= 12.f && Far < 13.f);
	const float Slow = Time([](float) { FAttackMoveLook Look = MakeLook(465.f); Look.SlowestReloadSeconds = 15.f; return Look; });
	TestTrue(TEXT("a slow gun gets three reloads"), Slow >= 45.f && Slow < 46.f);
	const float Packing = Time([](const float Seconds)
	{
		FAttackMoveLook Look = MakeLook(160.f, true);
		Look.bCanFight = Seconds > 20.f;
		return Look;
	});
	TestTrue(TEXT("unpacking a gun does not count"), Packing >= 23.f && Packing < 26.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveStaysTest, "RTS.Commands.AttackMove.StaysWhileItDoesDamage",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveStaysTest::RunTest(const FString& Parameters)
{
	using namespace AttackMoveGiveUpTestsPrivate;
	const AActor* const Target = GetDefault<AActor>();
	const auto Time = [Target](const TFunctionRef<FAttackMoveLook(float)> Look)
	{
		FAttackMoveGiveUp Rule;
		Rule.BeginFight(Target);
		return FightUntilLeft(Rule, Look);
	};
	TestEqual(TEXT("one hit in ten seconds is enough"), Time([](const float Seconds)
	{
		return MakeLook(1000.f - FMath::FloorToFloat(Seconds / 10.f));
	}), LongSeconds);
	TestEqual(TEXT("so is damage through a hole in the wall every three seconds"), Time([](const float Seconds)
	{
		return MakeLook(1000.f - FMath::FloorToFloat(Seconds / 3.f), true);
	}), LongSeconds);
	const float Healed = Time([](const float Seconds) { return MakeLook(FMath::Fmod(Seconds, 4.f) < 2.f ? 100.f : 80.f); });
	TestTrue(TEXT("a target that is healed as fast as it is hurt is left"), Healed < 20.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAttackMoveRemembersTest, "RTS.Commands.AttackMove.RemembersWhatItLeft",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAttackMoveRemembersTest::RunTest(const FString& Parameters)
{
	using namespace AttackMoveGiveUpTestsPrivate;
	const AActor* const Target = GetDefault<AActor>();
	const AActor* const Other = GetDefault<AStaticMeshActor>();
	const auto IsClear = [] { return true; };
	const auto IsBlocked = [] { return false; };
	const FVector Near(500.0, 0.0, 0.0);
	const FVector Far(1500.0, 0.0, 0.0);

	FAttackMoveGiveUp Wall;
	Wall.BeginFight(Target);
	FightUntilLeft(Wall, [](float) { return MakeLook(160.f, true); });
	TestTrue(TEXT("it does not stop again behind the same wall"), Wall.GetIsLeftAlone(*Target, Near, IsBlocked));
	TestTrue(TEXT("nor for the next enemy behind that wall"), Wall.GetIsLeftAlone(*Other, Near, IsBlocked));
	TestFalse(TEXT("that enemy counts as soon as the line to him is clear"), Wall.GetIsLeftAlone(*Other, Near, IsClear));
	TestTrue(TEXT("ten metres on the wall is still there"), Wall.GetIsLeftAlone(*Target, Far, IsBlocked));
	Wall.ForgetAll();
	TestFalse(TEXT("a new order may start with a target behind a wall"), Wall.GetIsLeftAlone(*Other, Near, IsBlocked));

	FAttackMoveGiveUp Fresh;
	TestFalse(TEXT("before a wall has held it up, nobody is passed by"), Fresh.GetIsLeftAlone(*Other, Near, IsBlocked));
	Fresh.BeginFight(Target);
	FightUntilLeft(Fresh, [](float) { return MakeLook(465.f); });
	TestFalse(TEXT("armour it cannot hurt is no wall: other enemies still count"), Fresh.GetIsLeftAlone(*Other, Near, IsBlocked));

	FAttackMoveGiveUp Opening;
	Opening.BeginFight(Target);
	FightUntilLeft(Opening, [](float) { return MakeLook(160.f, true); });
	TestFalse(TEXT("a clear line brings the target back at once"), Opening.GetIsLeftAlone(*Target, Near, IsClear));

	FAttackMoveGiveUp Armour;
	Armour.BeginFight(Target);
	FightUntilLeft(Armour, [](float) { return MakeLook(465.f); });
	TestTrue(TEXT("armour it cannot hurt is left alone for the whole order"), Armour.GetIsLeftAlone(*Target, Far, IsClear));
	Armour.ForgetAll();
	TestFalse(TEXT("a new order forgets that"), Armour.GetIsLeftAlone(*Target, Far, IsClear));
	return true;
}

#endif
