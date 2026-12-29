// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/ShieldRail/MedBay/ShieldRailMedBayComponent.h"
#include "RTS_Survival/Buildings/ShieldRail/MedBay/ShieldRailMedBaySettings.h"
#include "RTS_Survival/Buildings/ShieldRail/MedBay/ShieldRailMedCycle.h"
#include "RTS_Survival/Buildings/ShieldRail/MedBay/ShieldRailMedHood.h"
#include "RTS_Survival/Buildings/ShieldRail/MedBay/ShieldRailMedPlaces.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailHQBays.h"

namespace ShieldRailMedBayTests
{
	using EStage = EShieldRailMedStage;
	using EStep = EShieldRailMedStep;

	constexpr double StepSeconds = 1.0 / 30.0;
	constexpr double LongTime = 60.0;
	constexpr double ManRadius = 35.0;
	constexpr double ManHeight = 185.0;
	// The ground lies this much below the plate, where the soldiers' feet are.
	constexpr double GroundZ = -12.0;

	FShieldRailMedSigns GetPatientInPlace()
	{
		FShieldRailMedSigns Signs;
		Signs.bIsAlive = true;
		Signs.bIsOrderOurs = true;
		Signs.bIsEverybodyInPlace = true;
		Signs.bIsUnderHood = true;
		Signs.bIsHoodFree = true;
		return Signs;
	}

	/** Lets time pass until it is done. @return The seconds it took; unset when it took too long. */
	TOptional<double> Run(FShieldRailMedCycle& Cycle, const FShieldRailMedSigns& Signs, TFunctionRef<bool(EStep)> GetIsDone)
	{
		for (double Time = 0.0; Time < LongTime; Time += StepSeconds)
		{
			if (GetIsDone(Cycle.Advance(StepSeconds, Signs)))
			{
				return Time;
			}
		}
		return {};
	}

	FShieldRailMedCycle GetHealing()
	{
		FShieldRailMedCycle Cycle;
		Cycle.Expect();
		Run(Cycle, GetPatientInPlace(), [&Cycle](EStep) { return Cycle.GetIsHealing(); });
		return Cycle;
	}

	bool GetOpens(FShieldRailMedCycle& Cycle, const FShieldRailMedSigns& Signs, const double Within)
	{
		const TOptional<double> Seconds = Run(Cycle, Signs, [&Cycle](EStep) { return Cycle.GetHood().GetIsOpen(); });
		return Seconds.IsSet() && Seconds.GetValue() < Within;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMedCycleTest, "RTS.ShieldRail.MedBay.HealsOneSquadAndLetsItOut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMedCycleTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMedBayTests;
	FShieldRailMedCycle Cycle;
	TestTrue(TEXT("An empty bay is open"), Cycle.GetHood().GetIsOpen() && not Cycle.GetIsWorking());
	Cycle.Expect();
	FShieldRailMedSigns Signs = GetPatientInPlace();
	Signs.bIsEverybodyInPlace = false;
	Signs.bIsUnderHood = false;
	for (int32 Step = 0; Step < 100; ++Step)
	{
		TestTrue(TEXT("Waits for a squad that walks"), Cycle.Advance(StepSeconds, Signs) == EStep::None);
	}
	TestTrue(TEXT("The hood waits too"), Cycle.GetHood().GetIsOpen() && not Cycle.GetIsHealing());
	Signs = GetPatientInPlace();
	TestTrue(TEXT("Keeps it in place"), Cycle.Advance(StepSeconds, Signs) == EStep::Settle);
	TestFalse(TEXT("Not healed before the hood is down"), Cycle.GetIsHealing());
	double Before = Cycle.GetHood().GetAngle();
	const TOptional<double> Closing = Run(Cycle, Signs, [&](EStep)
	{
		const bool bIsBack = Cycle.GetHood().GetAngle() < Before;
		Before = Cycle.GetHood().GetAngle();
		if (bIsBack)
		{
			AddError(TEXT("The hood goes down in one move"));
		}
		return Cycle.GetIsHealing();
	});
	TestTrue(TEXT("The hood comes down in a few seconds"), Closing.IsSet() && Closing.GetValue() > 2.0 && Closing.GetValue() < 8.0);
	TestTrue(TEXT("Healed under a closed hood"), Cycle.GetHood().GetIsClosed() && Cycle.GetIsWorking());
	Signs.bIsWhole = true;
	const TOptional<double> Opening = Run(Cycle, Signs, [](const EStep Step) { return Step == EStep::SendOut; });
	TestTrue(TEXT("It is sent out"), Opening.IsSet() && Opening.GetValue() < 8.0);
	TestTrue(TEXT("Free for the next one"), Cycle.GetStage() == EStage::Empty && not Cycle.GetIsHealing());
	TestTrue(TEXT("Opens to the end"), GetOpens(Cycle, FShieldRailMedSigns(), 4.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMedInterruptionTest, "RTS.ShieldRail.MedBay.EveryInterruptionOpensTheHood",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMedInterruptionTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMedBayTests;
	constexpr double SpringSeconds = 1.6;
	const TPair<const TCHAR*, TFunction<void(FShieldRailMedSigns&)>> Interruptions[] = {
		{TEXT("dead"), [](FShieldRailMedSigns& Signs) { Signs.bIsAlive = false; }},
		{TEXT("another order"), [](FShieldRailMedSigns& Signs) { Signs.bIsOrderOurs = false; }}
	};
	for (const auto& Interruption : Interruptions)
	{
		FShieldRailMedSigns Signs = GetPatientInPlace();
		Interruption.Value(Signs);
		FShieldRailMedCycle Cycle = GetHealing();
		TestTrue(FString::Printf(TEXT("Lets go when healed: %s"), Interruption.Key), Cycle.Advance(StepSeconds, Signs) == EStep::LetGo);
		TestTrue(FString::Printf(TEXT("Springs open: %s"), Interruption.Key), GetOpens(Cycle, Signs, SpringSeconds));
		TestFalse(FString::Printf(TEXT("Heals no more: %s"), Interruption.Key), Cycle.GetIsHealing());

		FShieldRailMedCycle Early;
		Early.Expect();
		TestTrue(FString::Printf(TEXT("Lets go on the way: %s"), Interruption.Key), Early.Advance(StepSeconds, Signs) == EStep::LetGo);

		FShieldRailMedCycle Late = GetHealing();
		FShieldRailMedSigns Whole = GetPatientInPlace();
		Whole.bIsWhole = true;
		Late.Advance(StepSeconds, Whole);
		TestTrue(FString::Printf(TEXT("Lets go while it opens: %s"), Interruption.Key), Late.Advance(StepSeconds, Signs) == EStep::LetGo);
		TestTrue(FString::Printf(TEXT("Springs open then too: %s"), Interruption.Key), GetOpens(Late, Signs, SpringSeconds));
	}
	FShieldRailMedCycle Aborted = GetHealing();
	Aborted.Abort();
	TestTrue(TEXT("Springs open when the bay is gone"), GetOpens(Aborted, FShieldRailMedSigns(), SpringSeconds));

	FShieldRailMedCycle Lost;
	Lost.Expect();
	FShieldRailMedSigns Signs = GetPatientInPlace();
	Signs.bIsEverybodyInPlace = false;
	Signs.bIsLost = true;
	TestTrue(TEXT("Gives up a squad that does not come"), Lost.Advance(StepSeconds, Signs) == EStep::LetGo);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMedOpenHealingTest, "RTS.ShieldRail.MedBay.HealsUnderTheOpenHoodWhenSomebodyIsInTheWay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMedOpenHealingTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMedBayTests;
	FShieldRailMedSigns Beside = GetPatientInPlace();
	Beside.bIsUnderHood = false;
	FShieldRailMedCycle Cycle;
	Cycle.Expect();
	const TOptional<double> Seconds = Run(Cycle, Beside, [&Cycle](EStep) { return Cycle.GetIsHealing(); });
	TestTrue(TEXT("Beside the bay it is healed at once"), Seconds.IsSet() && Seconds.GetValue() < 1.0);
	TestTrue(TEXT("With the hood open"), Cycle.GetHood().GetIsOpen());

	FShieldRailMedCycle Closed = GetHealing();
	FShieldRailMedSigns Stray = GetPatientInPlace();
	Stray.bIsHoodFree = false;
	TestTrue(TEXT("Somebody in the way opens it"), GetOpens(Closed, Stray, 8.0));
	TestTrue(TEXT("The healing goes on"), Closed.GetIsHealing() && Closed.GetStage() == EStage::Treating);
	const TOptional<double> Again = Run(Closed, GetPatientInPlace(), [&Closed](EStep) { return Closed.GetHood().GetIsClosed(); });
	TestTrue(TEXT("It closes again when he is gone"), Again.IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMedHoodTest, "RTS.ShieldRail.MedBay.TheHoodStaysInItsPlaceAndCutsNobody",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMedHoodTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMedBayTests;
	using namespace ShieldRailMedHood;
	const FShieldRailHQBayPlace* Site = ShieldRailHQBays::Find(EBuildingExpansionType::BTX_RusRailMedBay);
	if (not TestTrue(TEXT("The HQ has a place for it"), Site != nullptr))
	{
		return false;
	}
	constexpr double Highest = 900.0;
	const FBox Allowed(FVector(-Site->Size.X / 2, -Site->Size.Y / 2, 0.0), FVector(Site->Size.X / 2, Site->Size.Y / 2, Highest));
	const TArray<FVector> Places = ShieldRailMedPlaces::GetInside(ShieldRailMedPlaces::PlaceCount);
	FShieldRailMedCanvas Canvas;
	int32 VertexCount = 0;
	for (double Angle = OpenAngle; Angle <= ClosedAngle; Angle += 1.0)
	{
		MakeCanvas(Angle, Canvas);
		const FBox Bounds(Canvas.Vertices);
		TestTrue(FString::Printf(TEXT("Inside its place at %.0f: %s"), Angle, *Bounds.ToString()), Allowed.IsInside(Bounds));
		TestTrue(TEXT("The same triangles at every angle"), VertexCount == 0 || VertexCount == Canvas.Vertices.Num());
		VertexCount = Canvas.Vertices.Num();
		TestFalse(TEXT("No broken point"), Canvas.Vertices.ContainsByPredicate([](const FVector& Point) { return Point.ContainsNaN(); }));
		for (const FVector& Place : Places)
		{
			TestFalse(FString::Printf(TEXT("A man at %s is cut at %.0f"), *Place.ToString(), Angle),
			          GetCuts(Angle, Place + FVector(0.0, 0.0, GroundZ), ManRadius, ManHeight));
		}
	}
	TestTrue(TEXT("The check finds a man in the canvas"), GetCuts(ClosedAngle, FVector(300.0, 0.0, GroundZ), ManRadius, ManHeight));
	TestFalse(TEXT("The hood waits for a man who stands too far forward"), GetIsClear(FVector(270.0, 0.0, GroundZ), ManRadius, ManHeight));
	for (const FVector& Place : Places)
	{
		constexpr double StopsShort = 75.0;
		TestTrue(FString::Printf(TEXT("Clear in front of %s"), *Place.ToString()),
		         GetIsClear(Place + FVector(StopsShort, 0.0, GroundZ), ManRadius, ManHeight));
	}
	TestTrue(TEXT("The check finds a man in the shell"), GetShellCuts(FVector(-330.0, 0.0, GroundZ), ManRadius, ManHeight));
	const FVector Top = GetRibRotation(90.0).RotateVector(FVector(0.0, 0.0, 100.0));
	TestTrue(TEXT("A rib at 90 stands up"), Top.Equals(FVector(0.0, 0.0, 100.0), 0.1));
	TestTrue(TEXT("A rib at 180 lies in front"), GetRibRotation(180.0).RotateVector(FVector(0.0, 0.0, 100.0)).X > 99.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMedPlacesTest, "RTS.ShieldRail.MedBay.EverybodyHasAPlaceOfHisOwn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMedPlacesTest::RunTest(const FString& Parameters)
{
	using namespace ShieldRailMedBayTests;
	constexpr double Closest = 2.0 * ManRadius + 20.0;
	const auto CheckApart = [this](const TArray<FVector>& Places)
	{
		for (int32 First = 0; First < Places.Num(); ++First)
		{
			for (int32 Second = First + 1; Second < Places.Num(); ++Second)
			{
				TestTrue(TEXT("Nobody stands in another"), FVector::Dist2D(Places[First], Places[Second]) >= Closest);
			}
		}
	};
	for (int32 Count = 1; Count <= ShieldRailMedPlaces::PlaceCount; ++Count)
	{
		const TArray<FVector> Places = ShieldRailMedPlaces::GetInside(Count);
		TestEqual(TEXT("Places for all"), Places.Num(), Count);
		CheckApart(Places);
		for (const FVector& Place : Places)
		{
			TestFalse(TEXT("Clear of the shell"), ShieldRailMedHood::GetShellCuts(
				          Place + FVector(0.0, 0.0, GroundZ), ManRadius, ManHeight));
		}
		TArray<FVector> Men;
		for (int32 Man = 0; Man < Count; ++Man)
		{
			Men.Add(FVector(900.0 + 70.0 * (Man % 4), 60.0 * Man, 0.0));
		}
		const TArray<int32> Chosen = ShieldRailMedPlaces::Assign(Men, Places);
		TestEqual(TEXT("Every man another place"), TSet<int32>(Chosen).Num(), Count);
		TestFalse(TEXT("Every man has one"), Chosen.Contains(INDEX_NONE));
	}
	for (const int32 Side : {-1, 1})
	{
		const TArray<FVector> Beside = ShieldRailMedPlaces::GetBeside(ShieldRailMedPlaces::PlaceCount, Side);
		CheckApart(Beside);
		for (const FVector& Place : Beside)
		{
			TestTrue(TEXT("Beside the bay, not in it"), Place.Y * Side > 450.0 + ManRadius);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FShieldRailMedAssetsTest, "RTS.ShieldRail.MedBay.ItsAssetsAreInTheGame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShieldRailMedAssetsTest::RunTest(const FString& Parameters)
{
	const UShieldRailMedBaySettings* Settings = GetDefault<UShieldRailMedBaySettings>();
	for (const FSoftObjectPath& Path : Settings->GetAssets())
	{
		TestNotNull(FString::Printf(TEXT("%s"), *Path.ToString()), Path.TryLoad());
	}
	const FShieldRailHQBayPlace* Site = ShieldRailHQBays::Find(EBuildingExpansionType::BTX_RusRailMedBay);
	UClass* Class = Site != nullptr ? LoadClass<AActor>(nullptr, *Site->GetClassPath()) : nullptr;
	if (not TestNotNull(TEXT("The Blueprint of the bay"), Class))
	{
		return false;
	}
	bool bHasComponent = false;
	AActor::ForEachComponentOfActorClassDefault<UShieldRailMedBayComponent>(Class, [&bHasComponent](const UShieldRailMedBayComponent*)
	{
		bHasComponent = true;
		return false;
	});
	TestTrue(TEXT("It has the component that heals"), bHasComponent);
	return true;
}

#endif
