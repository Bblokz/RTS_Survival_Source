// Copyright (C) Bas Blokzijl - All rights reserved.
// Tests without a map: a unit no Spore Fog hides is seen exactly as before, and a hidden one only by its own side.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowType.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDFogCoverComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitNumbers.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDFogHidingTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr int32 Human = 1;
	constexpr int32 Enemy = 2;
	constexpr float InSight = 1.f;
	constexpr int32 NumMasks = 256;

	struct FTestWorld
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
		~FTestWorld()
		{
			if (World != nullptr)
			{
				World->DestroyWorld(false);
			}
		}
	};

	struct FUnit
	{
		AActor* Actor = nullptr;
		UFowComp* Fow = nullptr;
		UPDFogCoverComponent* Cover = nullptr;
	};

	FUnit MakeUnit(UWorld& World, const uint8 Player, const EFowBehaviour Behaviour)
	{
		FUnit Unit;
		Unit.Actor = World.SpawnActor<AActor>();
		URTSComponent* const RTS = NewObject<URTSComponent>(Unit.Actor);
		// The setter also moves the unit in the lists of a game state, which this world does not have.
		CastFieldChecked<FByteProperty>(URTSComponent::StaticClass()->FindPropertyByName(TEXT("OwningPlayer")))
			->SetPropertyValue_InContainer(RTS, Player);
		Unit.Actor->AddOwnedComponent(RTS);
		Unit.Fow = NewObject<UFowComp>(Unit.Actor);
		Unit.Actor->AddOwnedComponent(Unit.Fow);
		Unit.Fow->SetVisionOwner(Player);
		// The delayed start only remembers the behaviour here: no timer runs in this world.
		Unit.Fow->StartFow(Behaviour);
		Unit.Cover = NewObject<UPDFogCoverComponent>(Unit.Actor);
		Unit.Actor->AddOwnedComponent(Unit.Cover);
		return Unit;
	}

	bool GetIsSeenBy(const FUnit& Unit, const int32 Viewer)
	{
		return RTSFunctionLibrary::RTSIsVisibleTarget(Unit.Actor, Viewer);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDFogUnsetTest, "RTS.PurpleDeath.Units.FogHiding.Unset", PDFogHidingTestsPrivate::Flags)

bool FPDFogUnsetTest::RunTest(const FString& Parameters)
{
	using namespace PDFogHidingTestsPrivate;
	using namespace DeveloperSettings::GamePlay::FoW;
	FTestWorld Scope;
	// The rules as they were before anything could hide a unit, once with the component never used and once with
	// somebody else hidden and this one's own hiding over.
	for (const bool bUsedBefore : {false, true})
	{
		for (const EFowBehaviour Behaviour : {EFowBehaviour::Fow_Active, EFowBehaviour::Fow_Passive, EFowBehaviour::Fow_PassiveEnemyVision})
		{
			const bool bIsActive = Behaviour == EFowBehaviour::Fow_Active;
			const FUnit Unit = MakeUnit(*Scope.World, bIsActive ? Human : Enemy, Behaviour);
			if (bUsedBefore)
			{
				MakeUnit(*Scope.World, Enemy, Behaviour).Cover->HideNow();
				Unit.Fow->SetHiddenFromHostilesUntil(0.0);
			}
			for (int32 Mask = 0; Mask < NumMasks; ++Mask)
			{
				TestEqual(TEXT("Same bits"), static_cast<int32>(UFowComp::GetMaskThroughHiding(*Unit.Actor, static_cast<uint8>(Mask))), Mask);
			}
			for (const float Fog : {1.f, 0.f, 0.05f, 0.1f, 0.15f, 0.19f, 0.2f, 0.5f, 0.f, 1.f})
			{
				Unit.Fow->OnFowVisibilityUpdated(Fog);
				const FString At = FString::Printf(TEXT(" behaviour=%d fog=%.2f used=%d"), static_cast<int32>(Behaviour), Fog, bUsedBefore);
				const bool bIsHidden = not bIsActive && Fog < VisibleEnoughToRevealEnemy;
				TestEqual(TEXT("Hidden") + At, Unit.Actor->IsHidden(), bIsHidden);
				TestEqual(TEXT("Mark of the fog") + At, Unit.Actor->Tags.Contains(TagUnitHiddenByFog), bIsHidden);
				TestEqual(TEXT("In enemy vision") + At, Unit.Actor->Tags.Contains(TagUnitInEnemyVision),
				          bIsActive && Fog >= VisibleEnoughToRevealPlayer);
				TestEqual(TEXT("Icon") + At, Unit.Fow->GetMiniMapRuntimeState().bM_ShouldDrawMiniMapIcon, not bIsHidden);
				TestEqual(TEXT("Seen by player 1") + At, GetIsSeenBy(Unit, Human), not bIsHidden);
				TestEqual(TEXT("Seen by the AI") + At, GetIsSeenBy(Unit, Enemy), not bIsActive || Fog >= VisibleEnoughToRevealPlayer);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDFogHiddenTest, "RTS.PurpleDeath.Units.FogHiding.Hidden", PDFogHidingTestsPrivate::Flags)

bool FPDFogHiddenTest::RunTest(const FString& Parameters)
{
	using namespace PDFogHidingTestsPrivate;
	FTestWorld Scope;
	const FUnit Mine = MakeUnit(*Scope.World, Human, EFowBehaviour::Fow_Active);
	const FUnit Theirs = MakeUnit(*Scope.World, Enemy, EFowBehaviour::Fow_PassiveEnemyVision);
	USelectionComponent* const Selection = NewObject<USelectionComponent>(Mine.Actor);
	const auto Look = [&]()
	{
		Mine.Fow->OnFowVisibilityUpdated(InSight);
		Theirs.Fow->OnFowVisibilityUpdated(InSight);
	};
	Look();
	TestTrue(TEXT("Both seen without a fog"), GetIsSeenBy(Mine, Enemy) && GetIsSeenBy(Theirs, Human));

	Mine.Cover->HideNow();
	Theirs.Cover->HideNow();
	Look();
	TestFalse(TEXT("The enemy loses mine"), GetIsSeenBy(Mine, Enemy));
	TestTrue(TEXT("I keep mine"), GetIsSeenBy(Mine, Human));
	TestFalse(TEXT("Mine stays on my screen"), Mine.Actor->IsHidden());
	TestTrue(TEXT("Mine keeps its icon"), Mine.Fow->GetMiniMapRuntimeState().bM_ShouldDrawMiniMapIcon);
	TestTrue(TEXT("Mine can be selected"), Selection->GetCanBeSelected());
	TestFalse(TEXT("I lose theirs"), GetIsSeenBy(Theirs, Human));
	TestTrue(TEXT("They keep theirs"), GetIsSeenBy(Theirs, Enemy));
	TestFalse(TEXT("Theirs has no icon"), Theirs.Fow->GetMiniMapRuntimeState().bM_ShouldDrawMiniMapIcon);
	for (int32 Mask = 0; Mask < NumMasks; ++Mask)
	{
		const uint8 SeenBy = static_cast<uint8>(Mask);
		TestEqual(TEXT("Only its own side"), UFowComp::GetMaskThroughHiding(*Theirs.Actor, SeenBy),
		          static_cast<uint8>(SeenBy & FRTSPlayers::GetFriendlyMask(Enemy)));
	}

	// An ally of player 1 in player 1's fog stays on the screen.
	const FUnit Friend = MakeUnit(*Scope.World, Human, EFowBehaviour::Fow_Passive);
	Friend.Cover->HideNow();
	Friend.Fow->OnFowVisibilityUpdated(InSight);
	TestTrue(TEXT("Allies stay seen"), GetIsSeenBy(Friend, Human));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDFogTimesTest, "RTS.PurpleDeath.Units.FogHiding.Times", PDFogHidingTestsPrivate::Flags)

bool FPDFogTimesTest::RunTest(const FString& Parameters)
{
	using namespace PDFogHidingTestsPrivate;
	using namespace PDUnitNumbers::SporeFog;
	FTestWorld Scope;
	const FUnit Unit = MakeUnit(*Scope.World, Enemy, EFowBehaviour::Fow_PassiveEnemyVision);
	const auto IsSeenAt = [&](const double Seconds)
	{
		Scope.World->TimeSeconds = Seconds;
		Unit.Fow->OnFowVisibilityUpdated(InSight);
		return GetIsSeenBy(Unit, Human);
	};
	constexpr double Start = 10.0;
	constexpr double Moment = 0.05;

	// Two fogs, the second half a second later. The first one dies: the second still hides.
	Scope.World->TimeSeconds = Start;
	Unit.Cover->HideNow();
	const double Second = Start + 0.5;
	Scope.World->TimeSeconds = Second;
	Unit.Cover->HideNow();
	TestFalse(TEXT("Hidden after the first fog's time is over"), IsSeenAt(Start + HideSeconds + Moment));
	TestTrue(TEXT("Seen when no fog renews it"), IsSeenAt(Second + HideSeconds + Moment));

	// Fires in a living fog, which goes on covering it.
	double Shot = 30.0;
	Scope.World->TimeSeconds = Shot;
	Unit.Cover->HideNow();
	TestFalse(TEXT("Hidden before its shot"), IsSeenAt(Shot));
	Unit.Cover->GiveAway();
	TestTrue(TEXT("Seen at once"), IsSeenAt(Shot));
	for (double Later = Moment; Later < SeenAfterShotSeconds; Later += 0.5)
	{
		Scope.World->TimeSeconds = Shot + Later;
		Unit.Cover->HideNow();
		TestTrue(TEXT("Seen for some seconds"), IsSeenAt(Shot + Later));
	}
	Scope.World->TimeSeconds = Shot + SeenAfterShotSeconds + Moment;
	Unit.Cover->HideNow();
	TestFalse(TEXT("Hidden again when it is silent"), IsSeenAt(Shot + SeenAfterShotSeconds + Moment));

	// The fog dies in the second of the shot, before it or after it: seen at once and for good.
	for (const bool bCoveredAfterShot : {false, true})
	{
		Shot += 20.0;
		Scope.World->TimeSeconds = Shot;
		Unit.Cover->HideNow();
		TestFalse(TEXT("Hidden before its last fog dies"), IsSeenAt(Shot));
		Unit.Cover->GiveAway();
		if (bCoveredAfterShot)
		{
			Unit.Cover->HideNow();
		}
		for (double Later = 0.0; Later < 2.0 * (SeenAfterShotSeconds + HideSeconds); Later += 0.25)
		{
			TestTrue(TEXT("Stays seen without a fog"), IsSeenAt(Shot + Later));
		}
	}
	return true;
}

#endif
