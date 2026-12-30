// Copyright (C) Bas Blokzijl - All rights reserved.
// The movement of the Nest and its cups, its tables and its Blueprint; none of it needs a map or a graphics card.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/Texture2D.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/PurpleDeath/Nest/PDNestComponent.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/UnitData/BuildingExpansionData.h"
#include "RTS_Survival/Units/Ragdoll/Tests/RagdollTestWorld.h"

namespace PDNestTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float Frame = 1.f / 60.f;
	const TCHAR* const NestClassPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/Nest/BP_PD_Nest.BP_PD_Nest_C");
	const TCHAR* const OffsetPath = TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/Nest/Textures/T_PD_Nest_Offset.T_PD_Nest_Offset");

	/** Slack is both the first row of the growth and the last of the hatch; tight is the last of the growth and the first of the hatch. */
	bool GetIsSameShape(const float One, const float Other)
	{
		constexpr float Near = 0.6f;
		const auto IsNear = [](const float Row, const int32 Wanted) { return FMath::Abs(Row - Wanted) <= Near; };
		return (IsNear(One, PDNestClips::HatchEndRow) && IsNear(Other, PDNestClips::RegrowStartRow))
			|| (IsNear(One, PDNestClips::RegrowEndRow) && IsNear(Other, PDNestClips::HatchStartRow));
	}

	/** Plays one state and counts the steps of the cup that the eye would see as a jump, in shape or in light. */
	int32 PlayCup(FPDNestCup& Cup, const EPDEggState State, const float Seconds, const float FromGrowth = 0.f)
	{
		int32 NumJumps = 0;
		for (float Time = 0.f; Time < Seconds; Time += Frame)
		{
			const float RowBefore = Cup.GetRow();
			const float LightBefore = Cup.GetLight();
			Cup.Advance(Frame, State, FMath::Min(FromGrowth + (1.f - FromGrowth) * Time / Seconds, 1.f));
			constexpr float MostRows = 1.01f;
			constexpr float MostLight = 0.05f;
			const bool bRowJoins = FMath::Abs(Cup.GetRow() - RowBefore) <= MostRows || GetIsSameShape(RowBefore, Cup.GetRow());
			// Purple that has died away becomes red that has not begun.
			const bool bLightJoins = FMath::Abs(Cup.GetLight() - LightBefore) <= MostLight || (LightBefore > 2.f - MostLight && Cup.GetLight() <= MostLight);
			NumJumps += bRowJoins && bLightJoins ? 0 : 1;
		}
		return NumJumps;
	}

	void Play(FPDNestMotion& Motion, const float Seconds)
	{
		const FPDNestMotionSettings Settings;
		for (float Time = 0.f; Time < Seconds; Time += Frame)
		{
			Motion.Advance(Frame, Settings);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDNestCupTest, "RTS.PurpleDeath.Nest.Cup", PDNestTestsPrivate::Flags)

bool FPDNestCupTest::RunTest(const FString& Parameters)
{
	using namespace PDNestTestsPrivate;
	constexpr float Whole = 1.f;
	FPDNestCup Cup;
	int32 NumJumps = PlayCup(Cup, EPDEggState::Growing, 5.f);
	NumJumps += PlayCup(Cup, EPDEggState::Ripe, 1.f);
	TestEqual("Ripe: tight", Cup.GetRow(), static_cast<float>(PDNestClips::RegrowEndRow));
	TestEqual("Ripe: purple", Cup.GetLight(), Whole);

	NumJumps += PlayCup(Cup, EPDEggState::Hatching, 2.9f);
	TestTrue("Hatched: slack", Cup.GetRow() > PDNestClips::HatchEndRow - 1.f);
	// The nest grows the next egg at once, while the purple light of the last one still dies away.
	NumJumps += PlayCup(Cup, EPDEggState::Growing, 5.f);
	TestTrue("The next one grows", Cup.GetLight() > 0.95f && Cup.GetLight() <= Whole);

	NumJumps += PlayCup(Cup, EPDEggState::Dying, 1.1f);
	NumJumps += PlayCup(Cup, EPDEggState::Empty, 2.f);
	TestEqual("Shot: slack", Cup.GetRow(), static_cast<float>(PDNestClips::RegrowStartRow));
	TestEqual("Shot: dark", Cup.GetLight(), 0.f);
	NumJumps += PlayCup(Cup, EPDEggState::Growing, 2.f);
	NumJumps += PlayCup(Cup, EPDEggState::Dying, 1.f);
	TestEqual("Nothing jumps", NumJumps, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDNestMotionTest, "RTS.PurpleDeath.Nest.Motion", PDNestTestsPrivate::Flags)

bool FPDNestMotionTest::RunTest(const FString& Parameters)
{
	using namespace PDNestTestsPrivate;
	FPDNestEggSway Sway;
	Sway.Idle = FVector(1.0, 0.0, 1.0);
	Sway.Swell = FVector(2.0, 0.0, 5.0);
	Sway.Cut = FVector(0.0, 0.0, -30.0);
	FPDNestMotion Motion;
	Motion.StartAt(0.3f);
	Play(Motion, 3.f);
	TestEqual("Connected: not cut", Motion.GetPose().Z, 0.0);
	TestTrue("The egg stays in its cup", Motion.GetEggOffset(Sway).Size() < 8.0);

	Motion.SetConnected(false);
	Play(Motion, 5.f);
	TestEqual("Cut off: last row", Motion.GetPose().Z, static_cast<double>(PDNestClips::CutRows));
	TestTrue("The egg sank with its cup", Motion.GetEggOffset(Sway).Equals(Sway.Cut, 0.01));
	TestFalse("It does not die of it", Motion.GetIsDead());

	Motion.SetConnected(true);
	Play(Motion, 4.f);
	TestEqual("It lives again", Motion.GetPose().Z, 0.0);

	Motion.StartDeath();
	Play(Motion, 7.f);
	TestTrue("It dies", Motion.GetIsDead());
	TestFalse("A dead one has no ground", Motion.GetIsConnected());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDNestTablesTest, "RTS.PurpleDeath.Nest.Tables", PDNestTestsPrivate::Flags)

bool FPDNestTablesTest::RunTest(const FString& Parameters)
{
	const ACPPGameState* const Tables = GetMutableDefault<ACPPGameState>();
	const FBxpData Data = Tables->GetPlayerBxpData(EBuildingExpansionType::BTX_PD_Nest, nullptr);
	TestTrue("It has health", Data.Health > 1000.f);
	TestTrue("It sees", Data.VisionRadius > 1000.f);
	TestEqual("It has a name", Global_GetBxpDisplayString(EBuildingExpansionType::BTX_PD_Nest), FString("Nest"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDNestBlueprintTest, "RTS.PurpleDeath.Nest.Blueprint", PDNestTestsPrivate::Flags)

bool FPDNestBlueprintTest::RunTest(const FString& Parameters)
{
	using namespace PDNestTestsPrivate;
	const UTexture2D* const Offsets = LoadObject<UTexture2D>(nullptr, OffsetPath);
	if (TestNotNull("It has movement", Offsets))
	{
		constexpr int32 SwellRows = 1;
		const int32 NumRows = PDNestClips::HatchEndRow + 1 + PDNestClips::CutRows + 1 + SwellRows;
		TestEqual("Rows", static_cast<int32>(Offsets->Source.GetSizeY()), NumRows);
		TestTrue("Never streamed, no levels, no colour curve", Offsets->NeverStream && Offsets->MipGenSettings == TMGS_NoMipmaps && not Offsets->SRGB);
	}
	UClass* const NestClass = LoadClass<ABuildingExpansion>(nullptr, NestClassPath);
	if (not TestNotNull("BP_PD_Nest loads as a building", NestClass))
	{
		return false;
	}
	const RagdollTestWorld::FRagdollTestWorld TestWorld;
	// Without its BeginPlay, which needs a player and a game state; the construction script makes the parts.
	ABuildingExpansion* const Building = TestWorld.World->SpawnActorDeferred<ABuildingExpansion>(NestClass, FTransform::Identity);
	if (not TestNotNull("It spawns", Building))
	{
		return false;
	}
	Building->ExecuteConstruction(FTransform::Identity, nullptr, nullptr, true);
	UPDNestComponent* const Nest = Building->FindComponentByClass<UPDNestComponent>();
	if (not TestNotNull("It has the nest", Nest))
	{
		return false;
	}
	TestTrue("Every sound is set", Nest->GetHasEverySound());
	TestTrue("It leaves a husk", Nest->GetHasHusk());
	TestEqual("One mesh moves", Nest->FindParts(), 1);
	TestEqual("Two eggs", Nest->GetNumEggs(), UPDNestComponent::NumCups);
	TestEqual("Both ripe before play", Nest->GetNumRipeEggs(), UPDNestComponent::NumCups);
	TestEqual("Every egg goes with its cup", Nest->GetEggSways().Num(), UPDNestComponent::NumCups);
	for (const FPDNestEggSway& Sway : Nest->GetEggSways())
	{
		TestTrue("It sinks when cut off", Sway.Cut.Z < -10.0 && Sway.Delay > 0.f);
	}
	TInlineComponentArray<UPDEggComponent*> Eggs(Building);
	for (const UPDEggComponent* const Egg : Eggs)
	{
		TestTrue("The egg lies in a cup", Egg->GetRelativeLocation().Z > 150.0 && Egg->GetRelativeLocation().Size2D() < 150.0);
		TestNotNull("And has a mesh", Egg->GetStaticMesh().Get());
	}
	Building->Destroy();
	return true;
}

#endif
