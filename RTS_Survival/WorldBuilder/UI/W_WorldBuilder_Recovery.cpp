// Copyright (C) Bas Blokzijl - All rights reserved.

// The recovery copy of UW_WorldBuilder: when it is written, and the question about one that a crash left.

#include "W_WorldBuilder.h"

#include "Components/VerticalBox.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "WorldBuilderControls.h"

#define LOCTEXT_NAMESPACE "WorldBuilderRecovery"

namespace WorldBuilderRecoveryDialogPrivate
{
	constexpr int32 DialogGaps = 5;
	constexpr int32 DialogTurns = 30;

	/** @return When the map was saved, if that was after the copy began; the copy would then replace newer work. */
	TOptional<FDateTime> FindNewerSave(const FWorldBuilderMapHeader& Copy)
	{
		for (const FWorldBuilderMapFile& Map : WorldBuilderMapLibrary::ListMaps())
		{
			if (Map.Header.Id == Copy.Id && Map.Header.SavedAt > Copy.SavedAt)
			{
				return Map.Header.SavedAt;
			}
		}
		return TOptional<FDateTime>();
	}
}

void UW_WorldBuilder::TickAutosave()
{
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (not IsValid(Session) || not IsValid(M_Editor))
	{
		return;
	}
	// Another map in the session is about to take this level away, and the changes of this one are settled.
	const bool bIsCurrent = Session->GetDocument().IsValid() && Session->GetDocument().Get() == M_Editor->GetDocument();
	FWorldBuilderRecovery* const Recovery = bIsCurrent ? Session->GetRecovery() : nullptr;
	if (Recovery)
	{
		M_Autosave.Tick(*M_Editor, *Recovery, FPlatformTime::Seconds());
	}
}

void UW_WorldBuilder::SettleChanges() const
{
	if (UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this))
	{
		Session->SettleChanges();
	}
}

bool UW_WorldBuilder::OfferRecovery(const bool bIsFirstMap)
{
	using namespace WorldBuilderRecoveryDialogPrivate;
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	FWorldBuilderRecovery* const Recovery = IsValid(Session) ? Session->GetRecovery() : nullptr;
	const FWorldBuilderRecovery::FLeftCopy* const Left = Recovery ? Recovery->FindLeftCopy() : nullptr;
	if (not Left)
	{
		if (bIsFirstMap)
		{
			OpenNewMapDialog();
		}
		return false;
	}
	const FWorldBuilderMapHeader& Header = Left->Document->Header;
	const bool bWasSaved = Header.SavedAt != FDateTime(0);
	UVerticalBox* const Body = OpenDialog(LOCTEXT("Title", "Restore unsaved changes?"),
	                                      RTSSteel::PanelSize(DialogGaps, DialogTurns));
	Parts().AddHeading(*Body, FText::FromString(Header.Name));
	Parts().AddNote(*Body, FText::Format(bWasSaved ? LOCTEXT("Changed", "Changed {0}") : LOCTEXT("New", "Changed {0}, never saved"),
	                                     FText::AsDateTime(Left->WrittenAt)));
	const TOptional<FDateTime> NewerSave = FindNewerSave(Header);
	if (NewerSave.IsSet())
	{
		Parts().AddNote(*Body, FText::Format(LOCTEXT("NewerSave", "The saved map is newer: {0}"), FText::AsDateTime(NewerSave.GetValue())));
	}
	if (bIsFirstMap)
	{
		M_AfterEscape = [this] { OpenNewMapDialog(); };
	}
	UWorldBuilderButton* const Discard = Parts().MakeButton(LOCTEXT("Discard", "Discard"), false, [this, bIsFirstMap]
	{
		RunNextTick([this, bIsFirstMap] { DiscardLeftCopy(bIsFirstMap); });
	});
	Parts().AddTip(*Discard, bWasSaved ? LOCTEXT("DiscardTip", "Delete these changes; the saved map stays")
	                                   : LOCTEXT("DiscardNewTip", "Delete this map"));
	Parts().AddButtonRow(*Body, {
		Parts().MakeButton(LOCTEXT("Restore", "Restore"), true, [this] { RunNextTick([this] { RestoreLeftCopy(); }); }),
		Discard
	});
	return true;
}

void UW_WorldBuilder::RestoreLeftCopy()
{
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	CloseDialog();
	if (IsValid(Session) && not Session->OpenLeftCopy())
	{
		constexpr bool bIsProblem = true;
		ShowMessage(LOCTEXT("NoLandscape", "This map uses a landscape that this version of the game does not have."), bIsProblem);
	}
}

void UW_WorldBuilder::DiscardLeftCopy(const bool bIsFirstMap)
{
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	CloseDialog();
	if (FWorldBuilderRecovery* const Recovery = IsValid(Session) ? Session->GetRecovery() : nullptr)
	{
		Recovery->DiscardLeftCopy();
	}
	// Two games can have crashed.
	OfferRecovery(bIsFirstMap);
}

#undef LOCTEXT_NAMESPACE
