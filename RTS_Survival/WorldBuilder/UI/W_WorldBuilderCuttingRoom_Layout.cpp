// Copyright (C) Bas Blokzijl - All rights reserved.

// What stands where in the cutting room, and the tools over its timeline.

#include "W_WorldBuilderCuttingRoom.h"

#include "Blueprint/WidgetTree.h"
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
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderSoundList.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmList.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Play/W_WorldBuilderFilmTitles.h"
#include "W_WorldBuilder.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderFileDrop.h"
#include "WorldBuilderFilmMap.h"
#include "WorldBuilderPictureFrame.h"
#include "WorldBuilderTimeline.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCuttingRoomLayout"

namespace WorldBuilderCuttingRoomLayoutPrivate
{
	// On the 1920x1080 layout: between the toolbar and the status bar of the builder.
	constexpr float Top = 76.f;
	constexpr float Bottom = 34.f;
	constexpr float Side = 6.f;
	constexpr float Gap = 6.f;
	constexpr float SideWidth = 462.f;
	constexpr float DockHeight = 448.f;
	constexpr float PictureGap = 10.f;

	constexpr float BandHeight = 42.f;
	// Clear of the slanted ends of the band.
	constexpr float BandSide = 30.f;
	constexpr float DockBandWidth = 236.f;
	constexpr float FilmWidth = 330.f;
	constexpr float DockButtonSize = 40.f;
	constexpr float DockPictureSize = 28.f;
	constexpr float DockButtonGap = 4.f;
	constexpr float DockGap = 16.f;
	// After a button, which has its own gap.
	constexpr float DockGroupGap = DockGap - DockButtonGap;
	// The bar of a slider begins and ends half a thumb inside of it.
	constexpr float SliderInset = 5.f;
	constexpr float TimeWidth = 172.f;
	constexpr float ZoomWidth = 150.f;
	constexpr float MapSize = 208.f;
	constexpr float PartGap = 8.f;
	constexpr int32 TimeSize = 17;
	// The frame of a panel is 34 thick, and its corners reach 24 further. What is inside stays clear of both.
	const FMargin PanelPadding(46.f, 24.f, 46.f, 46.f);
	const FMargin DockPadding(48.f, 46.f, 48.f, 48.f);
	constexpr float TimelineGap = 10.f;
	const FMargin TimePadding(12.f, 0.f);
	const FLinearColor PlayheadColor = FLinearColor::FromSRGBColor(FColor(0xff, 0xd2, 0x3f));

	constexpr int32 PanelZOrder = 1;

	/** @return The icons of the rows, in the order of EWorldBuilderFilmTrack. */
	const TCHAR* const TrackIcons[] = {TEXT("FilmTitle"), TEXT("FilmVoice"), TEXT("FilmMusic"), TEXT("FilmSound"), TEXT("FilmWorld")};
	static_assert(UE_ARRAY_COUNT(TrackIcons) == static_cast<int32>(EWorldBuilderFilmTrack::Count));
}

void UW_WorldBuilderCuttingRoom::BuildTree()
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	M_Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	UWorldBuilderFileDrop* const Drop = WidgetTree->ConstructWidget<UWorldBuilderFileDrop>();
	Drop->SetVisibility(ESlateVisibility::Visible);
	Drop->SetContent(M_Canvas);
	BindFileDrop(*Drop);
	WidgetTree->RootWidget = Drop;
	M_Widgets.Frame = WidgetTree->ConstructWidget<UWorldBuilderPictureFrame>(UWorldBuilderPictureFrame::StaticClass());
	constexpr float Aside = Side + SideWidth + PictureGap;
	M_Widgets.Frame->InitFrame(FMargin(Aside, Top + PictureGap, Aside, Bottom + DockHeight + PictureGap));
	UCanvasPanelSlot* const FrameSlot = M_Canvas->AddChildToCanvas(M_Widgets.Frame);
	FrameSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	FrameSlot->SetOffsets(FMargin(0.f));
	M_Widgets.Titles = WidgetTree->ConstructWidget<UW_WorldBuilderFilmTitles>(UW_WorldBuilderFilmTitles::StaticClass());
	M_Widgets.Titles->SetVisibility(ESlateVisibility::HitTestInvisible);
	M_Widgets.Titles->SetClipping(EWidgetClipping::ClipToBounds);
	M_Canvas->AddChildToCanvas(M_Widgets.Titles);
	BuildLibraryPanel();
	BuildMapPanel();
	BuildDock();
}

bool UW_WorldBuilderCuttingRoom::GetIsInRoom(const FVector2D& ScreenPosition) const
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	const FGeometry& Geometry = GetCachedGeometry();
	const double LocalY = Geometry.AbsoluteToLocal(ScreenPosition).Y;
	return Geometry.IsUnderLocation(ScreenPosition) && LocalY >= Top && LocalY < Geometry.GetLocalSize().Y - Bottom;
}

UVerticalBox* UW_WorldBuilderCuttingRoom::AddPanel(const FAnchors& Anchors, const FMargin& Offsets, UWidget& Header,
                                                   const FMargin& Inside)
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::SliceBrush(M_Skin.Panel));
	Plate->SetPadding(Inside);
	UVerticalBox* const Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Plate->SetContent(Column);
	Column->AddChildToVerticalBox(&Header);
	UCanvasPanelSlot* const PlateSlot = M_Canvas->AddChildToCanvas(Plate);
	PlateSlot->SetAnchors(Anchors);
	PlateSlot->SetOffsets(Offsets);
	PlateSlot->SetZOrder(PanelZOrder);
	return Column;
}

UWidget* UW_WorldBuilderCuttingRoom::MakeBand(const FText& Caption, UTextBlock*& OutNote) const
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::SliceBrush(M_Skin.Band));
	Plate->SetPadding(FMargin(BandSide, 0.f));
	Plate->SetVerticalAlignment(VAlign_Center);
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Plate->SetContent(Row);
	UTextBlock* const Name = Parts().Steel().MakeText(Caption, RTSSteel::ValueSize, M_Skin.Bright(), true);
	Row->AddChildToHorizontalBox(Name)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	OutNote = Parts().Steel().MakeText(FText(), RTSSteel::SmallSize, M_Skin.Muted());
	Row->AddChildToHorizontalBox(OutNote)->SetVerticalAlignment(VAlign_Center);
	return Parts().MakeSized(*Plate, 0.f, BandHeight);
}

void UW_WorldBuilderCuttingRoom::BuildLibraryPanel()
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	UTextBlock* Count = nullptr;
	UWidget* const Band = MakeBand(LOCTEXT("Library", "Library"), Count);
	UVerticalBox* const Body = AddPanel(FAnchors(0.f, 0.f, 0.f, 1.f), FMargin(Side, Top, SideWidth, Bottom + DockHeight + Gap), *Band,
	                                    PanelPadding);
	M_Widgets.ListCount = Count;
	M_Widgets.Search = Parts().MakeField(FText());
	M_Widgets.Search->SetHintText(LOCTEXT("SearchHint", "Search"));
	constexpr int32 MaxSearchLength = 60;
	M_Widgets.Search->InitAction(MaxSearchLength, [this](const FText& Text) { SearchLibrary(Text.ToString()); }, [] {});
	Parts().AddSpaced(*Body, *M_Widgets.Search, PartGap);
	UHorizontalBox* const Tracks = WidgetTree->ConstructWidget<UHorizontalBox>();
	for (int32 Index = 0; Index < static_cast<int32>(EWorldBuilderFilmTrack::Count); ++Index)
	{
		const EWorldBuilderFilmTrack Track = static_cast<EWorldBuilderFilmTrack>(Index);
		UVerticalBox* const Cell = WidgetTree->ConstructWidget<UVerticalBox>();
		UHorizontalBox* const Holder = WidgetTree->ConstructWidget<UHorizontalBox>();
		M_Widgets.Tracks.Add(AddDockButton(*Holder, TrackIcons[Index], WorldBuilderFilmLibrary::GetTrackName(Track), [this, Track]
		{
			const bool bIsShown = M_Track.IsSet() && *M_Track == Track;
			ShowTrack(bIsShown ? TOptional<EWorldBuilderFilmTrack>() : Track);
		}));
		Cast<UHorizontalBoxSlot>(Holder->GetChildAt(0)->Slot)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Cell->AddChildToVerticalBox(Holder);
		UBorder* const Line = WidgetTree->ConstructWidget<UBorder>();
		Line->SetBrushColor(UWorldBuilderTimeline::GetTrackColor(Track));
		constexpr float LineHeight = 4.f;
		Cell->AddChildToVerticalBox(Parts().MakeSized(*Line, 0.f, LineHeight))->SetPadding(FMargin(0.f, 0.f, DockButtonGap, 0.f));
		Tracks->AddChildToHorizontalBox(Cell)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	BuildMineTab(*Tracks);
	Parts().AddSpaced(*Body, *Tracks, PartGap);
	M_Widgets.List = WidgetTree->ConstructWidget<UScrollBox>();
	UVerticalBoxSlot* const ListSlot = Body->AddChildToVerticalBox(M_Widgets.List);
	ListSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ListSlot->SetPadding(FMargin(0.f, PartGap, 0.f, 0.f));
	M_Widgets.List->SetClipping(EWidgetClipping::ClipToBounds);
	BuildMineFooter(*Body);
}

void UW_WorldBuilderCuttingRoom::BuildMapPanel()
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	UTextBlock* Note = nullptr;
	UWidget* const Band = MakeBand(LOCTEXT("Map", "Map"), Note);
	UVerticalBox* const Body = AddPanel(FAnchors(1.f, 0.f, 1.f, 1.f),
	                                    FMargin(-Side - SideWidth, Top, SideWidth, Bottom + DockHeight + Gap), *Band, PanelPadding);
	M_Widgets.SettingsNote = Note;
	M_Widgets.Map = WidgetTree->ConstructWidget<UWorldBuilderFilmMap>(UWorldBuilderFilmMap::StaticClass());
	M_Widgets.Map->InitMap(*M_Editor, M_Builder->GetMapPicture());
	M_Widgets.Map->OnPick = [this](const FWorldBuilderFilmHandle& Handle)
	{
		ClearOwnSoundSelection();
		Film().Select(Handle.Item);
		ShowHandle(Handle);
	};
	M_Widgets.Map->OnMoved = [this](const FWorldBuilderFilmHandle& Handle) { ShowHandle(Handle); };
	M_Widgets.Map->OnLook = [this](const FVector2D& Place)
	{
		ClearOwnSoundSelection();
		FWorldBuilderView View = M_Controller->GetCameraView();
		View.Focus = Place;
		StopPlaying();
		bM_FollowsFilm = false;
		M_Controller->SetCameraView(View);
	};
	UVerticalBoxSlot* const MapSlot = Body->AddChildToVerticalBox(Parts().MakeSized(*M_Widgets.Map, MapSize, MapSize));
	MapSlot->SetHorizontalAlignment(HAlign_Center);
	MapSlot->SetPadding(FMargin(0.f, PartGap, 0.f, 0.f));
	M_Widgets.Settings = WidgetTree->ConstructWidget<UScrollBox>();
	UVerticalBoxSlot* const SettingsSlot = Body->AddChildToVerticalBox(M_Widgets.Settings);
	SettingsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	SettingsSlot->SetPadding(FMargin(0.f, PartGap, 0.f, 0.f));
}

// ------------------------------------------------------------------------------------------------------ The timeline

void UW_WorldBuilderCuttingRoom::BuildDock()
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	UHorizontalBox* const Header = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* Count = nullptr;
	UWidget* const Band = MakeBand(LOCTEXT("Films", "Films"), Count);
	M_Widgets.ShotCount = Count;
	Header->AddChildToHorizontalBox(Parts().MakeSized(*Band, DockBandWidth, BandHeight));
	AddDockGap(*Header, DockGap);
	M_Widgets.FilmButton = Parts().MakeDropdown(FText(), [this] { RunNextTick([this] { OpenFilmList(); }); });
	M_Widgets.FilmName = Cast<UTextBlock>(Cast<UPanelWidget>(M_Widgets.FilmButton->GetContent())->GetChildAt(0));
	Header->AddChildToHorizontalBox(Parts().MakeSized(*M_Widgets.FilmButton, FilmWidth, DockButtonSize))->SetVerticalAlignment(VAlign_Center);
	AddDockGap(*Header, DockGap);
	AddDockTools(*Header);
	AddDockGap(*Header, DockGroupGap);
	AddDockPlayer(*Header);
	Header->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>())->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	AddDockZoom(*Header);
	UVerticalBox* const Body = AddPanel(FAnchors(0.f, 1.f, 1.f, 1.f), FMargin(Side, -Bottom - DockHeight, Side, DockHeight), *Header,
	                                    DockPadding);
	M_Widgets.Timeline = WidgetTree->ConstructWidget<UWorldBuilderTimeline>(UWorldBuilderTimeline::StaticClass());
	FWorldBuilderTimelineIcons Icons;
	Icons.Camera = LoadIcon(TEXT("FilmCamera"));
	for (const TCHAR* const Icon : TrackIcons)
	{
		Icons.Tracks.Add(LoadIcon(Icon));
	}
	M_Widgets.Timeline->InitTimeline(Film(), UWorldBuilderSoundList::Get(), Icons);
	M_Widgets.Timeline->OnScrub = [this]
	{
		StopPlaying();
		FollowFilm();
	};
	M_Widgets.Timeline->OnPress = [this] { ClearOwnSoundSelection(); };
	M_Widgets.Timeline->OnMenu = [this](const FWorldBuilderFilmItem& Item, const FVector2D& ScreenPosition)
	{
		ClearOwnSoundSelection();
		Film().Select(Item);
		RunNextTick([this, ScreenPosition] { OpenMenu(ScreenPosition); });
	};
	UVerticalBoxSlot* const TimelineSlot = Body->AddChildToVerticalBox(M_Widgets.Timeline);
	TimelineSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TimelineSlot->SetPadding(FMargin(0.f, TimelineGap, 0.f, 0.f));
}

void UW_WorldBuilderCuttingRoom::AddDockGap(UHorizontalBox& Row, const float Width) const
{
	USpacer* const Space = WidgetTree->ConstructWidget<USpacer>();
	Space->SetSize(FVector2D(Width, 1.0));
	Row.AddChildToHorizontalBox(Space);
}

UWorldBuilderPictureButton* UW_WorldBuilderCuttingRoom::AddDockButton(UHorizontalBox& Row, const TCHAR* const Icon, const FText& Tip,
                                                                      TFunction<void()> Action, TObjectPtr<UImage>* const OutPicture) const
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	UWorldBuilderPictureButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderPictureButton>();
	constexpr bool bHasFrame = true;
	Button->InitLook(bHasFrame);
	UTexture2D* const Texture = LoadIcon(Icon);
	UImage* const Picture = Parts().Steel().MakeImage(Texture ? RTSSteel::WholeBrush(Texture) : RTSSteel::EmptyBrush());
	UWidget* const Sized = Parts().MakeSized(*Picture, DockPictureSize, DockPictureSize);
	Button->SetContent(Sized);
	if (UButtonSlot* const PictureSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		PictureSlot->SetPadding(FMargin((DockButtonSize - DockPictureSize) * 0.5f));
		PictureSlot->SetHorizontalAlignment(HAlign_Center);
	}
	Parts().AddTip(*Button, Tip);
	Button->ShowState(false, true);
	Button->InitAction(MoveTemp(Action));
	UHorizontalBoxSlot* const ButtonSlot = Row.AddChildToHorizontalBox(Button);
	ButtonSlot->SetVerticalAlignment(VAlign_Center);
	ButtonSlot->SetPadding(FMargin(0.f, 0.f, DockButtonGap, 0.f));
	if (OutPicture)
	{
		*OutPicture = Picture;
	}
	return Button;
}

void UW_WorldBuilderCuttingRoom::AddDockTools(UHorizontalBox& Row)
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	M_Widgets.Arrow = AddDockButton(Row, TEXT("FilmArrow"), LOCTEXT("TipArrow", "Select and move (V)"),
	                                [this] { Film().SetTool(EWorldBuilderFilmTool::Arrow); });
	M_Widgets.Blade = AddDockButton(Row, TEXT("FilmBlade"), LOCTEXT("TipBlade", "Blade (B): Click a piece to cut it in two. K cuts at the playhead"),
	                                [this] { Film().SetTool(EWorldBuilderFilmTool::Blade); });
	M_Widgets.Magnet = AddDockButton(Row, TEXT("FilmMagnet"),
	                                 LOCTEXT("TipMagnet", "Magnet (N): Pieces stick to edges, flags and the playhead. Hold Alt to move freely"),
	                                 [this] { Film().SetHasMagnet(not Film().GetHasMagnet()); });
	AddDockButton(Row, TEXT("FilmFlag"), LOCTEXT("TipFlag", "Put a flag at the playhead (F)"), [this] { AddFlag(); });
	AddDockButton(Row, TEXT("FilmAddShot"), LOCTEXT("TipAddShot", "Add a shot from the picture (C)"), [this] { AddShotFromView(); });
}

void UW_WorldBuilderCuttingRoom::AddDockPlayer(UHorizontalBox& Row)
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	AddDockButton(Row, TEXT("FilmStart"), LOCTEXT("TipStart", "To the start (Home)"), [this] { JumpTo(0.f); });
	M_Widgets.Play = AddDockButton(Row, TEXT("FilmPlay"), LOCTEXT("TipPlay", "Play or stop (Space)"), [this] { TogglePlay(); },
	                               &M_Widgets.PlayPicture);
	AddDockButton(Row, TEXT("FilmEnd"), LOCTEXT("TipEnd", "To the end (End)"), [this] { JumpTo(Film().GetFilmSeconds()); });
	AddDockButton(Row, TEXT("FilmFullScreen"), LOCTEXT("TipFullScreen", "Play it on the whole screen (Shift + Space)"),
	              [this] { RunNextTick([this] { PlayFullScreen(); }); });
	AddDockGap(Row, DockGroupGap);
	UBorder* const Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(RTSSteel::RoundedBrush(RTSSteel::PlainFill, RTSSteel::PlainRim));
	Plate->SetPadding(TimePadding);
	Plate->SetHorizontalAlignment(HAlign_Center);
	Plate->SetVerticalAlignment(VAlign_Center);
	UHorizontalBox* const Times = WidgetTree->ConstructWidget<UHorizontalBox>();
	Plate->SetContent(Times);
	M_Widgets.Time = Parts().Steel().MakeText(FText(), TimeSize, FSlateColor(PlayheadColor), true);
	M_Widgets.WholeTime = Parts().Steel().MakeText(FText(), RTSSteel::SmallSize, M_Skin.Muted());
	Times->AddChildToHorizontalBox(M_Widgets.Time);
	Times->AddChildToHorizontalBox(M_Widgets.WholeTime)->SetVerticalAlignment(VAlign_Center);
	Row.AddChildToHorizontalBox(Parts().MakeSized(*Plate, TimeWidth, DockButtonSize))->SetVerticalAlignment(VAlign_Center);
}

void UW_WorldBuilderCuttingRoom::AddDockZoom(UHorizontalBox& Row)
{
	using namespace WorldBuilderCuttingRoomLayoutPrivate;
	AddDockButton(Row, TEXT("FilmShowAll"), LOCTEXT("TipShowAll", "Show the whole film"), [this]
	{
		Film().GetView().ShowAll(WorldBuilderFilmTimeline::GetShownSeconds(Mission(), Film().GetFilm()));
	});
	UWidget* Sized = nullptr;
	M_Widgets.Zoom = Parts().MakeSlider(0.f, 1.f, Sized);
	M_Widgets.Zoom->InitAction(nullptr, [](float) { return FText(); }, [this](const float Share, bool)
	{
		if (not bM_IsFollowingZoom)
		{
			Film().GetView().SetZoomShare(Share, Film().GetPlayhead());
		}
	});
	Parts().AddTip(*M_Widgets.Zoom, LOCTEXT("TipZoom", "Zoom (mouse wheel over the timeline with Ctrl)"));
	UHorizontalBoxSlot* const ZoomSlot = Row.AddChildToHorizontalBox(Parts().MakeSized(*Sized, ZoomWidth, 0.f));
	ZoomSlot->SetVerticalAlignment(VAlign_Center);
	ZoomSlot->SetPadding(FMargin(DockButtonGap, 0.f, -SliderInset, 0.f));
}

void UW_WorldBuilderCuttingRoom::RefreshDock()
{
	constexpr bool bCanClick = true;
	const FWorldBuilderFilmEditor& Open = Film();
	const auto SetText = [](UTextBlock* const Line, const FText& Text)
	{
		if (not Line->GetText().EqualTo(Text))
		{
			Line->SetText(Text);
		}
	};
	const auto SetState = [](UWorldBuilderPictureButton* const Button, const bool bIsActive)
	{
		Button->ShowState(bIsActive, bCanClick);
	};
	SetText(M_Widgets.ShotCount, FText::Format(LOCTEXT("ShotCount", "{0} / {1}"), Mission().Shots.Num(), WorldBuilderShotLimits::MaxShots));
	SetText(M_Widgets.FilmName, WorldBuilderFilmList::GetSummary(WorldBuilderFilmList::Get(Mission().Shots, Open.GetFilm())));
	const FString Look = FString::Printf(TEXT("%d %d %d %d"), static_cast<int32>(Open.GetTool()), Open.GetHasMagnet(), bM_IsPlaying,
	                                     M_Track.IsSet() ? static_cast<int32>(*M_Track) : INDEX_NONE);
	const TGuardValue<bool> Following(bM_IsFollowingZoom, true);
	M_Widgets.Zoom->SetValue(Open.GetView().GetZoomShare());
	constexpr bool bWithTenths = true;
	SetText(M_Widgets.Time, FText::FromString(FWorldBuilderTimelineView::GetTimeText(Open.GetPlayhead(), bWithTenths)));
	SetText(M_Widgets.WholeTime, FText::FromString(TEXT(" / ") + FWorldBuilderTimelineView::GetTimeText(Open.GetFilmSeconds(), bWithTenths)));
	if (Look == M_DockLook)
	{
		return;
	}
	M_DockLook = Look;
	SetState(M_Widgets.Arrow, Open.GetTool() == EWorldBuilderFilmTool::Arrow);
	SetState(M_Widgets.Blade, Open.GetTool() == EWorldBuilderFilmTool::Blade);
	SetState(M_Widgets.Magnet, Open.GetHasMagnet());
	SetState(M_Widgets.Play, bM_IsPlaying);
	for (int32 Index = 0; Index < M_Widgets.Tracks.Num(); ++Index)
	{
		SetState(M_Widgets.Tracks[Index], M_Track.IsSet() && static_cast<int32>(*M_Track) == Index);
	}
	UTexture2D* const PlayIcon = LoadIcon(bM_IsPlaying ? TEXT("FilmPause") : TEXT("FilmPlay"));
	if (IsValid(PlayIcon) && M_Widgets.PlayPicture->GetBrush().GetResourceObject() != PlayIcon)
	{
		M_Widgets.PlayPicture->SetBrush(RTSSteel::WholeBrush(PlayIcon));
	}
}

#undef LOCTEXT_NAMESPACE
