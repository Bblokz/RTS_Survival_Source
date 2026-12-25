// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderFactBadges.h"

namespace WorldBuilderObjectFactsTestsPrivate
{
	using EFact = EWorldBuilderObjectFact;

	constexpr EFact AllTanks = EFact::CrushedByLight | EFact::CrushedByMedium | EFact::CrushedByHeavy;

	FString JoinIcons(const EFact Facts)
	{
		return FString::Join(WorldBuilderObjectFacts::GetBadgeIcons(Facts), TEXT(" "));
	}

	int32 CountLines(const FText& Text)
	{
		TArray<FString> Lines;
		Text.ToString().ParseIntoArrayLines(Lines);
		return Lines.Num();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectFactsBadgesTest, "RTS.WorldBuilder.ObjectFacts.Badges",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectFactsBadgesTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderObjectFactsTestsPrivate;
	TestEqual(TEXT("nothing"), JoinIcons(EFact::None), FString());
	TestEqual(TEXT("one tank for all classes"), JoinIcons(EFact::Destructible | AllTanks | EFact::GivesCover),
	          FString(TEXT("FactDestructible FactCrushLight FactCover")));
	TestEqual(TEXT("medium and heavy"), JoinIcons(EFact::CrushedByMedium | EFact::CrushedByHeavy), FString(TEXT("FactCrushMedium")));
	TestEqual(TEXT("heavy only"), JoinIcons(EFact::CrushedByHeavy | EFact::GivesCover), FString(TEXT("FactCrushHeavy FactCover")));
	TestEqual(TEXT("not crushed"), WorldBuilderObjectFacts::GetLightestCrusher(EFact::Destructible | EFact::GivesCover), EFact::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectFactsTextTest, "RTS.WorldBuilder.ObjectFacts.Text",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectFactsTextTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderObjectFactsTestsPrivate;
	const FText Name = FText::FromString(TEXT("House"));
	TestEqual(TEXT("without facts only the name"), WorldBuilderFactBadges::GetTip(Name, EFact::None).ToString(), Name.ToString());
	constexpr EFact Everything = EFact::Destructible | AllTanks | EFact::GivesCover;
	// The name, destructible, the tanks and the cover.
	constexpr int32 LinesOfEverything = 4;
	TestEqual(TEXT("a line for each fact"), CountLines(WorldBuilderFactBadges::GetTip(Name, Everything)), LinesOfEverything);
	const FString Light = WorldBuilderObjectFacts::GetText(AllTanks).ToString();
	const FString Medium = WorldBuilderObjectFacts::GetText(EFact::CrushedByMedium | EFact::CrushedByHeavy).ToString();
	const FString Heavy = WorldBuilderObjectFacts::GetText(EFact::CrushedByHeavy).ToString();
	TestTrue(TEXT("each class has its own words"), Light != Medium && Medium != Heavy && Light != Heavy);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectFactsSoundsTest, "RTS.WorldBuilder.ObjectFacts.Sounds",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectFactsSoundsTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderObjectFactsTestsPrivate;
	constexpr EFact Death = EFact::SoundWhenDestroyed | EFact::SoundWhenCrushed;
	const auto JoinSounds = [](const EFact Facts) { return FString::Join(WorldBuilderObjectFacts::GetSoundIcons(Facts), TEXT(" ")); };
	const auto GetWords = [](const EFact Facts) { return WorldBuilderObjectFacts::GetText(Facts).ToString(); };
	TestEqual(TEXT("silent"), JoinSounds(EFact::Destructible | AllTanks | EFact::GivesCover), FString());
	TestEqual(TEXT("continuous"), JoinSounds(EFact::SoundLoops), FString(TEXT("FactSoundLoop")));
	TestEqual(TEXT("destroyed"), JoinSounds(EFact::SoundWhenDestroyed), FString(TEXT("FactSoundDeath")));
	TestEqual(TEXT("crushed"), JoinSounds(EFact::SoundWhenCrushed), FString(TEXT("FactSoundDeath")));
	TestEqual(TEXT("both"), JoinSounds(EFact::SoundLoops | Death), FString(TEXT("FactSoundLoop FactSoundDeath")));
	TestEqual(TEXT("sounds stay out of the other row"), JoinIcons(EFact::SoundLoops | Death), FString());
	TestEqual(TEXT("continuous in words"), GetWords(EFact::SoundLoops), FString(TEXT("Continuous sound")));
	TestEqual(TEXT("destroyed in words"), GetWords(EFact::SoundWhenDestroyed), FString(TEXT("Sound when destroyed")));
	TestEqual(TEXT("crushed in words"), GetWords(EFact::SoundWhenCrushed), FString(TEXT("Sound when crushed")));
	TestEqual(TEXT("one line for both deaths"), GetWords(Death), FString(TEXT("Sound when destroyed or crushed")));
	TestTrue(TEXT("searches for sounds"), WorldBuilderObjectFacts::GetIsSoundSearch(TEXT("Sound"))
	         && WorldBuilderObjectFacts::GetIsSoundSearch(TEXT(" audio ")));
	TestFalse(TEXT("other searches"), WorldBuilderObjectFacts::GetIsSoundSearch(TEXT("tree"))
	          || WorldBuilderObjectFacts::GetIsSoundSearch(FString()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderObjectFactsCatalogTest, "RTS.WorldBuilder.ObjectFacts.Catalog",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderObjectFactsCatalogTest::RunTest(const FString& Parameters)
{
	using namespace WorldBuilderObjectFactsTestsPrivate;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("catalog"), Catalog))
	{
		return false;
	}
	int32 ObjectsWithFacts = 0;
	int32 ObjectsWithLoop = 0;
	int32 ObjectsWithDeathSound = 0;
	for (const FWorldBuilderCatalogEntry& Entry : Catalog->Entries)
	{
		const EFact Facts = Entry.GetFacts();
		const EFact Crushers = Facts & AllTanks;
		const bool bIsThreshold = Crushers == EFact::None || Crushers == EFact::CrushedByHeavy || Crushers == AllTanks
			|| Crushers == (EFact::CrushedByMedium | EFact::CrushedByHeavy);
		TestTrue(FString::Printf(TEXT("%s: heavier tanks crush it too"), *Entry.Id.ToString()), bIsThreshold);
		const bool bIsObject = Entry.GetPalette() == EWorldBuilderPalette::Objects;
		TestTrue(FString::Printf(TEXT("%s: only objects have facts"), *Entry.Id.ToString()), bIsObject || Facts == EFact::None);
		const bool bSoundsWhenCrushed = EnumHasAnyFlags(Facts, EFact::SoundWhenCrushed);
		TestTrue(FString::Printf(TEXT("%s: a tank sets off the sound of a crush"), *Entry.Id.ToString()),
		         not bSoundsWhenCrushed || Crushers != EFact::None);
		ObjectsWithFacts += Facts == EFact::None ? 0 : 1;
		ObjectsWithLoop += EnumHasAnyFlags(Facts, EFact::SoundLoops) ? 1 : 0;
		ObjectsWithDeathSound += EnumHasAnyFlags(Facts, EFact::SoundWhenDestroyed) ? 1 : 0;
	}
	TestTrue(TEXT("the catalog was made with facts"), ObjectsWithFacts > 0);
	TestTrue(TEXT("the catalog was made with sounds"), ObjectsWithLoop > 0 && ObjectsWithDeathSound > ObjectsWithLoop);
	return true;
}

#endif
