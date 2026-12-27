// Copyright (C) Bas Blokzijl - All rights reserved.

// The keys for how the player looks at the map: the view panel, the grid, the pathing and the kept camera views.

#include "WorldBuilderController.h"

#include "GameFramework/PlayerInput.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRecovery.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderPictureFrame.h"
#include "WorldBuilderCameraPawn.h"

#define LOCTEXT_NAMESPACE "WorldBuilderControllerView"

namespace WorldBuilderControllerViewPrivate
{
	const FKey ViewKeys[] = {EKeys::F1, EKeys::F2, EKeys::F3, EKeys::F4};
	static_assert(UE_ARRAY_COUNT(ViewKeys) == WorldBuilderCameraViews::SlotCount);
}

void AWorldBuilderController::BeginPlay_FreeViewKeys() const
{
	if (not IsValid(PlayerInput))
	{
		return;
	}
	PlayerInput->DebugExecBindings.RemoveAll([](const FKeyBind& Binding)
	{
		return MakeArrayView(WorldBuilderControllerViewPrivate::ViewKeys).Contains(Binding.Key);
	});
}

void AWorldBuilderController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UWorldBuilderSession* const Session = UWorldBuilderSession::Get(this);
	if (IsValid(Session) && IsValid(M_Editor) && M_Editor->GetIsReady())
	{
		Session->SetKeptView({M_Editor->GetDocument()->Header.Id, M_Editor->GetView()});
		if (EndPlayReason == EEndPlayReason::Quit)
		{
			KeepUnsavedChanges(*Session);
		}
	}
	EndShownFilm();
	// The next level would draw in a part of the screen too.
	UWorldBuilderPictureFrame::Restore(GetLocalPlayer());
	Super::EndPlay(EndPlayReason);
}

void AWorldBuilderController::KeepUnsavedChanges(UWorldBuilderSession& Session) const
{
	// Another map in the session means that the changes of this one are settled.
	const bool bIsCurrent = Session.GetDocument().Get() == M_Editor->GetDocument();
	// The very first change can still be in the hand of the player.
	const bool bHasChanges = M_Editor->GetHasUnsavedChanges() || M_Editor->GetIsChanging() || M_Editor->GetIsInStroke();
	FWorldBuilderRecovery* const Recovery = bIsCurrent && bHasChanges ? Session.GetRecovery() : nullptr;
	if (Recovery)
	{
		Recovery->Write(M_Editor->CopyDocument());
	}
}

void AWorldBuilderController::TickViewKeys()
{
	if (WasInputKeyJustPressed(EKeys::V))
	{
		M_Widget->ToggleViewPanel();
	}
	const TPair<FKey, bool FWorldBuilderViewOptions::*> Switches[] = {
		{EKeys::P, &FWorldBuilderViewOptions::bShowsPathing},
		{EKeys::L, &FWorldBuilderViewOptions::bShowsGrid},
		{EKeys::N, &FWorldBuilderViewOptions::bSnaps}
	};
	for (const TPair<FKey, bool FWorldBuilderViewOptions::*>& Switch : Switches)
	{
		if (WasInputKeyJustPressed(Switch.Key))
		{
			M_Editor->ChangeView([&Switch](FWorldBuilderViewOptions& View) { View.*Switch.Value = not (View.*Switch.Value); });
		}
	}
}

void AWorldBuilderController::TickCameraKeys()
{
	for (int32 Slot = 0; Slot < WorldBuilderCameraViews::SlotCount; ++Slot)
	{
		if (WasInputKeyJustPressed(WorldBuilderControllerViewPrivate::ViewKeys[Slot]))
		{
			GetIsControlDown() ? KeepCameraView(Slot) : ShowKeptCameraView(Slot);
		}
	}
}

void AWorldBuilderController::KeepCameraView(const int32 Slot)
{
	if (not GetIsValidEditor() || not M_Editor->GetIsReady())
	{
		return;
	}
	WorldBuilderCameraViews::Keep(M_Editor->GetDocument()->Header.Id, Slot, GetCameraView());
	M_Editor->OnNotice.Broadcast(FText::Format(LOCTEXT("ViewKept", "Camera view F{0} saved"), Slot + 1), false);
}

void AWorldBuilderController::ShowKeptCameraView(const int32 Slot)
{
	if (not GetIsValidEditor() || not M_Editor->GetIsReady())
	{
		return;
	}
	const TOptional<FWorldBuilderView> Kept = WorldBuilderCameraViews::Find(M_Editor->GetDocument()->Header.Id, Slot);
	if (Kept.IsSet())
	{
		M_Flight.Start(GetCameraView(), Kept.GetValue());
		return;
	}
	M_Editor->OnNotice.Broadcast(FText::Format(LOCTEXT("NoView", "No camera view F{0} yet. Ctrl + F{0} saves one."), Slot + 1), false);
}

#undef LOCTEXT_NAMESPACE
