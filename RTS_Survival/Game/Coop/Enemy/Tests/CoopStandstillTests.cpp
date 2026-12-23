#include "../Claims/CoopStandstill.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopStandstillTest, "RTS.Coop.Enemy.Standstill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCoopStandstillTest::RunTest(const FString& Parameters)
{
	const FVector Place(1000., 2000., 0.);
	FCoopStandstill Still;
	TestFalse(TEXT("first look"), Still.Sample(Place, 1000, false));
	TestFalse(TEXT("waits"), Still.Sample(Place, 45000, false));
	TestTrue(TEXT("stood too long"), Still.Sample(Place, 46000, false));
	Still.Sent(46000);
	TestEqual(TEXT("counted"), Still.Tries, 1);
	TestFalse(TEXT("the new order gets time"), Still.Sample(Place, 60000, false));
	TestTrue(TEXT("still there"), Still.Sample(Place + FVector(100., 0., 500.), 91000, false));
	TestFalse(TEXT("moved on"), Still.Sample(Place + FVector(400., 0., 0.), 92000, false));
	TestEqual(TEXT("starts again"), Still.Tries, 0);
	TestFalse(TEXT("a fight is no standstill"), Still.Sample(Place + FVector(400., 0., 0.), 200000, true));
	TestFalse(TEXT("counted from the end of the fight"), Still.Sample(Place + FVector(400., 0., 0.), 244000, false));
	return true;
}
#endif
