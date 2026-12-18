#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Enemy/StrategicAI/Component/EnemyStrategicAIComponent.h"

namespace
{
	using EBxp = EBuildingExpansionType;
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishSovietConstructionDoctrineTest,
	"RTS.Skirmish.Construction.SovietDoctrine", TestFlags)

bool FSkirmishSovietConstructionDoctrineTest::RunTest(const FString& Parameters)
{
	const ESkirmishBuildFocus Focuses[] = {ESkirmishBuildFocus::Normal, ESkirmishBuildFocus::InfantryAndArmoredCars,
		ESkirmishBuildFocus::TankLover, ESkirmishBuildFocus::HeavyTankRoller, ESkirmishBuildFocus::Turtle};
	const ESkirmishPersonality Personalities[] = {ESkirmishPersonality::Balanced, ESkirmishPersonality::Aggressive,
		ESkirmishPersonality::Defensive, ESkirmishPersonality::Steamroller};
	for (const ESkirmishBuildFocus Focus : Focuses)
	{
		for (const ESkirmishPersonality Personality : Personalities)
		{
			const TArray<EBxp> Order = SkirmishConstruction::MakeBuildOrder(Focus, Personality);
			TestTrue(TEXT("Every profile opens with a pair of barracks"),
			         Order.IsValidIndex(1) && Order[0] == EBxp::BTX_RusBarracks && Order[1] == EBxp::BTX_RusBarracks);
			const int32 Factory = Order.Find(EBxp::BTX_RusFactory);
			const int32 Research = Order.Find(EBxp::BTX_RusResearchCenter);
			TestTrue(TEXT("Vehicle production precedes research"), Factory != INDEX_NONE && Research > Factory);
			TestTrue(TEXT("Every profile can build a refinery"), Order.Contains(EBxp::BTX_RusIndustrialRefinery));
			TestTrue(TEXT("Every profile can build an anti-tank weapon pit"), Order.Contains(EBxp::BTX_Rus53KPit));
			TestTrue(TEXT("Every profile can build an artillery pit"), Order.Contains(EBxp::BTX_Rus120MortarPit));
			const int32 Refinery = Order.Find(EBxp::BTX_RusIndustrialRefinery);
			const int32 Crane = Order.Find(EBxp::BTX_RusConstructionCrane);
			TestTrue(TEXT("Every profile builds one construction crane once its economy runs"),
			         Crane > Refinery && Order.FilterByPredicate([](const EBxp Type)
			         {
				         return Type == EBxp::BTX_RusConstructionCrane;
			         }).Num() == 1);
			TestTrue(TEXT("Every profile builds one Cold Mortar, after its research"),
			         Order.Find(EBxp::BTX_RusColdMortar) > Research && Order.FilterByPredicate([](const EBxp Type)
			         {
				         return Type == EBxp::BTX_RusColdMortar;
			         }).Num() == 1);
			TestTrue(TEXT("Every profile builds one air drop field, after its research"),
			         Order.Find(EBxp::BTX_RusAirDropField) > Research && Order.FilterByPredicate([](const EBxp Type)
			         {
				         return Type == EBxp::BTX_RusAirDropField;
			         }).Num() == 1);
			TestTrue(TEXT("Every profile builds one fuel depot, right after its refinery"),
			         Order.Find(EBxp::BTX_RusFuelDepot) == Refinery + 1 && Order.FilterByPredicate([](const EBxp Type)
			         {
				         return Type == EBxp::BTX_RusFuelDepot;
			         }).Num() == 1);
			if (Focus == ESkirmishBuildFocus::HeavyTankRoller || Personality == ESkirmishPersonality::Steamroller)
			{
				TestTrue(TEXT("Heavy production follows research"), Order.Find(EBxp::BTX_RusAssemblyYard) > Research);
			}
			if (Focus == ESkirmishBuildFocus::Turtle || Personality == ESkirmishPersonality::Defensive)
			{
				TestTrue(TEXT("Defensive profiles follow the barracks pair with a real DShK pit"),
				         Order.IsValidIndex(2) && Order[2] == EBxp::BTX_RusDShKPit);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishConstructionBudgetTest, "RTS.Skirmish.Construction.Budget", TestFlags)

bool FSkirmishConstructionBudgetTest::RunTest(const FString& Parameters)
{
	UEnemyStrategicAIComponent* Economy = NewObject<UEnemyStrategicAIComponent>();
	Economy->AddBuildingPoints(30);
	TestFalse(TEXT("Reject unaffordable cost"), Economy->TrySpendBuildingPoints(31));
	TestFalse(TEXT("Reject negative cost"), Economy->TrySpendBuildingPoints(-12));
	TestFalse(TEXT("Reject zero cost"), Economy->TrySpendBuildingPoints(0));
	TestEqual(TEXT("Failed transactions preserve the balance"), Economy->GetBuildingPoints(), 30);
	TestTrue(TEXT("Spend an affordable amount"), Economy->TrySpendBuildingPoints(12));
	TestEqual(TEXT("Only the purchase cost is deducted"), Economy->GetBuildingPoints(), 18);
	TestTrue(TEXT("Spend the exact balance"), Economy->TrySpendBuildingPoints(18));
	TestEqual(TEXT("An exact spend can empty the balance"), Economy->GetBuildingPoints(), 0);
	TestFalse(TEXT("Spent points cannot be spent twice"), Economy->TrySpendBuildingPoints(1));
	Economy->AddBuildingPoints(12);
	TestEqual(TEXT("New income can be spent after the balance reaches zero"), Economy->GetBuildingPoints(), 12);
	return true;
}

#endif
