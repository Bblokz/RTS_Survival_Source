// Copyright (C) Bas Blokzijl - All rights reserved.

// The list at the left of the cutting room: titles, voices, music, sounds and effects, with one search for all of them. A line is
// dragged to the timeline or the picture, or added at the playhead with a double click.

#include "W_WorldBuilderCuttingRoom.h"

#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundFinder.h"
#include "W_WorldBuilder.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderPictureFrame.h"
#include "WorldBuilderTimeline.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCuttingRoomLibrary"

namespace WorldBuilderCuttingRoomLibraryPrivate
{
	constexpr float LineHeight = 32.f;
	constexpr float SignSize = 26.f;
	constexpr float StripeWidth = 4.f;
	constexpr float TextGap = 9.f;
	constexpr double DoubleClickSeconds = 0.35;
	// The mouse has to go this far before a press on a line becomes a drag.
	constexpr double LeastMove = 6.0;
	constexpr int32 PlateZOrder = 7;
	const FVector2D PlateOffset(14.0, 10.0);
	const FMargin PlatePadding(12.f, 6.f);
	const FMargin LinePadding(6.f, 0.f, 10.f, 0.f);
	const FLinearColor ChosenFill = FLinearColor::FromSRGBColor(FColor(0x35, 0x62, 0x97));
	const FLinearColor ChosenRim = FLinearColor::FromSRGBColor(FColor(0x6f, 0xa5, 0xdc));
	const FLinearColor HoverFill(1.f, 1.f, 1.f, 0.07f);

	FText GetLengthText(const FWorldBuilderLibraryItem& Item)
	{
		if (Item.SoundSeconds <= 0.f)
		{
			return FText();
		}
		constexpr float LongSeconds = 60.f;
		if (Item.SoundSeconds >= LongSeconds)
		{
			constexpr bool bWithTenths = false;
			return FText::FromString(FWorldBuilderTimelineView::GetTimeText(Item.SoundSeconds, bWithTenths));
		}
		FNumberFormattingOptions Options;
		Options.SetMinimumFractionalDigits(1);
		Options.SetMaximumFractionalDigits(1);
		return FText::Format(LOCTEXT("Seconds", "{0} s"), FText::AsNumber(Item.SoundSeconds, &Options));
	}

	/** @return Its group and, for a voice, what it says. */
	FText GetTip(const FWorldBuilderLibraryItem& Item)
	{
		const bool bIsVoice = Item.Track == EWorldBuilderFilmTrack::Voice && not Item.Words.IsEmpty();
		const FText Words = bIsVoice ? FText::FromString(Item.Words) : Item.Name;
		return Item.Group.IsEmpty() ? Words : FText::Format(LOCTEXT("Tip", "{0}: {1}"), Item.Group, Words);
	}
}

void UW_WorldBuilderCuttingRoom::MakeLibrary()
{
	// Buttons and deferred drops still use indices into the current list.
	if (M_Drag.Item != INDEX_NONE || not M_NextTick.IsEmpty())
	{
		return;
	}
	const FWorldBuilderMission* const Map = Film().GetMission();
	if (not Map || (not M_Library.IsEmpty() && WorldBuilderFilmLibrary::GetHasSameOwnSounds(M_Library, Map->OwnSounds)))
	{
		return;
	}
	StopListening();
	M_ChosenItem = INDEX_NONE;
	M_LastClickSeconds = 0.0;
	M_Library = WorldBuilderFilmLibrary::MakeAll(UWorldBuilderSoundList::Get(), Map->OwnSounds);
	FindLibraryItems();
	bM_NeedsList = true;
}

void UW_WorldBuilderCuttingRoom::SearchLibrary(const FString& Text)
{
	M_Search = Text;
	FindLibraryItems();
	if (GetIsListening() && not M_Found.Contains(M_HeardItem))
	{
		// Its button is gone.
		StopListening();
	}
	if (IsValid(M_Widgets.Search) && not M_Widgets.Search->GetText().ToString().Equals(Text, ESearchCase::CaseSensitive))
	{
		M_Widgets.Search->SetText(FText::FromString(Text));
	}
	if (IsValid(M_Widgets.List))
	{
		M_Widgets.List->SetScrollOffset(0.f);
	}
	bM_NeedsList = true;
}

void UW_WorldBuilderCuttingRoom::ShowTrack(const TOptional<EWorldBuilderFilmTrack>& Track)
{
	bM_ShowsMine = false;
	M_Track = Track;
	SearchLibrary(M_Search);
}

void UW_WorldBuilderCuttingRoom::RefillList()
{
	// New lines would take the button away while the mouse still holds it.
	if (M_Drag.Item != INDEX_NONE && bM_NeedsList)
	{
		return;
	}
	bM_NeedsList = false;
	M_Lines.Reset();
	M_Rows.Reset();
	M_VisibleImportLines = 0;
	if (bM_ShowsMine)
	{
		AddImportLines();
	}
	for (const int32 Item : M_Found)
	{
		const bool bIsChosen = Item == M_ChosenItem;
		M_Rows.AddRow(WorldBuilderCuttingRoomLibraryPrivate::LineHeight, [this, Item] { AddLibraryLine(Item); }, bIsChosen);
	}
	M_Rows.Build(*M_Widgets.List, *WidgetTree);
	if (bM_RevealOwnSound && M_ChosenItem != INDEX_NONE)
	{
		M_Rows.ShowChosen(*M_Widgets.List);
		bM_RevealOwnSound = false;
	}
	M_Widgets.ListCount->SetText(FText::AsNumber(M_Found.Num() + M_VisibleImportLines));
}

UWidget* UW_WorldBuilderCuttingRoom::MakeListenButton(const int32 Item)
{
	const FSlateBrush Rest = RTSSteel::EmptyBrush();
	const FSlateBrush Hovered = RTSSteel::RoundedBrush(WorldBuilderCuttingRoomLibraryPrivate::HoverFill, FLinearColor::Transparent);
	UWorldBuilderButton* const Sign = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	Sign->SetStyle(RTSSteel::ButtonLook(Rest, Hovered, Rest));
	const bool bIsHeard = Item == M_HeardItem;
	UTexture2D* const Icon = LoadIcon(bIsHeard ? TEXT("FilmPause") : TEXT("FilmPlay"));
	Sign->SetContent(Parts().Steel().MakeImage(Icon ? RTSSteel::WholeBrush(Icon) : RTSSteel::EmptyBrush()));
	Sign->InitAction([this, Item] { RunNextTick([this, Item] { Listen(Item); }); });
	Parts().AddTip(*Sign, bIsHeard ? LOCTEXT("TipStopListening", "Stop (Space)") : LOCTEXT("TipListen", "Listen"));
	return Sign;
}

void UW_WorldBuilderCuttingRoom::AddLibraryLine(const int32 Item)
{
	using namespace WorldBuilderCuttingRoomLibraryPrivate;
	const FWorldBuilderLibraryItem& Entry = M_Library[Item];
	const bool bIsChosen = Item == M_ChosenItem;
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	const FSlateBrush Rest = bIsChosen ? RTSSteel::RoundedBrush(ChosenFill, ChosenRim) : RTSSteel::EmptyBrush();
	const FSlateBrush Hovered = bIsChosen ? Rest : RTSSteel::RoundedBrush(HoverFill, FLinearColor::Transparent);
	Button->SetStyle(RTSSteel::ButtonLook(Rest, Hovered, Hovered));
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	const bool bCanHear = Entry.SoundSeconds > 0.f;
	UBorder* const Stripe = WidgetTree->ConstructWidget<UBorder>();
	Stripe->SetBrushColor(UWorldBuilderTimeline::GetTrackColor(Entry.Track));
	constexpr float StripeHeight = 18.f;
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Stripe, StripeWidth, StripeHeight))->SetVerticalAlignment(VAlign_Center);
	if (bCanHear)
	{
		Row->AddChildToHorizontalBox(Parts().MakeSized(*MakeListenButton(Item), SignSize, SignSize))->SetVerticalAlignment(VAlign_Center);
	}
	UTextBlock* const Name = Parts().Steel().MakeText(Entry.Name, RTSSteel::SmallSize, M_Skin.Bright());
	Name->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	// Otherwise the dots come at the edge of the whole list, below the length.
	Name->SetClipping(EWidgetClipping::ClipToBounds);
	UHorizontalBoxSlot* const NameSlot = Row->AddChildToHorizontalBox(Name);
	NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	NameSlot->SetVerticalAlignment(VAlign_Center);
	NameSlot->SetPadding(FMargin(bCanHear ? TextGap : TextGap + SignSize, 0.f, TextGap, 0.f));
	Row->AddChildToHorizontalBox(Parts().Steel().MakeText(GetLengthText(Entry), RTSSteel::SmallSize, bIsChosen ? M_Skin.Bright() : M_Skin.Muted()))
	   ->SetVerticalAlignment(VAlign_Center);
	UWidget* const Sized = Parts().MakeSized(*Row, 0.f, LineHeight);
	Button->SetContent(Sized);
	if (UButtonSlot* const RowSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		RowSlot->SetPadding(LinePadding);
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
	}
	Parts().AddTip(*Button, GetTip(Entry));
	Button->InitAction([this, Item] { RunNextTick([this, Item] { ClickLibraryLine(Item); }); });
	M_Widgets.List->AddChild(Button);
	M_Lines.Add({Button, Item});
}

void UW_WorldBuilderCuttingRoom::ClickLibraryLine(const int32 Item)
{
	if (not M_Library.IsValidIndex(Item))
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const bool bIsDouble = Item == M_ChosenItem && Now - M_LastClickSeconds < WorldBuilderCuttingRoomLibraryPrivate::DoubleClickSeconds;
	// A third click begins anew.
	const double ClickSeconds = bIsDouble ? 0.0 : Now;
	const FString Id = M_Library[Item].Clip.SoundId;
	if (FindOwnSound(Id))
	{
		SelectOwnSound(Id);
		M_LastClickSeconds = ClickSeconds;
		if (bIsDouble)
		{
			OpenSoundWindow(Id);
		}
		return;
	}
	ClearOwnSoundSelection();
	M_LastClickSeconds = ClickSeconds;
	M_ChosenItem = Item;
	bM_NeedsList = true;
	if (bIsDouble)
	{
		(void)AddLibraryItem(Item, Film().GetPlayhead());
	}
}

bool UW_WorldBuilderCuttingRoom::AddLibraryItem(const int32 Item, const float Seconds)
{
	if (not GetIsReady() || not M_Library.IsValidIndex(Item))
	{
		return false;
	}
	StopListening();
	ClearOwnSoundSelection();
	FWorldBuilderFilmClip Clip = M_Library[Item].Clip;
	Clip.Position = M_Controller->GetCameraView().Focus;
	StopPlaying();
	if (not Film().AddClip(Clip, Seconds))
	{
		M_Builder->ShowMessage(FText::Format(LOCTEXT("NoRoom", "A map has room for {0} pieces in its films"),
			WorldBuilderFilmLimits::MaxClips), true);
		return false;
	}
	// The words of a new title are only an example, so the player can type at once.
	bM_FocusesTitle = Clip.Track == EWorldBuilderFilmTrack::Title;
	ShowClip();
	return true;
}

// ------------------------------------------------------------------------------------------------------- Listening

void UW_WorldBuilderCuttingRoom::Listen(const int32 Item)
{
	const bool bWasHeard = Item == M_HeardItem;
	StopListening();
	UWorld* const World = GetWorld();
	if (not IsValid(World) || bWasHeard || not M_Library.IsValidIndex(Item))
	{
		return;
	}
	const TOptional<FWorldBuilderFoundSound> Sound =
		WorldBuilderSoundFinder::Find(M_Library[Item].Clip.SoundId, UWorldBuilderSoundList::Get(), Mission().OwnSounds);
	if (not Sound)
	{
		return;
	}
	StopPlaying();
	constexpr float Whole = 1.f;
	constexpr float FromStart = 0.f;
	UAudioComponent* const Listening = WorldBuilderSoundFinder::Play(*World, *Sound, Whole, FromStart);
	if (not IsValid(Listening))
	{
		return;
	}
	Listening->SetUISound(true);
	if (Sound->Own)
	{
		// The procedural wave keeps sending silence after the recording.
		Listening->StopDelayed(Sound->GetSeconds());
	}
	M_Listening = Listening;
	M_HeardItem = Item;
	bM_NeedsList = true;
}

bool UW_WorldBuilderCuttingRoom::ListenToSound(const FString& SoundId)
{
	const int32* const Item = M_Found.FindByPredicate([this, &SoundId](const int32 Found)
	{
		return M_Library.IsValidIndex(Found) && M_Library[Found].Clip.SoundId.Equals(SoundId);
	});
	if (Item)
	{
		Listen(*Item);
	}
	return GetIsListening();
}

void UW_WorldBuilderCuttingRoom::StopListening()
{
	UAudioComponent* const Listening = M_Listening;
	WorldBuilderSoundFinder::Stop(Listening);
	M_Listening = nullptr;
	bM_NeedsList = bM_NeedsList || M_HeardItem != INDEX_NONE;
	M_HeardItem = INDEX_NONE;
}

void UW_WorldBuilderCuttingRoom::UpdateListening()
{
	MakeLibrary();
	const UAudioComponent* const Listening = M_Listening;
	if (M_HeardItem != INDEX_NONE && (not IsValid(Listening) || not Listening->IsPlaying()))
	{
		StopListening();
	}
}

// -------------------------------------------------------------------------------------------------------- Dragging

void UW_WorldBuilderCuttingRoom::UpdateDrag()
{
	const FSlateApplication& Slate = FSlateApplication::Get();
	// A game that loses the focus forgets the pressed buttons too, which must not count as a drop.
	if (not GetIsReady() || GetIsPopupOpen() || M_Builder->GetIsDialogOpen() || not Slate.IsActive())
	{
		StopDrag();
		return;
	}
	const FVector2D Mouse = Slate.GetCursorPos();
	if (not Slate.GetPressedMouseButtons().Contains(EKeys::LeftMouseButton))
	{
		if (M_Drag.bHasBegun)
		{
			DropDrag(Mouse);
		}
		StopDrag();
		return;
	}
	if (M_Drag.Item == INDEX_NONE)
	{
		const FWorldBuilderLibraryLine* const Pressed = M_Lines.FindByPredicate([](const FWorldBuilderLibraryLine& Line)
		{
			return Line.Button.IsValid() && Line.Button->IsPressed();
		});
		M_Drag.Item = Pressed ? Pressed->Item : INDEX_NONE;
		M_Drag.PressedAt = Mouse;
		return;
	}
	if (not M_Drag.bHasBegun && FVector2D::Distance(Mouse, M_Drag.PressedAt) > WorldBuilderCuttingRoomLibraryPrivate::LeastMove)
	{
		BeginDrag();
	}
	if (M_Drag.bHasBegun)
	{
		FollowDrag(Mouse);
	}
}

void UW_WorldBuilderCuttingRoom::BeginDrag()
{
	using namespace WorldBuilderCuttingRoomLibraryPrivate;
	const FWorldBuilderLibraryItem& Entry = M_Library[M_Drag.Item];
	FLinearColor Fill = RTSSteel::PlainFill;
	Fill.A = 1.f;
	M_Widgets.DragPlate = WidgetTree->ConstructWidget<UBorder>();
	M_Widgets.DragPlate->SetBrush(RTSSteel::RoundedBrush(Fill, UWorldBuilderTimeline::GetTrackColor(Entry.Track)));
	M_Widgets.DragPlate->SetPadding(PlatePadding);
	M_Widgets.DragPlate->SetContent(Parts().Steel().MakeText(Entry.Name, RTSSteel::SmallSize, M_Skin.Bright()));
	M_Widgets.DragPlate->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* const PlateSlot = M_Canvas->AddChildToCanvas(M_Widgets.DragPlate);
	PlateSlot->SetAutoSize(true);
	PlateSlot->SetZOrder(PlateZOrder);
	M_Drag.bHasBegun = true;
	StopPlaying();
	// The button forgets its press, so letting go over it is no click.
	FSlateApplication::Get().ReleaseAllPointerCapture();
}

void UW_WorldBuilderCuttingRoom::FollowDrag(const FVector2D& Mouse)
{
	using namespace WorldBuilderCuttingRoomLibraryPrivate;
	if (UCanvasPanelSlot* const PlateSlot = Cast<UCanvasPanelSlot>(M_Widgets.DragPlate->Slot))
	{
		PlateSlot->SetPosition(M_Canvas->GetCachedGeometry().AbsoluteToLocal(Mouse) + PlateOffset);
	}
	const TOptional<float> Seconds = M_Widgets.Timeline->FindSecondsAt(Mouse);
	if (not Seconds.IsSet())
	{
		M_Widgets.Timeline->SetGuest(TOptional<FWorldBuilderTimelineGuest>());
		return;
	}
	const FWorldBuilderFilmClip& Clip = M_Library[M_Drag.Item].Clip;
	FWorldBuilderTimelineGuest Guest;
	Guest.Track = Clip.Track;
	Guest.Seconds = Clip.Seconds;
	Guest.Snap = Film().SnapNew(*Seconds, Clip.Seconds);
	M_Widgets.Timeline->SetGuest(Guest);
}

void UW_WorldBuilderCuttingRoom::DropDrag(const FVector2D& Mouse)
{
	const int32 Item = M_Drag.Item;
	if (const TOptional<float> Seconds = M_Widgets.Timeline->FindSecondsAt(Mouse); Seconds.IsSet())
	{
		RunNextTick([this, Item, At = *Seconds] { (void)AddLibraryItem(Item, At); });
		return;
	}
	FVector Ground;
	// Not GetIsMouseOnPicture: that says no as long as something is dragged.
	if (not M_Widgets.Frame->GetIsOnPicture(Mouse) || not M_Controller->FindGroundAtMouse(Ground))
	{
		return;
	}
	RunNextTick([this, Item, Place = FVector2D(Ground)]
	{
		const bool bHasPlace = AddLibraryItem(Item, Film().GetPlayhead()) && M_Library[Item].Track == EWorldBuilderFilmTrack::World;
		if (bHasPlace)
		{
			Film().EditClip(LOCTEXT("PlaceEffect", "Place an effect of a film"), [&Place](FWorldBuilderFilmClip& Clip) { Clip.Position = Place; });
		}
	});
}

void UW_WorldBuilderCuttingRoom::StopDrag()
{
	if (IsValid(M_Widgets.DragPlate))
	{
		M_Widgets.DragPlate->RemoveFromParent();
		M_Widgets.Timeline->SetGuest(TOptional<FWorldBuilderTimelineGuest>());
	}
	M_Widgets.DragPlate = nullptr;
	M_Drag = FWorldBuilderLibraryDrag();
}

#undef LOCTEXT_NAMESPACE
