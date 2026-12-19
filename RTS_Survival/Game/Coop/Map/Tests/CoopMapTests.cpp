#include "../CoopBerlinBindings.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopMapNegatives, "RTS.Coop.Map.BeforeReady",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopMapNegatives::RunTest(const FString&)
{
	TArray<FCoopMapFact> Facts;
	const TArray<FName> Keys = FCoopMapValidator::Required();
	for (const FName Key : Keys)
	{
		FCoopMapFact& Fact = Facts.AddDefaulted_GetRef();
		Fact.Key = Key;
		Fact.Pads = 4;
	}
	const int32 Patrol = Keys.IndexOfByKey(FName(TEXT("BerlinPatrol_North")));
	if (not Facts.IsValidIndex(Patrol))
	{
		return false;
	}
	TestTrue(TEXT("valid"), FCoopMapValidator::Check(Facts).IsEmpty());
	Facts[0].bTag = false;
	TestEqual(TEXT("tag"), FCoopMapValidator::Check(Facts), FString(TEXT("MissingTag:Coop.Bindings")));
	Facts[0].bTag = true;
	const FCoopMapFact Duplicate = Facts[Patrol];
	Facts.Add(Duplicate);
	TestEqual(TEXT("duplicate"), FCoopMapValidator::Check(Facts), FString(TEXT("DuplicateBinding:BerlinPatrol_North")));
	Facts.Pop();
	Facts[Patrol].bSoviet = true;
	Facts[Patrol].Owner = 2;
	TestEqual(TEXT("slot"), FCoopMapValidator::Check(Facts), FString(TEXT("SovietOwner:BerlinPatrol_North")));
	return true;
}
#endif
