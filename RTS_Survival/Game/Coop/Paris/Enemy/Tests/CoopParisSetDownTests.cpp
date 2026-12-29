// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisSetDown.h"

#include "RTS_Survival/Game/Coop/Paris/CoopParisEngine.h"

namespace CoopParisSetDownTestsPrivate
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	// A collapsed house and the drop place on it, as in the match of 25 December.
	const FBox2D House(FVector2D(15260.0, -31130.0), FVector2D(16470.0, -29620.0));
	const FVector OnHouse(15370.0, -30600.0, 0.0);

	TOptional<FVector> CheckOutsideHouse(const FVector& Place)
	{
		return House.IsInside(FVector2D(Place)) ? TOptional<FVector>() : Place;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopParisSetDownTest, "RTS.Coop.Paris.Enemy.SetDown", CoopParisSetDownTestsPrivate::Flags)
bool FCoopParisSetDownTest::RunTest(const FString&)
{
	using namespace CoopParisSetDownTestsPrivate;
	const FVector Free = OnHouse - FVector(5000.0, 0.0, 0.0);
	const TOptional<FVector> Same = FCoopParisSetDown::Choose(Free, &CheckOutsideHouse);
	TestTrue(TEXT("free ground is taken as it is"), Same.IsSet() && Same->Equals(Free));

	const TOptional<FVector> Beside = FCoopParisSetDown::Choose(OnHouse, &CheckOutsideHouse);
	constexpr double ShortWalkCm = 700.0;
	TestTrue(TEXT("a place on a house moves off it"), Beside.IsSet() && not House.IsInside(FVector2D(*Beside)));
	TestTrue(TEXT("and stays close"), Beside.IsSet() && FVector::Dist2D(*Beside, OnHouse) < ShortWalkCm);

	int32 Asked = 0;
	const TOptional<FVector> Nowhere = FCoopParisSetDown::Choose(OnHouse, [&Asked](const FVector&)
	{
		++Asked;
		return TOptional<FVector>();
	});
	TestFalse(TEXT("no ground, no place"), Nowhere.IsSet());
	constexpr int32 MostAsked = 200;
	TestTrue(TEXT("and the search ends"), Asked > 1 && Asked < MostAsked);
	return true;
}

#endif
