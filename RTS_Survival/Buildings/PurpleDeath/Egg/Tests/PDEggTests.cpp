// Copyright (C) Bas Blokzijl - All rights reserved.
// The clock of the egg, the steps of its life and its assets; none of it needs a map or a graphics card.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstance.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Buildings/PurpleDeath/Egg/PDEggComponent.h"
#include "RTS_Survival/Buildings/PurpleDeath/Egg/PDEggClock.h"
#include "RTS_Survival/Units/Ragdoll/Tests/RagdollTestWorld.h"

namespace PDEggTestsPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	constexpr float Frame = 1.f / 60.f;
	constexpr float SmallTime = 0.05f;
	constexpr int32 NumVertices = 2204;

	void Run(UWorld& World, const float Seconds)
	{
		const int32 NumFrames = FMath::CeilToInt(Seconds / Frame);
		for (int32 Index = 0; Index < NumFrames; ++Index)
		{
			// The timers run once per engine frame.
			++GFrameCounter;
			World.Tick(LEVELTICK_All, Frame);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDEggClockTest, "RTS.PurpleDeath.Egg.Clock", PDEggTestsPrivate::Flags)

bool FPDEggClockTest::RunTest(const FString& Parameters)
{
	constexpr float Now = 100.f;
	FPDEggClock Clock;
	Clock.Play(PDEggClips::Regrow, Now, PDEggClips::Regrow.GetSeconds() / 25.f);
	TestEqual("Growing starts at the first row", Clock.GetRow(Now), 0.f, KINDA_SMALL_NUMBER);
	TestEqual("Growing is half way after half the time", Clock.GetRow(Now + 12.5f), 29.5f, 0.01f);
	TestEqual("Growing ends on its last row and stays", Clock.GetRow(Now + 60.f), 59.f, KINDA_SMALL_NUMBER);

	Clock.Play(PDEggClips::Idle, Now);
	const float LoopSeconds = PDEggClips::Idle.GetSeconds();
	TestEqual("The idle clip lasts four seconds", LoopSeconds, 4.f, KINDA_SMALL_NUMBER);
	TestEqual("The idle clip comes round", Clock.GetRow(Now + LoopSeconds * 2.f + 1.f), Clock.GetRow(Now + 1.f), 0.01f);
	for (float Time = Now; Time < Now + 9.f; Time += PDEggTestsPrivate::Frame)
	{
		const float Row = Clock.GetRow(Time);
		if (Row < 60.f || Row > 139.f)
		{
			AddError(FString::Printf(TEXT("The idle clip leaves its rows: %.2f"), Row));
			break;
		}
	}

	const float Cut = Now + 1.3f;
	const float RowAtCut = Clock.GetRow(Cut);
	Clock.Play(PDEggClips::Hatch, Cut);
	TestEqual("A new clip starts from the shape at that moment", Clock.GetFromRow(), RowAtCut, KINDA_SMALL_NUMBER);
	TestEqual("The hatch starts at its first row", Clock.GetRow(Cut), 140.f, KINDA_SMALL_NUMBER);
	TestEqual("The hatch ends on its last row", Clock.GetRow(Cut + 10.f), 197.f, KINDA_SMALL_NUMBER);

	Clock.Freeze(30.25f, Cut);
	TestEqual("A frozen egg stays", Clock.GetRow(Cut + 50.f), 30.25f, KINDA_SMALL_NUMBER);
	TestEqual("The shader knows it by a rate of 0", Clock.GetClipValues().W, 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDEggLifeTest, "RTS.PurpleDeath.Egg.Life", PDEggTestsPrivate::Flags)

bool FPDEggLifeTest::RunTest(const FString& Parameters)
{
	using namespace PDEggTestsPrivate;
	const RagdollTestWorld::FRagdollTestWorld TestWorld;
	AActor* const Nest = TestWorld.World->SpawnActor<AActor>();
	UPDEggComponent* const Egg = NewObject<UPDEggComponent>(Nest);
	Nest->SetRootComponent(Egg);
	int32 NumOpened = 0;
	TArray<EPDEggState> States;
	Egg->OnOpenedNative.AddLambda([&NumOpened](UPDEggComponent*) { ++NumOpened; });
	Egg->OnStateChangedNative.AddLambda([&States](UPDEggComponent*, const EPDEggState State) { States.Add(State); });
	Egg->RegisterComponent();
	TestTrue("It starts ripe", Egg->GetEggState() == EPDEggState::Ripe);

	Egg->SetEmpty();
	TestTrue("An empty cup shows nothing", Egg->bHiddenInGame);
	TestFalse("An empty cup hatches nothing", Egg->Hatch());

	Egg->StartGrowing(4.f);
	TestFalse("A growing egg is seen", Egg->bHiddenInGame);
	TestFalse("A growing egg cannot hatch", Egg->Hatch());
	Run(*TestWorld.World, 2.f);
	TestEqual("Half grown after half the time", Egg->GetGrowth(), 0.5f, SmallTime);

	Egg->PauseGrowing();
	Run(*TestWorld.World, 3.f);
	TestEqual("A paused egg does not grow", Egg->GetGrowth(), 0.5f, SmallTime);
	TestTrue("A paused egg is still growing", Egg->GetEggState() == EPDEggState::Growing);
	Egg->ResumeGrowing();
	Run(*TestWorld.World, 1.f);
	TestEqual("It goes on where it was", Egg->GetGrowth(), 0.75f, SmallTime);
	Run(*TestWorld.World, 1.2f);
	TestTrue("It is ripe by itself", Egg->GetEggState() == EPDEggState::Ripe);
	TestEqual("A ripe egg has grown", Egg->GetGrowth(), 1.f);

	TestTrue("A ripe egg hatches", Egg->Hatch());
	TestFalse("It hatches once", Egg->Hatch());
	Run(*TestWorld.World, UPDEggComponent::OpenSeconds - 0.1f);
	TestEqual("The skin has not torn yet", NumOpened, 0);
	Run(*TestWorld.World, 0.2f);
	TestEqual("The skin tears once", NumOpened, 1);
	Run(*TestWorld.World, 2.f);
	TestTrue("The cup is empty after it", Egg->GetEggState() == EPDEggState::Empty);

	// An egg that is shot while it hatches lets nothing out.
	Egg->SetRipe();
	Egg->Hatch();
	Run(*TestWorld.World, 0.5f);
	Egg->Kill();
	Run(*TestWorld.World, 3.f);
	TestEqual("A killed egg lets nothing out", NumOpened, 1);
	TestTrue("A killed egg leaves an empty cup", Egg->GetEggState() == EPDEggState::Empty);

	Egg->StartGrowing(0.f);
	TestTrue("No time to grow means ripe at once", Egg->GetEggState() == EPDEggState::Ripe);
	const TArray<EPDEggState> Expected = {EPDEggState::Empty, EPDEggState::Growing, EPDEggState::Ripe, EPDEggState::Hatching,
		EPDEggState::Empty, EPDEggState::Ripe, EPDEggState::Hatching, EPDEggState::Dying, EPDEggState::Empty, EPDEggState::Ripe};
	TestTrue("Every step is told once and in order", States == Expected);
	Nest->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPDEggAssetsTest, "RTS.PurpleDeath.Egg.Assets", PDEggTestsPrivate::Flags)

bool FPDEggAssetsTest::RunTest(const FString& Parameters)
{
	using namespace PDEggTestsPrivate;
	const UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, UPDEggComponent::MeshPath);
	if (not TestNotNull("The egg has a mesh", Mesh))
	{
		return false;
	}
	// One more vertex would mean that Unreal has split one, and then the column no longer fits the textures by itself.
	TestEqual("Vertices", Mesh->GetNumVertices(0), NumVertices);
	const TCHAR* const Names[] = {TEXT("MI_PD_Egg"), TEXT("MI_PD_Egg_HeartA"), TEXT("MI_PD_Egg_HeartB"), TEXT("MI_PD_Egg_HeartC")};
	for (const TCHAR* const Name : Names)
	{
		const FString Path = FString::Printf(TEXT("/Game/RTS_Survival/Buildings/PurpleDeath/Egg/Materials/%s.%s"), Name, Name);
		const UMaterialInstance* const Skin = LoadObject<UMaterialInstance>(nullptr, *Path);
		if (not TestNotNull(Path, Skin))
		{
			continue;
		}
		for (const TCHAR* const Slot : {TEXT("OffsetTexture"), TEXT("NormalTexture")})
		{
			UTexture* Texture = nullptr;
			Skin->GetTextureParameterValue(FMaterialParameterInfo(Slot), Texture);
			const UTexture2D* const Data = Cast<UTexture2D>(Texture);
			if (TestNotNull(FString(Slot), Data))
			{
				TestEqual("Columns", static_cast<int32>(Data->Source.GetSizeX()), NumVertices);
				TestEqual("Rows", static_cast<int32>(Data->Source.GetSizeY()), PDEggClips::NumRows);
				TestTrue("Never streamed, no levels, no colour curve",
				         Data->NeverStream && Data->MipGenSettings == TMGS_NoMipmaps && not Data->SRGB);
			}
		}
	}
	return true;
}

#endif
