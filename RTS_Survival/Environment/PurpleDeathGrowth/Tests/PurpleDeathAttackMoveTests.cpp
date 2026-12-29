// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/Build.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathAttackMoves.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "UObject/StrongObjectPtr.h"

/** @brief A unit that is nothing but its queue of orders. */
class FPurpleDeathOrdersOnlyUnit final : public ICommands
{
public:
	FPurpleDeathOrdersOnlyUnit()
	{
		M_Queue.Reset(NewObject<UCommandData>());
		M_Queue->InitCommandData(this);
		M_Queue->SetPlayerResourceManger(NewObject<UPlayerResourceManager>());
		FUnitAbilityEntry MoveEntry;
		MoveEntry.AbilityId = EAbilityID::IdMove;
		FUnitAbilityEntry AttackEntry;
		AttackEntry.AbilityId = EAbilityID::IdAttack;
		M_Queue->SetAbilities({MoveEntry, AttackEntry, FUnitAbilityEntry()});
	}

	virtual FVector GetOwnerLocation() const override { return FVector::ZeroVector; }
	virtual AActor* GetOwnerActor() override { return nullptr; }
	virtual FString GetOwnerName() const override { return TEXT("PurpleDeathOrdersOnlyUnit"); }
	virtual UCommandData* GetIsValidCommandData() override { return M_Queue.Get(); }

protected:
	virtual void ExecuteMoveCommand(const FVector MoveToLocation) override {}
	virtual void TerminateMoveCommand() override {}
	virtual void ExecuteAttackCommand(AActor* TargetActor) override {}
	virtual void SetUnitToIdleSpecificLogic() override {}
	virtual void StopBehaviourTree() override {}
	virtual void StopMovement() override {}

private:
	TStrongObjectPtr<UCommandData> M_Queue;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathHandBackTest, "RTS.PurpleDeath.Spines.AttackMoveLeavesNest",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurpleDeathHandBackTest::RunTest(const FString& Parameters)
{
	const FVector Goal(1000.f, 0.f, 0.f);
	FPurpleDeathAttackMoves Moves;

	FPurpleDeathOrdersOnlyUnit Marching;
	TestEqual(TEXT("the attack move is accepted"), Marching.AttackMoveToLocation(Goal, true, FRotator::ZeroRotator),
	          ECommandQueueError::NoError);
	using EOrders = EPurpleDeathOrders;
	TestTrue(TEXT("an attack move chooses its own targets"), FPurpleDeathAttackMoves::GetOrders(Marching) == EOrders::Busy);
	TestFalse(TEXT("a unit that still drives has no fight to end"), Moves.HandBack(Marching, true, 10.f));
	(void)Marching.AttackActorBeforeActiveCommand(nullptr);
	TestEqual(TEXT("it fights on its way"), Marching.GetActiveCommandID(), EAbilityID::IdAttack);
	TestTrue(TEXT("also while it fights"), FPurpleDeathAttackMoves::GetOrders(Marching) == EOrders::Busy);
	TestFalse(TEXT("one that shoots a root keeps it"), Moves.HandBack(Marching, false, 10.f));
	TestEqual(TEXT("and still fights"), Marching.GetActiveCommandID(), EAbilityID::IdAttack);
	TestTrue(TEXT("one that shoots the nest is handed back"), Moves.HandBack(Marching, true, 10.f));
	TestTrue(TEXT("its attack move goes on"), Marching.GetIsValidCommandData()->GetIsActiveCommandAttackMove());

	(void)Marching.AttackActorBeforeActiveCommand(nullptr);
	TestFalse(TEXT("not again at the next look"), Moves.HandBack(Marching, true, 10.5f));
	TestFalse(TEXT("nor just before three seconds"), Moves.HandBack(Marching, true, 12.9f));
	TestTrue(TEXT("again after three seconds"), Moves.HandBack(Marching, true, 13.1f));

	// The same step for a free spine that hides again: the gun is on it, and one look later it lets go.
	(void)Marching.AttackActorBeforeActiveCommand(nullptr);
	TestTrue(TEXT("one that shoots a hidden spine is handed back"), Moves.HandBack(Marching, true, 17.f));
	TestTrue(TEXT("and its attack move still goes on"), Marching.GetIsValidCommandData()->GetIsActiveCommandAttackMove());

	// A gun between two targets is not idle.
	const FObjectKey Gun(Marching.GetIsValidCommandData());
	TestTrue(TEXT("a gun with a target is busy"), Moves.GetIsBusy(Gun, true, 30.f));
	TestTrue(TEXT("also in the pause after it"), Moves.GetIsBusy(Gun, false, 30.25f) && Moves.GetIsBusy(Gun, false, 31.f));
	TestTrue(TEXT("a new target ends the pause"), Moves.GetIsBusy(Gun, true, 31.1f) && Moves.GetIsBusy(Gun, false, 31.35f));
	TestTrue(TEXT("not a second yet"), Moves.GetIsBusy(Gun, false, 32.f));
	TestFalse(TEXT("after a second without one it is idle"), Moves.GetIsBusy(Gun, false, 32.4f));
	TestTrue(TEXT("one that was away begins anew"), Moves.GetIsBusy(Gun, false, 50.f));

	FPurpleDeathOrdersOnlyUnit Ordered;
	TestTrue(TEXT("no order yet"), FPurpleDeathAttackMoves::GetOrders(Ordered) == EOrders::None);
	TestEqual(TEXT("the direct order is accepted"), Ordered.AttackActor(nullptr, true), ECommandQueueError::NoError);
	TestTrue(TEXT("it attacks what was named"), FPurpleDeathAttackMoves::GetOrders(Ordered) == EOrders::Attacks);
	TestFalse(TEXT("a direct order on the nest or on a hidden spine goes on"), Moves.HandBack(Ordered, true, 20.f));
	TestEqual(TEXT("it still attacks"), Ordered.GetActiveCommandID(), EAbilityID::IdAttack);
	return true;
}

#endif
