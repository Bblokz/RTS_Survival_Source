// Copyright (C) Bas Blokzijl - All rights reserved.

// Unit tests for the build radius placement rules (Docs/UI/BuildRadiusZone.md):
// - a building is inside a build radius when any of its grid squares is, not only its centre;
// - barriers (trench, barbed wire) may go BarrierBuildRadiusMlt (1.33) times further out;
// - the Gamma Facility's build radius is twice its old 3300 cm.
// Run: Automation RunTests RTS.BuildRadius (Source/Tools/BuildRadiusZone/run_build_radius_rules_tests.ps1).
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Player/PlayerBuildRadiusManager/BuildRadiusPlacementRules/BuildRadiusPlacementRules.h"
#include "RTS_Survival/UnitData/NomadicVehicleData.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

namespace BuildRadiusPlacementRulesTestsPrivate
{
	constexpr float Tolerance = 0.01f;
	constexpr int32 PlayerOwner = 1;
	constexpr float OldGammaFacilityBuildRadius = 3300.f;
	constexpr float TestRadius = 1000.f;
	// Grid step of the test footprints; a 3x3 building is then 12 m wide.
	constexpr float SquareStep = 400.f;
	constexpr int32 FootprintSquaresPerSide = 3;
	const FVector2D Host(0.f, 0.f);

	/** @return The square centres of a FootprintSquaresPerSide x FootprintSquaresPerSide building at the centre. */
	TArray<FVector2D> MakeSquareFootprint(const FVector2D& BuildingCenter)
	{
		TArray<FVector2D> SquareCenters;
		const float FirstOffset = -SquareStep * (FootprintSquaresPerSide - 1) * 0.5f;
		for (int32 IndexX = 0; IndexX < FootprintSquaresPerSide; ++IndexX)
		{
			for (int32 IndexY = 0; IndexY < FootprintSquaresPerSide; ++IndexY)
			{
				SquareCenters.Add(BuildingCenter + FVector2D(FirstOffset + IndexX * SquareStep,
				                                             FirstOffset + IndexY * SquareStep));
			}
		}
		return SquareCenters;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuildRadiusFootprintSquaresTest, "RTS.BuildRadius.Rules.FootprintSquares",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBuildRadiusFootprintSquaresTest::RunTest(const FString& Parameters)
{
	using namespace BuildRadiusPlacementRulesTestsPrivate;

	// Centre 11.5 m out of a 10 m radius; the inner column of squares sits at 7.5 m.
	const FVector2D CenterOutside(1150.f, 0.f);
	const TArray<FVector2D> OverlappingSquares = MakeSquareFootprint(CenterOutside);
	TestFalse(TEXT("The building centre alone is outside the radius"),
	          FBuildRadiusPlacementRules::GetIsAnySquareInRadius({}, CenterOutside, Host, TestRadius));
	TestTrue(TEXT("One square inside is enough to place the building"),
	         FBuildRadiusPlacementRules::GetIsAnySquareInRadius(OverlappingSquares, CenterOutside, Host, TestRadius));
	TestEqual(TEXT("The distance is to the nearest square, not the centre"),
	          FBuildRadiusPlacementRules::GetDistanceToNearestSquare(OverlappingSquares, CenterOutside, Host), 750.f,
	          Tolerance);

	// Every square outside: inner column at 13 m.
	const FVector2D CenterFarOutside(1700.f, 0.f);
	TestFalse(TEXT("No square inside: the building is outside"),
	          FBuildRadiusPlacementRules::GetIsAnySquareInRadius(MakeSquareFootprint(CenterFarOutside),
	                                                             CenterFarOutside, Host, TestRadius));

	// Diagonal: the corner square at (700, 700) is 9.9 m away; the centre (1100, 1100) is 15.6 m away.
	const FVector2D CenterDiagonal(1100.f, 1100.f);
	TestTrue(TEXT("A corner square inside on the diagonal is enough"),
	         FBuildRadiusPlacementRules::GetIsAnySquareInRadius(MakeSquareFootprint(CenterDiagonal), CenterDiagonal,
	                                                            Host, TestRadius));

	// The inner column lands exactly on the border.
	const FVector2D CenterOnBorder(TestRadius + SquareStep, 0.f);
	TestTrue(TEXT("A square exactly on the border counts as inside"),
	         FBuildRadiusPlacementRules::GetIsAnySquareInRadius(MakeSquareFootprint(CenterOnBorder), CenterOnBorder,
	                                                            Host, TestRadius));

	// Without grid squares the placement location decides, as before.
	TestTrue(TEXT("No squares: a location inside passes"),
	         FBuildRadiusPlacementRules::GetIsAnySquareInRadius({}, FVector2D(900.f, 0.f), Host, TestRadius));
	TestFalse(TEXT("No squares: a location outside fails"),
	          FBuildRadiusPlacementRules::GetIsAnySquareInRadius({}, FVector2D(1100.f, 0.f), Host, TestRadius));

	// Like the drawn zone, height does not count: a host on a hill uses the same ground distance.
	TestEqual(TEXT("Distance is measured on the ground"),
	          FBuildRadiusPlacementRules::GetDistanceToNearestSquare({}, FVector2D(600.f, 800.f), Host), 1000.f,
	          Tolerance);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuildRadiusBarrierRadiusTest, "RTS.BuildRadius.Rules.BarrierRadius",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBuildRadiusBarrierRadiusTest::RunTest(const FString& Parameters)
{
	using namespace BuildRadiusPlacementRulesTestsPrivate;
	using DeveloperSettings::GameBalance::BuildingRadii::BarrierBuildRadiusMlt;
	const FVector HostLocation = FVector::ZeroVector;

	TestEqual(TEXT("Barriers get 33% more radius"), BarrierBuildRadiusMlt, 1.33f, Tolerance);
	TestEqual(TEXT("Barrier radius of a 10 m build radius"), FBuildRadiusPlacementRules::GetBarrierRadius(TestRadius),
	          1330.f, Tolerance);

	const FVector InFrontOfBase(1300.f, 0.f, 0.f);
	TestTrue(TEXT("A trench or wire 13 m out of a 10 m radius may be placed"),
	         FBuildRadiusPlacementRules::GetIsBarrierLocationInRadius(InFrontOfBase, HostLocation, TestRadius));
	TestFalse(TEXT("A building square 13 m out of a 10 m radius may not"),
	          FBuildRadiusPlacementRules::GetIsAnySquareInRadius({FVector2D(InFrontOfBase)}, FVector2D(InFrontOfBase),
	                                                             FVector2D(HostLocation), TestRadius));
	TestTrue(TEXT("A barrier exactly on the larger border may be placed"),
	         FBuildRadiusPlacementRules::GetIsBarrierLocationInRadius(FVector(1330.f, 0.f, 0.f), HostLocation,
	                                                                  TestRadius));
	TestFalse(TEXT("A barrier past the larger border may not"),
	          FBuildRadiusPlacementRules::GetIsBarrierLocationInRadius(FVector(1340.f, 0.f, 0.f), HostLocation,
	                                                                   TestRadius));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBuildRadiusGammaFacilityTest, "RTS.BuildRadius.Rules.GammaFacilityRadius",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBuildRadiusGammaFacilityTest::RunTest(const FString& Parameters)
{
	using namespace BuildRadiusPlacementRulesTestsPrivate;
	using namespace DeveloperSettings::GameBalance::BuildingRadii;
	const ACPPGameState* const GameState = GetDefault<ACPPGameState>();
	const FNomadicData GammaFacilityData = GameState->GetNomadicDataOfPlayer(
		PlayerOwner, ENomadicSubtype::Nomadic_GerGammaFacility);

	TestEqual(TEXT("Gamma Facility build radius is 1.6x the old 3300 cm (doubled, then cut by 20%)"),
	          GammaFacilityData.BuildRadius, 2.f * 0.8f * OldGammaFacilityBuildRadius * GameRadiusMlt, Tolerance);
	TestEqual(TEXT("Gamma Facility data uses GammaFacilityBuildRadius"), GammaFacilityData.BuildRadius,
	          GammaFacilityBuildRadius, Tolerance);
	TestEqual(TEXT("The HQ build radius is unchanged"),
	          GameState->GetNomadicDataOfPlayer(PlayerOwner, ENomadicSubtype::Nomadic_GerHq).BuildRadius,
	          HQBuildingRadius, Tolerance);
	return true;
}

#endif
