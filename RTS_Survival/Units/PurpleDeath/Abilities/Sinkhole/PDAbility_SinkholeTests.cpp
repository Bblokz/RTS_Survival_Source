// Copyright (C) Bas Blokzijl - All rights reserved.
// Sinkhole without a map: what it may drag down, how deep, where the hull goes and for how long.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_Sinkhole.h"
#include "PDAbility_SinkholeNumbers.h"
#include "PDAbility_SinkholeRules.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Charge/PDAbility_ChargeRules.h"

namespace PDAbilitySinkholeTestPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float Step = 0.05f;

	FPDSinkholeVictim MakeDraggable()
	{
		FPDSinkholeVictim Victim;
		Victim.bIsTrackedVehicle = true;
		Victim.bIsAlive = true;
		Victim.bIsHostile = true;
		Victim.bIsOnTheGround = true;
		return Victim;
	}

	/** @return Seconds until the vehicle is back, with the grip lost after LetGoAfter. */
	float RunClock(const float LetGoAfter)
	{
		FPDSinkholeClock Clock;
		while (not Clock.GetIsOver() && Clock.Seconds < 60.f)
		{
			if (Clock.Seconds >= LetGoAfter)
			{
				Clock.LetGo();
			}
			Clock.Advance(Step);
		}
		return Clock.Seconds;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilitySinkholeTest, "RTS.PurpleDeath.Abilities.Sinkhole",
                                 PDAbilitySinkholeTestPrivate::Flags)

bool FPDAbilitySinkholeTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilitySinkholeTestPrivate;
	using namespace PDAbilitySinkholeNumbers;
	const UPDAbility_Sinkhole* const Ability = GetDefault<UPDAbility_Sinkhole>();
	TestTrue(TEXT("It is the Sinkhole ability"), Ability->GetAbility() == EPDAbility::Sinkhole);
	TestTrue(TEXT("It is aimed at a unit"), Ability->GetTargeting() == EPDAbilityTarget::Actor);

	TestTrue(TEXT("A hostile vehicle on the ground can be dragged"),
	         PDSinkholeRules::GetCanBeDragged(MakeDraggable()));
	for (bool FPDSinkholeVictim::* const Needed : {&FPDSinkholeVictim::bIsTrackedVehicle,
	     &FPDSinkholeVictim::bIsAlive, &FPDSinkholeVictim::bIsHostile, &FPDSinkholeVictim::bIsOnTheGround})
	{
		FPDSinkholeVictim Victim = MakeDraggable();
		Victim.*Needed = false;
		TestFalse(TEXT("Without what it needs it cannot"), PDSinkholeRules::GetCanBeDragged(Victim));
	}
	for (bool FPDSinkholeVictim::* const Refuses : {&FPDSinkholeVictim::bIsDeployedBuilding,
	     &FPDSinkholeVictim::bIsAnchored, &FPDSinkholeVictim::bIsTooHeavy, &FPDSinkholeVictim::bIsInTow,
	     &FPDSinkholeVictim::bIsOnStructure, &FPDSinkholeVictim::bIsHeld})
	{
		FPDSinkholeVictim Victim = MakeDraggable();
		Victim.*Refuses = true;
		TestFalse(TEXT("With what refuses it cannot"), PDSinkholeRules::GetCanBeDragged(Victim));
	}
	TestTrue(TEXT("A Maus is too heavy"),
	         PDAbilityChargeRules::GetWeight(ETankSubtype::Tank_Maus) == EPDRamWeight::Fixed);
	TestTrue(TEXT("So is a train"),
	         PDAbilityChargeRules::GetWeight(ETankSubtype::Tank_HeavyTrain) == EPDRamWeight::Fixed);

	const float Depth = PDSinkholeRules::GetSinkDepthCm(180.f, 270.f);
	TestEqual(TEXT("Half of its height"), Depth, 135.f, 0.1f);
	TestTrue(TEXT("The deck of a flat hull stays out"), PDSinkholeRules::GetSinkDepthCm(100.f, 400.f) < 100.f);
	TestTrue(TEXT("A small one still goes down visibly"),
	         PDSinkholeRules::GetSinkDepthCm(90.f, 90.f) >= LeastDepthCm);

	const float Lift = PDSinkholeRules::GetAimLiftCm(100.f, Depth, 270.f);
	TestTrue(TEXT("The aim point stays above the soil"), 100.f - Depth + Lift > 0.f);
	TestTrue(TEXT("and not above where it was"), 100.f - Depth + Lift <= 100.f);
	TestEqual(TEXT("Nothing is lifted before it sinks"), PDSinkholeRules::GetAimLiftCm(100.f, 0.f, 270.f), 0.f, 0.01f);

	const FTransform Start(FRotator(0.f, 90.f, 0.f), FVector(100.f, 200.f, 30.f));
	const FVector Pivot(100.f, 200.f, 30.f);
	const FTransform Back = PDSinkholeRules::GetSunkTransform(Start, Pivot, FVector::ForwardVector, Depth, 0.f);
	TestTrue(TEXT("Up again it is exactly where it was"), Back.Equals(Start, 0.0));
	const FTransform Down = PDSinkholeRules::GetSunkTransform(Start, Pivot, FVector::ForwardVector, Depth, 1.f);
	TestEqual(TEXT("Down it is this deep"), static_cast<float>(Start.GetLocation().Z - Down.GetLocation().Z), Depth,
	          0.1f);
	// Points 200 cm to the worm's side and 200 cm away from it, at the height of the belly.
	const auto HeightOf = [&Start, &Down](const FVector& World)
	{
		return Down.TransformPosition(Start.InverseTransformPosition(World)).Z;
	};
	TestTrue(TEXT("The side of the worm goes down furthest"),
	         HeightOf(Pivot + FVector(200.f, 0.f, 0.f)) < HeightOf(Pivot - FVector(200.f, 0.f, 0.f)) - 20.0);

	TestEqual(TEXT("It is stuck for the whole time, way down and up included"), RunClock(StuckSeconds * 2.f),
	          StuckSeconds, 3.f * Step);
	TestEqual(TEXT("A lost grip brings it up at once"), RunClock(2.f), 2.f + RiseSeconds, 3.f * Step);
	TestTrue(TEXT("Lost while it still goes down, it is back sooner"), RunClock(0.3f) < 0.3f + RiseSeconds);
	return true;
}

#endif
