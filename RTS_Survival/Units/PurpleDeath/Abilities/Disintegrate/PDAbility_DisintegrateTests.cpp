// Copyright (C) Bas Blokzijl - All rights reserved.
// Without a map: who may eat what, how much leaves the field, and what the plating does to the damage share.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "PDAbility_Disintegrate.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "UObject/UnrealType.h"

namespace PDAbilityDisintegrateTestsPrivate
{
	/** A field without an actor: what a map Blueprint would set, then an exact amount. */
	UResourceComponent* MakeField(const ERTSResourceType Type, const int32 Amount)
	{
		UResourceComponent* const Field = NewObject<UResourceComponent>();
		const FEnumProperty* const TypeProperty =
			FindFProperty<FEnumProperty>(UResourceComponent::StaticClass(), TEXT("ResourceType"));
		const FIntProperty* const CutProperty =
			FindFProperty<FIntProperty>(UResourceComponent::StaticClass(), TEXT("AmountPerHarvest"));
		if (not TypeProperty || not CutProperty)
		{
			return nullptr;
		}
		TypeProperty->GetUnderlyingProperty()->SetIntPropertyValue(
			TypeProperty->ContainerPtrToValuePtr<void>(Field), static_cast<int64>(Type));
		// A small cut: the cost has to leave in one go all the same.
		CutProperty->SetPropertyValue_InContainer(Field, 1);
		Field->SetExactAmount(Amount);
		return Field;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDAbilityDisintegrateTest, "RTS.PurpleDeath.Abilities.Disintegrate",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FPDAbilityDisintegrateTest::RunTest(const FString& Parameters)
{
	using namespace PDAbilityDisintegrateRules;
	using PDAbilityDisintegrateTestsPrivate::MakeField;
	const int32 Cost = GetMetalCost();
	TestEqual(TEXT("It costs 250 metal"), Cost, 250);

	TestTrue(TEXT("A field with just enough"), GetCanConsume(ERTSResourceType::Resource_Metal, Cost, false));
	TestFalse(TEXT("One short"), GetCanConsume(ERTSResourceType::Resource_Metal, Cost - 1, false));
	TestFalse(TEXT("Radixite is no metal"), GetCanConsume(ERTSResourceType::Resource_Radixite, Cost * 4, false));
	TestFalse(TEXT("A plated swarm takes no more"), GetCanConsume(ERTSResourceType::Resource_Metal, Cost * 4, true));

	UResourceComponent* const Metal = MakeField(ERTSResourceType::Resource_Metal, 600);
	UResourceComponent* const Poor = MakeField(ERTSResourceType::Resource_Metal, Cost - 1);
	UResourceComponent* const Radixite = MakeField(ERTSResourceType::Resource_Radixite, 600);
	if (not Metal || not Poor || not Radixite)
	{
		AddError(TEXT("UResourceComponent has no ResourceType or AmountPerHarvest any more"));
		return false;
	}
	TestEqual(TEXT("The cost leaves the field"), TakeMetal(*Metal), Cost);
	TestEqual(TEXT("and the rest stays"), Metal->GetTotalAmount(), 600 - Cost);
	TestEqual(TEXT("A poor field gives nothing"), TakeMetal(*Poor), 0);
	TestEqual(TEXT("and keeps what it has"), Poor->GetTotalAmount(), Cost - 1);
	TestEqual(TEXT("Radixite gives nothing"), TakeMetal(*Radixite), 0);

	constexpr float Exact = 0.001f;
	TestEqual(TEXT("A quarter less damage"), GetPlatedMultiplier(1.f), 0.75f, Exact);
	TestEqual(TEXT("On top of another reduction"), GetPlatedMultiplier(0.8f), 0.6f, Exact);
	TestEqual(TEXT("and it comes off again"), GetUnplatedMultiplier(GetPlatedMultiplier(0.8f)), 0.8f, Exact);

	TestTrue(TEXT("A wider field is reached from further"), GetRangeCm(200.f) > GetRangeCm(0.f));
	TestEqual(TEXT("but not without end"), GetRangeCm(100000.f), GetRangeCm(1000.f), Exact);

	const UPDAbilityDisintegrateBehaviour* const Plating = GetDefault<UPDAbilityDisintegrateBehaviour>();
	TestTrue(TEXT("The plating stays and does not stack"),
	         Plating->GetLifeTimeType() == EBehaviourLifeTime::Permanent
	         && Plating->GetStackRule() == EBehaviourStackRule::Exclusive);
	return true;
}

#endif
