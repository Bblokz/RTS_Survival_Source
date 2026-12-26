// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on what only tells the player something: the pictures of the lists and the chapters of the tutorials.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/PackageName.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderObjectFacts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderGroupTexts.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderTutorial.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderValueLook.h"

namespace WorldBuilderAttack13TutorialPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	TArray<FWorldBuilderTutorialChapter> ListChapters()
	{
		TArray<FWorldBuilderTutorialChapter> Chapters = WorldBuilderTutorials::MakeForEditor();
		Chapters.Append(WorldBuilderTutorials::MakeForTriggers());
		return Chapters;
	}

	/** @return The name of every picture that a table of the editor asks for. */
	TSet<FString> ListPictures()
	{
		TSet<FString> Names;
		for (const FWorldBuilderStatementInfo& Kind : WorldBuilderStatements::GetAll())
		{
			Names.Add(Kind.Icon);
		}
		for (const FWorldBuilderTutorialChapter& Chapter : ListChapters())
		{
			for (const FWorldBuilderTutorialEntry& Entry : Chapter.Entries)
			{
				Names.Add(Entry.Icon);
			}
		}
		for (int32 Type = 0; Type < static_cast<int32>(EWorldBuilderGroupType::Count); ++Type)
		{
			Names.Add(WorldBuilderGroupTexts::GetIcon(static_cast<EWorldBuilderGroupType>(Type)));
		}
		for (const bool bIsPlace : {false, true})
		{
			Names.Add(WorldBuilderValueLook::GetIcon(WorldBuilderFields::Cause, bIsPlace));
			Names.Add(WorldBuilderValueLook::GetIcon(WorldBuilderFields::Attacker, bIsPlace));
		}
		for (int32 Facts = 0; Facts <= MAX_uint8; ++Facts)
		{
			for (const TCHAR* const Icon : WorldBuilderObjectFacts::GetBadgeIcons(static_cast<EWorldBuilderObjectFact>(Facts)))
			{
				Names.Add(Icon);
			}
			for (const TCHAR* const Icon : WorldBuilderObjectFacts::GetSoundIcons(static_cast<EWorldBuilderObjectFact>(Facts)))
			{
				Names.Add(Icon);
			}
		}
		// Some rows have none on purpose.
		Names.Remove(FString());
		return Names;
	}
}

/** A picture with a wrong name in one of the tables is an empty square in the list, the picker or the tutorial. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13PicturesTest, "RTS.WorldBuilder.Attack13.EveryPictureOfTheTablesExists",
	WorldBuilderAttack13TutorialPrivate::Flags)

bool FWorldBuilderAttack13PicturesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13TutorialPrivate;
	const TSet<FString> Names = ListPictures();
	constexpr int32 LeastPictures = 20;
	TestTrue(FString::Printf(TEXT("There are pictures to look for: %d"), Names.Num()), Names.Num() > LeastPictures);
	for (const FString& Name : Names)
	{
		TestTrue(FString::Printf(TEXT("There is a picture T_WB_%s"), *Name),
		         FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/RTS_Survival/WorldBuilder/EditorIcons/T_WB_%s"), *Name)));
	}
	return true;
}

/** The tutorial opens at the tool in the player's hand. A tool without a chapter would show the page about something else. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13ChaptersTest, "RTS.WorldBuilder.Attack13.EveryToolHasItsChapter",
	WorldBuilderAttack13TutorialPrivate::Flags)

bool FWorldBuilderAttack13ChaptersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13TutorialPrivate;
	const TArray<FWorldBuilderTutorialChapter> Chapters = WorldBuilderTutorials::MakeForEditor();
	for (int32 Type = 0; Type < static_cast<int32>(EWorldBuilderMapType::Count); ++Type)
	{
		for (const EWorldBuilderTool Tool : WorldBuilderTools::Get(static_cast<EWorldBuilderMapType>(Type)))
		{
			const int32 Found = WorldBuilderTutorials::FindChapter(Chapters, Tool);
			const bool bIsRight = Chapters.IsValidIndex(Found) && Chapters[Found].Tool == TOptional<EWorldBuilderTool>(Tool);
			TestTrue(FString::Printf(TEXT("Tool %d of map type %d opens its own chapter"), static_cast<int32>(Tool), Type), bIsRight);
		}
	}
	for (const FWorldBuilderTutorialChapter& Chapter : ListChapters())
	{
		const bool bHasEmpty = Chapter.Entries.IsEmpty() || Chapter.Entries.ContainsByPredicate([](const FWorldBuilderTutorialEntry& Entry)
		{
			return Entry.Name.IsEmpty() || Entry.Text.IsEmpty();
		});
		TestFalse(FString::Printf(TEXT("The chapter \"%s\" has an empty part"), *Chapter.Title.ToString()), Chapter.Title.IsEmpty() || bHasEmpty);
	}
	return true;
}

#endif
