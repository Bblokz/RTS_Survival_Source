// Copyright (C) Bas Blokzijl - All rights reserved.

// The step of the automatic builder test for the badges on the pictures of the objects.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"

namespace WorldBuilderEditorBadgeStepsPrivate
{
	constexpr int32 BadgeColumnExtra = 4;

	/** Known from the Blueprints: a fir falls to heavy tanks only, a wheat field to all and it hides nobody. */
	struct FKnownObject
	{
		const TCHAR* Id;
		EWorldBuilderObjectFact Facts;
	};

	constexpr EWorldBuilderObjectFact DeathSounds =
		EWorldBuilderObjectFact::SoundWhenDestroyed | EWorldBuilderObjectFact::SoundWhenCrushed;

	const FKnownObject KnownObjects[] = {
		{
			TEXT("fir"),
			EWorldBuilderObjectFact::Destructible | EWorldBuilderObjectFact::CrushedByHeavy | EWorldBuilderObjectFact::GivesCover
			| DeathSounds
		},
		{
			TEXT("wheat_field"),
			EWorldBuilderObjectFact::Destructible | EWorldBuilderObjectFact::CrushedByLight | EWorldBuilderObjectFact::CrushedByMedium
			| EWorldBuilderObjectFact::CrushedByHeavy | DeathSounds
		},
		{
			TEXT("radixite_crystal_fast"),
			EWorldBuilderObjectFact::Destructible | EWorldBuilderObjectFact::GivesCover | EWorldBuilderObjectFact::SoundLoops
			| EWorldBuilderObjectFact::SoundWhenDestroyed
		},
		{TEXT("shrub_1"), EWorldBuilderObjectFact::None}
	};
}

void UWorldBuilderEditorTestSubsystem::StepBadges()
{
	using namespace WorldBuilderEditorBadgeStepsPrivate;
	for (const FKnownObject& Known : KnownObjects)
	{
		const FWorldBuilderCatalogEntry* const Entry = M_Editor->GetCatalog()->FindEntry(Known.Id);
		Check(Entry && Entry->GetFacts() == Known.Facts, FString::Printf(TEXT("badges_of_%s"), Known.Id),
		      FString::FromInt(Entry ? Entry->ObjectFacts : INDEX_NONE));
	}
	int32 OthersWithFacts = 0;
	for (const FWorldBuilderCatalogEntry& Entry : M_Editor->GetCatalog()->Entries)
	{
		OthersWithFacts += Entry.GetPalette() != EWorldBuilderPalette::Objects && Entry.ObjectFacts != 0 ? 1 : 0;
	}
	Check(OthersWithFacts == 0, TEXT("only_objects_have_badges"), FString::FromInt(OthersWithFacts));
	M_Widget->SetColumnExtra(BadgeColumnExtra);
	// Twelve objects with these letters show every badge and nearly every combination of them.
	M_Widget->SearchObjects(TEXT("oo"));
}

void UWorldBuilderEditorTestSubsystem::StepBadgesOff()
{
	M_Widget->SetColumnExtra(0);
	M_Widget->SearchObjects(FString());
}

#endif
