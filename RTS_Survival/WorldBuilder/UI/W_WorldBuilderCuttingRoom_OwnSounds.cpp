// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_WorldBuilderCuttingRoom.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/NativeWidgetHost.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderFileDialog.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundEdit.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundReader.h"
#include "Styling/CoreStyle.h"
#include "W_WorldBuilder.h"
#include "W_WorldBuilderSoundWindow.h"
#include "Widgets/SLeafWidget.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderFileDrop.h"
#include "WorldBuilderPanelParts.h"
#include "WorldBuilderTimeline.h"

#define LOCTEXT_NAMESPACE "WorldBuilderCuttingRoomOwnSounds"

namespace WorldBuilderCuttingRoomOwnSoundsPrivate
{
	constexpr float StripeHeight = 4.f;
	constexpr float StripeWidth = 4.f;
	constexpr float TabHeight = 40.f;
	constexpr float TabGap = 4.f;
	constexpr float RowHeight = 32.f;
	constexpr float ImportStripeHeight = 18.f;
	constexpr float ImportNameGap = 35.f;
	constexpr float Gap = 8.f;
	constexpr float CompactPlateHeight = 66.f;
	constexpr float PlateHeight = 116.f;
	constexpr float UsageBarHeight = 8.f;
	constexpr float NameHeight = 40.f;
	constexpr float ControlGap = 4.f;
	constexpr double CompactScreenHeight = 800.0;
	constexpr double CompactLayoutHeight = 1000.0;
	constexpr float UsageWarning = 0.9f;
	constexpr double BytesPerMB = 1024.0 * 1024.0;
	constexpr float PreviewSeconds = 2.f;
	const FMargin RowPadding(6.f, 0.f, 10.f, 0.f);
	const FLinearColor Blue = FLinearColor::FromSRGBColor(FColor(0x5d, 0xb9, 0xd1));

	FText FormatMB(const int64 Bytes, const int32 Precision)
	{
		FNumberFormattingOptions Format;
		Format.SetMinimumFractionalDigits(Precision);
		Format.SetMaximumFractionalDigits(Precision);
		return FText::AsNumber(static_cast<double>(Bytes) / BytesPerMB, &Format);
	}

	/** @return With its unit: most sounds are far below a megabyte. */
	FText FormatSize(const int64 Bytes)
	{
		constexpr double BytesPerKB = 1024.0;
		constexpr int32 Precision = 1;
		if (Bytes < BytesPerMB)
		{
			return FText::Format(LOCTEXT("KiloBytes", "{0} KB"), FText::AsNumber(FMath::CeilToInt32(Bytes / BytesPerKB)));
		}
		return FText::Format(LOCTEXT("MegaBytes", "{0} MB"), FormatMB(Bytes, Precision));
	}

	FText GetUsageText(const int32 Count)
	{
		if (Count <= 0)
		{
			return LOCTEXT("Unused", "not used");
		}
		return Count == 1 ? LOCTEXT("UsedOnce", "used once")
			: FText::Format(LOCTEXT("UsedMany", "used {0} times"), FText::AsNumber(Count));
	}

	bool IsSoundTrack(const EWorldBuilderFilmTrack Track)
	{
		return Track >= EWorldBuilderFilmTrack::Voice && Track <= EWorldBuilderFilmTrack::Sound;
	}

	bool HasFindableFile(const FString& Path)
	{
		return not Path.IsEmpty() && (WorldBuilderSoundReader::GetCanRead(Path)
			|| FPlatformFileManager::Get().GetPlatformFile().DirectoryExists(*Path));
	}

	/** @brief Draws the drop target at any width without stretching its dashes. */
	class SDropRim : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDropRim)
		{
		}
			SLATE_ATTRIBUTE(bool, Hot)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			M_Hot = Args._Hot;
		}

		virtual FVector2D ComputeDesiredSize(const float) const override
		{
			return FVector2D::ZeroVector;
		}

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Elements,
		                     const int32 Layer, const FWidgetStyle&, const bool) const override
		{
			const bool bIsHot = M_Hot.Get(false);
			constexpr float HotOpacity = 0.23f;
			constexpr float CoolOpacity = 0.06f;
			FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(), FCoreStyle::Get().GetBrush("WhiteBrush"),
			                           ESlateDrawEffect::None, Blue.CopyWithNewOpacity(bIsHot ? HotOpacity : CoolOpacity));
			const FVector2D Size = Geometry.GetLocalSize();
			constexpr double Inset = 1.0;
			const FVector2D UpperLeft(Inset, Inset);
			const FVector2D UpperRight(Size.X - Inset, Inset);
			const FVector2D LowerLeft(Inset, Size.Y - Inset);
			const FVector2D LowerRight(Size.X - Inset, Size.Y - Inset);
			const int32 RimLayer = Layer + 1;
			PaintEdge(Geometry, Elements, RimLayer, UpperLeft, UpperRight);
			PaintEdge(Geometry, Elements, RimLayer, LowerLeft, LowerRight);
			PaintEdge(Geometry, Elements, RimLayer, UpperLeft, LowerLeft);
			PaintEdge(Geometry, Elements, RimLayer, UpperRight, LowerRight);
			return RimLayer;
		}

	private:
		static void PaintEdge(const FGeometry& Geometry, FSlateWindowElementList& Elements, const int32 Layer,
		                      const FVector2D& From, const FVector2D& To)
		{
			const FVector2D Span = To - From;
			const double Length = Span.Size();
			const FVector2D Direction = Span.GetSafeNormal();
			constexpr double Dash = 5.0;
			constexpr double Step = 9.0;
			TArray<FVector2D> Stroke;
			Stroke.SetNumUninitialized(2);
			for (double Offset = 0.0; Offset < Length; Offset += Step)
			{
				Stroke[0] = From + Direction * Offset;
				Stroke[1] = From + Direction * FMath::Min(Offset + Dash, Length);
				FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), Stroke, ESlateDrawEffect::None, Blue, true);
			}
		}

		TAttribute<bool> M_Hot;
	};
}

void UW_WorldBuilderCuttingRoom::BindFileDrop(UWorldBuilderFileDrop& Drop)
{
	const TWeakObjectPtr<UW_WorldBuilderCuttingRoom> WeakThis(this);
	Drop.CanDrop = [WeakThis](const TArray<FString>& Paths, const FVector2D& Position)
	{
		const UW_WorldBuilderCuttingRoom* const Room = WeakThis.Get();
		return IsValid(Room) && Room->GetCanDropFiles(Paths, Position);
	};
	Drop.OnHover = [WeakThis](const TArray<FString>& Paths, const FVector2D& Position)
	{
		UW_WorldBuilderCuttingRoom* const Room = WeakThis.Get();
		if (not IsValid(Room))
		{
			return;
		}
		Room->HoverFiles(Paths, Position);
	};
	Drop.OnLeave = [WeakThis]
	{
		UW_WorldBuilderCuttingRoom* const Room = WeakThis.Get();
		if (not IsValid(Room))
		{
			return;
		}
		Room->LeaveFiles();
	};
	Drop.OnDrop = [WeakThis](const TArray<FString>& Paths, const FVector2D& Position)
	{
		UW_WorldBuilderCuttingRoom* const Room = WeakThis.Get();
		if (not IsValid(Room))
		{
			return;
		}
		Room->DropFiles(Paths, Position);
	};
}

bool UW_WorldBuilderCuttingRoom::GetCanDropFiles(const TArray<FString>& FilePaths, const FVector2D& ScreenPosition) const
{
	using namespace WorldBuilderCuttingRoomOwnSoundsPrivate;
	if (not GetIsReady() || GetIsPopupOpen() || M_Builder->GetIsDialogOpen() || M_Builder->GetIsLobbyOpen()
		|| M_Builder->GetIsShowingShots() || bM_ChoosingSoundFiles || not GetIsInRoom(ScreenPosition) || FilePaths.IsEmpty())
	{
		return false;
	}
	return not FilePaths.ContainsByPredicate([](const FString& Path) { return not HasFindableFile(Path); });
}

TOptional<EWorldBuilderFilmTrack> UW_WorldBuilderCuttingRoom::FindDropTrack(const FVector2D& ScreenPosition) const
{
	const TOptional<EWorldBuilderFilmTrack> Track = M_Widgets.Timeline->FindTrackAt(ScreenPosition);
	return Track.IsSet() && WorldBuilderCuttingRoomOwnSoundsPrivate::IsSoundTrack(*Track) ? Track : TOptional<EWorldBuilderFilmTrack>();
}

bool UW_WorldBuilderCuttingRoom::HoverFiles(const TArray<FString>& FilePaths, const FVector2D& ScreenPosition)
{
	using namespace WorldBuilderCuttingRoomOwnSoundsPrivate;
	if (not GetCanDropFiles(FilePaths, ScreenPosition))
	{
		LeaveFiles();
		return false;
	}
	const TOptional<float> Seconds = M_Widgets.Timeline->FindSecondsAt(ScreenPosition);
	if (not Seconds.IsSet())
	{
		LeaveFiles();
		ShowMine();
		bM_FilesOverPlate = true;
		return true;
	}
	const TOptional<EWorldBuilderFilmTrack> Track = FindDropTrack(ScreenPosition);
	const bool bOneFile = FilePaths.Num() == 1;
	FWorldBuilderTimelineGuest Guest;
	const FString FileName = bOneFile ? FPaths::GetCleanFilename(FilePaths[0]) : FString();
	Guest.Label = FText::FromString(FileName);
	if (Guest.Label.IsEmpty())
	{
		Guest.Label = bOneFile ? LOCTEXT("OneFile", "1 file")
			: FText::Format(LOCTEXT("DraggedFiles", "{0} files"), FText::AsNumber(FilePaths.Num()));
	}
	Guest.Track = Track.Get(bOneFile ? WorldBuilderSoundEdit::GuessTrack(FilePaths[0], FWorldBuilderSamples()) : EWorldBuilderFilmTrack::Sound);
	Guest.Seconds = PreviewSeconds;
	Guest.Snap = Film().SnapNew(*Seconds, Guest.Seconds);
	M_Widgets.Timeline->SetGuest(Guest);
	bM_FilesOverTimeline = true;
	bM_FilesOverPlate = false;
	return true;
}

void UW_WorldBuilderCuttingRoom::LeaveFiles()
{
	bM_FilesOverPlate = false;
	if (not bM_FilesOverTimeline)
	{
		return;
	}
	bM_FilesOverTimeline = false;
	M_Widgets.Timeline->SetGuest({});
}

void UW_WorldBuilderCuttingRoom::DropFiles(const TArray<FString>& FilePaths, const FVector2D& ScreenPosition)
{
	TOptional<float> Seconds = M_Widgets.Timeline->FindSecondsAt(ScreenPosition);
	if (Seconds.IsSet())
	{
		// Now, as the player sees it: the playhead or the film can be another one when the files are read.
		Seconds = Film().SnapNew(*Seconds, WorldBuilderCuttingRoomOwnSoundsPrivate::PreviewSeconds).Seconds;
	}
	ImportFiles(FilePaths, Seconds, FindDropTrack(ScreenPosition));
}

void UW_WorldBuilderCuttingRoom::ChooseSoundFiles()
{
	if (not GetIsReady() || GetIsPopupOpen() || M_Builder->GetIsDialogOpen())
	{
		return;
	}
	LeaveFiles();
	Pause();
	StopListening();
	const TGuardValue<bool> Choosing(bM_ChoosingSoundFiles, true);
	const TArray<FString> Paths = WorldBuilderFileDialog::ChooseSounds();
	ImportFiles(Paths, {}, {});
}

void UW_WorldBuilderCuttingRoom::ImportFiles(const TArray<FString>& FilePaths, const TOptional<float>& PiecesAt,
                                           const TOptional<EWorldBuilderFilmTrack>& Track)
{
	if (not GetIsReady() || GetIsPopupOpen() || M_Builder->GetIsDialogOpen() || FilePaths.IsEmpty())
	{
		return;
	}
	FWorldBuilderSoundImports& Imports = M_Builder->M_SoundImports;
	Imports.SetDocument(*M_Editor->GetDocument());
	M_Builder->ClearSoundImportMessage();
	const FText Error = Imports.Add(FilePaths, Track, PiecesAt, Film().GetFilm());
	if (not Error.IsEmpty())
	{
		M_Builder->ShowSoundImportMessage(Error);
	}
	ShowMine();
	bM_NeedsList = true;
}

bool UW_WorldBuilderCuttingRoom::GetIsImporting() const
{
	const UW_WorldBuilder* const Builder = M_Builder.Get();
	return IsValid(Builder) && Builder->M_SoundImports.GetIsImporting();
}

void UW_WorldBuilderCuttingRoom::UpdateOwnSounds()
{
	const FWorldBuilderDocument& Document = *M_Editor->GetDocument();
	FWorldBuilderSoundImports& Imports = M_Builder->M_SoundImports;
	if (Imports.SetDocument(Document))
	{
		ClearOwnSoundSelection();
		M_Builder->ClearSoundImportMessage();
		bM_NeedsList = true;
	}
	UpdateSoundWindow();
	if (Film().GetSelected().GetIsSet() || (not M_ChosenSoundId.IsEmpty() && not FindOwnSound(M_ChosenSoundId)))
	{
		ClearOwnSoundSelection();
	}
	const bool bIsCovered = GetIsPopupOpen() || M_Builder->GetIsDialogOpen();
	if (bIsCovered)
	{
		LeaveFiles();
	}
	const bool bCanCommit = not bIsCovered && M_Drag.Item == INDEX_NONE && not GetIsDragging() && not M_Builder->GetIsTyping();
	const FWorldBuilderSoundImportsUpdate Result = Imports.Update(Document, M_Editor->GetMission(), bCanCommit);
	bM_NeedsList = bM_NeedsList || Result.bLinesChanged;
	if (not Result.Messages.IsEmpty())
	{
		ShowMine();
		M_Builder->ShowSoundImportMessage(Result.Messages.Last());
	}
	if (Result.SelectedId.IsEmpty())
	{
		return;
	}
	ShowMine();
	MakeLibrary();
	SelectOwnSound(Result.SelectedId);
	if (not M_Found.Contains(M_ChosenItem))
	{
		SearchLibrary(FString());
	}
}

void UW_WorldBuilderCuttingRoom::ShowMine()
{
	if (bM_ShowsMine)
	{
		return;
	}
	bM_ShowsMine = true;
	M_Track.Reset();
	SearchLibrary(M_Search);
}

void UW_WorldBuilderCuttingRoom::FindLibraryItems()
{
	M_Found = WorldBuilderFilmLibrary::Search(M_Library, M_Search, M_Track);
	if (bM_ShowsMine)
	{
		M_Found.RemoveAll([this](const int32 Item) { return not WorldBuilderOwnSounds::GetIsOwnId(M_Library[Item].Clip.SoundId); });
	}
	if (not M_ChosenSoundId.IsEmpty())
	{
		M_ChosenItem = M_Library.IndexOfByPredicate([this](const FWorldBuilderLibraryItem& Item)
		{
			return Item.Clip.SoundId.Equals(M_ChosenSoundId, ESearchCase::CaseSensitive);
		});
	}
}

void UW_WorldBuilderCuttingRoom::BuildMineTab(UHorizontalBox& Tabs)
{
	using namespace WorldBuilderCuttingRoomOwnSoundsPrivate;
	UVerticalBox* const Cell = WidgetTree->ConstructWidget<UVerticalBox>();
	constexpr bool bHasFrame = true;
	constexpr bool bIsActive = false;
	constexpr bool bCanClick = true;
	M_Widgets.Mine = WidgetTree->ConstructWidget<UWorldBuilderPictureButton>();
	M_Widgets.Mine->InitLook(bHasFrame);
	M_Widgets.Mine->SetContent(Parts().Steel().MakeText(LOCTEXT("Mine", "Mine"), RTSSteel::SmallSize, M_Skin.Bright(), true));
	M_Widgets.Mine->ShowState(bIsActive, bCanClick);
	M_Widgets.Mine->InitAction([this] { ShowMine(); });
	Cell->AddChildToVerticalBox(Parts().MakeSized(*M_Widgets.Mine, 0.f, TabHeight));
	UBorder* const Stripe = WidgetTree->ConstructWidget<UBorder>();
	Stripe->SetBrushColor(Blue);
	Cell->AddChildToVerticalBox(Parts().MakeSized(*Stripe, 0.f, StripeHeight));
	UHorizontalBoxSlot* const TabSlot = Tabs.AddChildToHorizontalBox(Cell);
	constexpr float MineShare = 1.6f;
	FSlateChildSize Share(ESlateSizeRule::Fill);
	Share.Value = MineShare;
	TabSlot->SetSize(Share);
	TabSlot->SetPadding(FMargin(TabGap, 0.f, 0.f, 0.f));
}

UWidget* UW_WorldBuilderCuttingRoom::MakeDropPlate()
{
	using namespace WorldBuilderCuttingRoomOwnSoundsPrivate;
	UOverlay* const Layers = WidgetTree->ConstructWidget<UOverlay>();
	UNativeWidgetHost* const Rim = WidgetTree->ConstructWidget<UNativeWidgetHost>();
	const TWeakObjectPtr<UW_WorldBuilderCuttingRoom> WeakThis(this);
	Rim->SetContent(SNew(SDropRim).Hot_Lambda([WeakThis]
	{
		const UW_WorldBuilderCuttingRoom* const Room = WeakThis.Get();
		return IsValid(Room) && Room->bM_FilesOverPlate;
	}));
	Rim->SetVisibility(ESlateVisibility::HitTestInvisible);
	Rim->ForceVolatile(true);
	UOverlaySlot* const RimSlot = Layers->AddChildToOverlay(Rim);
	RimSlot->SetHorizontalAlignment(HAlign_Fill);
	RimSlot->SetVerticalAlignment(VAlign_Fill);
	UVerticalBox* const Content = WidgetTree->ConstructWidget<UVerticalBox>();
	UOverlaySlot* const ContentSlot = Layers->AddChildToOverlay(Content);
	ContentSlot->SetHorizontalAlignment(HAlign_Center);
	ContentSlot->SetVerticalAlignment(VAlign_Center);
	UTextBlock* const Caption = Parts().Steel().MakeText(LOCTEXT("DropHere", "Drop sound files here"), RTSSteel::SmallSize, M_Skin.Bright(), true);
	Caption->SetJustification(ETextJustify::Center);
	Content->AddChildToVerticalBox(Caption);
	UWorldBuilderButton* const Choose = Parts().MakeButton(LOCTEXT("ChooseFiles", "Choose files"), false,
		[this] { RunNextTick([this] { ChooseSoundFiles(); }); });
	UVerticalBoxSlot* const ChooseSlot = Content->AddChildToVerticalBox(Choose);
	ChooseSlot->SetHorizontalAlignment(HAlign_Center);
	ChooseSlot->SetPadding(FMargin(0.f, ControlGap, 0.f, 0.f));
	return Layers;
}

void UW_WorldBuilderCuttingRoom::BuildMineFooter(UVerticalBox& Body)
{
	using namespace WorldBuilderCuttingRoomOwnSoundsPrivate;
	M_Widgets.MineFooter = WidgetTree->ConstructWidget<UVerticalBox>();
	M_Widgets.MineFooter->SetVisibility(ESlateVisibility::Collapsed);
	M_Widgets.DropPlate = WidgetTree->ConstructWidget<USizeBox>();
	M_Widgets.DropPlate->SetHeightOverride(PlateHeight);
	M_Widgets.DropPlate->SetContent(MakeDropPlate());
	Parts().AddSpaced(*M_Widgets.MineFooter, *M_Widgets.DropPlate, Gap);
	UHorizontalBox* const Usage = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* const Label = Parts().Steel().MakeText(LOCTEXT("MapSounds", "Sounds in this map"), RTSSteel::SmallSize, M_Skin.Muted());
	Usage->AddChildToHorizontalBox(Label)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	M_Widgets.SoundBytes = Parts().Steel().MakeText(FText(), RTSSteel::SmallSize, M_Skin.Bright(), true);
	Usage->AddChildToHorizontalBox(M_Widgets.SoundBytes);
	Parts().AddSpaced(*M_Widgets.MineFooter, *Usage, Gap);
	M_Widgets.SoundUsage = WidgetTree->ConstructWidget<UProgressBar>();
	FProgressBarStyle Look = M_Widgets.SoundUsage->GetWidgetStyle();
	Look.SetBackgroundImage(RTSSteel::RoundedBrush(RTSSteel::PlainFill, M_Skin.Muted().GetSpecifiedColor()));
	Look.SetFillImage(RTSSteel::RoundedBrush(FLinearColor::White, FLinearColor::Transparent));
	M_Widgets.SoundUsage->SetWidgetStyle(Look);
	Parts().AddSpaced(*M_Widgets.MineFooter, *Parts().MakeSized(*M_Widgets.SoundUsage, 0.f, UsageBarHeight), ControlGap);
	Body.AddChildToVerticalBox(M_Widgets.MineFooter);
}

void UW_WorldBuilderCuttingRoom::RefreshMine()
{
	using namespace WorldBuilderCuttingRoomOwnSoundsPrivate;
	const ESlateVisibility Wanted = bM_ShowsMine ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (M_Widgets.MineFooter->GetVisibility() != Wanted)
	{
		M_Widgets.MineFooter->SetVisibility(Wanted);
		constexpr bool bCanClick = true;
		M_Widgets.Mine->ShowState(bM_ShowsMine, bCanClick);
	}
	if (not bM_ShowsMine)
	{
		return;
	}
	const FGeometry& Geometry = GetCachedGeometry();
	const double LayoutHeight = Geometry.GetLocalSize().Y;
	const double ScreenHeight = Geometry.LocalToAbsolute(FVector2D(0.0, LayoutHeight)).Y
		- Geometry.LocalToAbsolute(FVector2D::ZeroVector).Y;
	const bool bCompact = ScreenHeight <= CompactScreenHeight || LayoutHeight < CompactLayoutHeight;
	if (bCompact != bM_UsesCompactDropPlate)
	{
		bM_UsesCompactDropPlate = bCompact;
		M_Widgets.DropPlate->SetHeightOverride(bCompact ? CompactPlateHeight : PlateHeight);
	}
	const int64 Bytes = WorldBuilderOwnSounds::CountBytes(Mission().OwnSounds);
	if (Bytes == M_LastSoundBytes)
	{
		return;
	}
	M_LastSoundBytes = Bytes;
	constexpr int64 Capacity = WorldBuilderOwnSoundLimits::MaxMapBytes;
	constexpr int32 UsedPrecision = 1;
	constexpr int32 CapacityPrecision = 0;
	const float Share = static_cast<float>(Bytes) / static_cast<float>(Capacity);
	M_Widgets.SoundBytes->SetText(FText::Format(LOCTEXT("MapSoundBytes", "{0} / {1} MB"),
		FormatMB(Bytes, UsedPrecision), FormatMB(Capacity, CapacityPrecision)));
	M_Widgets.SoundUsage->SetPercent(FMath::Clamp(Share, 0.f, 1.f));
	M_Widgets.SoundUsage->SetFillColorAndOpacity(Share > UsageWarning ? M_Skin.Warning().GetSpecifiedColor() : Blue);
}

void UW_WorldBuilderCuttingRoom::AddImportLines()
{
	const TArray<FWorldBuilderSoundImportLine> Lines = M_Builder->M_SoundImports.GetLines();
	TArray<FWorldBuilderLibraryItem> Entries;
	for (const FWorldBuilderSoundImportLine& Line : Lines)
	{
		FWorldBuilderLibraryItem& Entry = Entries.AddDefaulted_GetRef();
		Entry.Name = Line.Name.IsEmpty() ? LOCTEXT("Import", "Import") : FText::FromString(Line.Name);
		Entry.Track = Line.Track;
	}
	const TArray<int32> Found = WorldBuilderFilmLibrary::Search(Entries, M_Search, {});
	M_VisibleImportLines = Found.Num();
	for (const int32 Index : Found)
	{
		constexpr bool bIsChosen = false;
		M_Rows.AddRow(WorldBuilderCuttingRoomOwnSoundsPrivate::RowHeight, [this, Line = Lines[Index]] { AddImportLine(Line); }, bIsChosen);
	}
}

void UW_WorldBuilderCuttingRoom::AddImportLine(const FWorldBuilderSoundImportLine& Line)
{
	using namespace WorldBuilderCuttingRoomOwnSoundsPrivate;
	const bool bFailed = not Line.Error.IsEmpty();
	const FText Name = Line.Name.IsEmpty() ? LOCTEXT("Import", "Import") : FText::FromString(Line.Name);
	const FSlateColor Color = bFailed ? M_Skin.Warning() : M_Skin.Muted();
	const int64 Key = Line.Key;
	UWorldBuilderButton* const Button = WidgetTree->ConstructWidget<UWorldBuilderButton>();
	const FSlateBrush Empty = RTSSteel::EmptyBrush();
	constexpr float HoverOpacity = 0.12f;
	const FSlateBrush Hover = bFailed ? RTSSteel::RoundedBrush(Color.GetSpecifiedColor().CopyWithNewOpacity(HoverOpacity),
		FLinearColor::Transparent) : Empty;
	Button->SetStyle(RTSSteel::ButtonLook(Empty, Hover, Hover));
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UBorder* const Stripe = WidgetTree->ConstructWidget<UBorder>();
	Stripe->SetBrushColor(bFailed ? Color.GetSpecifiedColor() : UWorldBuilderTimeline::GetTrackColor(Line.Track));
	Row->AddChildToHorizontalBox(Parts().MakeSized(*Stripe, StripeWidth, ImportStripeHeight))->SetVerticalAlignment(VAlign_Center);
	UTextBlock* const Text = Parts().Steel().MakeText(Name, RTSSteel::SmallSize, Color);
	Text->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Text->SetClipping(EWidgetClipping::ClipToBounds);
	UHorizontalBoxSlot* const TextSlot = Row->AddChildToHorizontalBox(Text);
	TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TextSlot->SetPadding(FMargin(ImportNameGap, 0.f, Gap, 0.f));
	TextSlot->SetVerticalAlignment(VAlign_Center);
	const FText Status = bFailed ? LOCTEXT("Failed", "Failed") : LOCTEXT("Pending", "...");
	Row->AddChildToHorizontalBox(Parts().Steel().MakeText(Status, RTSSteel::SmallSize, Color))->SetVerticalAlignment(VAlign_Center);
	UWidget* const Sized = Parts().MakeSized(*Row, 0.f, RowHeight);
	Button->SetContent(Sized);
	if (UButtonSlot* const RowSlot = Cast<UButtonSlot>(Sized->Slot))
	{
		RowSlot->SetPadding(RowPadding);
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
	}
	if (bFailed)
	{
		Parts().AddTip(*Button, Line.Error);
		Button->InitAction([this, Key] { RunNextTick([this, Key] { DismissImportLine(Key); }); });
	}
	M_Widgets.List->AddChild(Button);
}

void UW_WorldBuilderCuttingRoom::DismissImportLine(const int64 Key)
{
	FWorldBuilderSoundImports& Imports = M_Builder->M_SoundImports;
	if (not Imports.DismissFailure(Key))
	{
		return;
	}
	bM_NeedsList = true;
	const FText Message = Imports.GetLatestFailureMessage();
	if (Message.IsEmpty())
	{
		M_Builder->ClearSoundImportMessage();
		return;
	}
	M_Builder->ShowSoundImportMessage(Message);
}

const FWorldBuilderOwnSound* UW_WorldBuilderCuttingRoom::FindOwnSound(const FString& Id) const
{
	return Id.IsEmpty() ? nullptr : WorldBuilderOwnSounds::Find(Mission().OwnSounds, Id);
}

const FWorldBuilderOwnSound* UW_WorldBuilderCuttingRoom::GetSelectedOwnSound() const
{
	return Film().GetSelected().GetIsSet() ? nullptr : FindOwnSound(M_ChosenSoundId);
}

bool UW_WorldBuilderCuttingRoom::SelectOwnSound(const FString& Id)
{
	if (not GetIsReady() || not FindOwnSound(Id))
	{
		return false;
	}
	if (not M_ChosenSoundId.Equals(Id, ESearchCase::CaseSensitive))
	{
		M_LastClickSeconds = 0.0;
	}
	M_ChosenSoundId = Id;
	Film().ClearSelection();
	FindLibraryItems();
	bM_RevealOwnSound = true;
	bM_NeedsList = true;
	return true;
}

void UW_WorldBuilderCuttingRoom::ClearOwnSoundSelection()
{
	if (M_ChosenSoundId.IsEmpty())
	{
		return;
	}
	M_ChosenSoundId.Reset();
	M_ChosenItem = INDEX_NONE;
	M_LastClickSeconds = 0.0;
	bM_RevealOwnSound = false;
	bM_NeedsList = true;
}

void UW_WorldBuilderCuttingRoom::BuildOwnSoundSettings(UPanelWidget& Body, const FWorldBuilderOwnSound& Sound)
{
	using namespace WorldBuilderCuttingRoomOwnSoundsPrivate;
	M_Widgets.SettingsNote->SetText(LOCTEXT("Sounds", "Sounds"));
	const FString Id = Sound.Id;
	UWorldBuilderField* const Name = Parts().MakeField(FText::FromString(Sound.Name));
	Name->SetHintText(LOCTEXT("Name", "Name"));
	Name->InitAction(WorldBuilderOwnSoundLimits::MaxNameLength, [this, Id](const FText& Text)
	{
		constexpr bool bIsFinal = false;
		Film().EditOwnSound(Id, LOCTEXT("Rename", "Rename sound"),
			[&Text](FWorldBuilderOwnSound& Edited) { Edited.Name = Text.ToString(); }, bIsFinal);
	}, [this] { M_Editor->GetMission().FinishEdit(); });
	Body.AddChild(Parts().MakeSized(*Name, 0.f, NameHeight));
	AddOwnSoundTracks(Body, Sound);
	FWorldBuilderSliderSetup Volume;
	Volume.Label = LOCTEXT("Volume", "Volume");
	Volume.Max = WorldBuilderFilmLimits::MaxVolume;
	Volume.Value = Sound.Volume;
	Volume.Format = WorldBuilderPanelParts::FormatPercent;
	Volume.Action = [this, Id](const float Value, const bool bIsFinal)
	{
		Film().EditOwnSound(Id, LOCTEXT("SoundVolume", "Sound volume"), [Value](FWorldBuilderOwnSound& Edited)
		{
			Edited.Volume = Value;
		}, bIsFinal);
	};
	Parts().AddSlider(Body, Volume);
	AddOwnSoundActions(Body, Sound);
}

void UW_WorldBuilderCuttingRoom::AddOwnSoundTracks(UPanelWidget& Body, const FWorldBuilderOwnSound& Sound)
{
	const FString Id = Sound.Id;
	const auto MakeTrack = [this, &Id, &Sound](const EWorldBuilderFilmTrack Track, const FText& Label, const TCHAR* const Icon)
	{
		return Parts().MakePictureTextButton(Label, LoadIcon(Icon), Track == Sound.Track, [this, Id, Track]
		{
			Film().EditOwnSound(Id, LOCTEXT("SoundTrack", "Move sound"), [Track](FWorldBuilderOwnSound& Edited) { Edited.Track = Track; });
		});
	};
	Parts().AddButtonRow(Body, {
		MakeTrack(EWorldBuilderFilmTrack::Voice, LOCTEXT("Voice", "Voice"), TEXT("FilmVoice")),
		MakeTrack(EWorldBuilderFilmTrack::Music, LOCTEXT("Music", "Music"), TEXT("FilmMusic")),
		MakeTrack(EWorldBuilderFilmTrack::Sound, LOCTEXT("Sound", "Sound"), TEXT("FilmSound"))
	});
}

void UW_WorldBuilderCuttingRoom::AddOwnSoundActions(UPanelWidget& Body, const FWorldBuilderOwnSound& Sound)
{
	using namespace WorldBuilderCuttingRoomOwnSoundsPrivate;
	const FText Size = FormatSize(Sound.Data ? Sound.Data->GetBytes() : 0);
	const FText Usage = GetUsageText(WorldBuilderOwnSounds::CountUses(Mission(), Sound.Id));
	const FText Detail = FText::Format(LOCTEXT("Usage", "{0}, {1}"), Size, Usage);
	UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UTextBlock* const Text = Parts().Steel().MakeText(Detail, RTSSteel::SmallSize, M_Skin.Muted());
	Text->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	UHorizontalBoxSlot* const DetailSlot = Row->AddChildToHorizontalBox(Text);
	DetailSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	DetailSlot->SetVerticalAlignment(VAlign_Center);
	const FString Id = Sound.Id;
	UWorldBuilderButton* const Edit = Parts().MakeButton(LOCTEXT("Edit", "Edit"), false,
		[this, Id] { RunNextTick([this, Id] { OpenSoundWindow(Id); }); });
	UWorldBuilderButton* const Remove = Parts().MakeButton(LOCTEXT("Remove", "Remove"), false, [this, Id]
	{
		RunNextTick([this, Id]
		{
			if (M_ChosenSoundId.Equals(Id, ESearchCase::CaseSensitive))
			{
				RemoveOwnSound();
			}
		});
	});
	Row->AddChildToHorizontalBox(Edit)->SetPadding(FMargin(ControlGap, 0.f, 0.f, 0.f));
	Row->AddChildToHorizontalBox(Remove)->SetPadding(FMargin(ControlGap, 0.f, 0.f, 0.f));
	Parts().AddSpaced(Body, *Row, ControlGap);
}

void UW_WorldBuilderCuttingRoom::RemoveOwnSound()
{
	const FWorldBuilderOwnSound* const Sound = GetSelectedOwnSound();
	if (not Sound)
	{
		return;
	}
	const FString Id = Sound->Id;
	const int32 Count = WorldBuilderOwnSounds::CountUses(Mission(), Id);
	StopListening();
	M_Editor->GetMission().FinishEdit();
	Film().RemoveOwnSound(Id);
	ClearOwnSoundSelection();
	if (Count == 0)
	{
		M_Builder->ShowMessage(LOCTEXT("Removed", "Removed sound"));
	}
	else
	{
		const FText Removed = Count == 1 ? LOCTEXT("RemovedOne", "Removed with one piece")
			: FText::Format(LOCTEXT("RemovedMany", "Removed with {0} pieces"), FText::AsNumber(Count));
		M_Builder->ShowMessage(Removed);
	}
}

bool UW_WorldBuilderCuttingRoom::OpenSoundWindow(const FString& Id)
{
	if (not GetIsReady() || GetIsPopupOpen() || M_Builder->GetIsDialogOpen())
	{
		return false;
	}
	const FWorldBuilderOwnSound* const Sound = FindOwnSound(Id);
	if (not Sound)
	{
		return false;
	}
	const FWorldBuilderOwnSound SoundCopy = *Sound;
	UW_WorldBuilderSoundWindow* const Window = CreateWidget<UW_WorldBuilderSoundWindow>(this, UW_WorldBuilderSoundWindow::StaticClass());
	if (not IsValid(Window))
	{
		return false;
	}
	LeaveFiles();
	StopDrag();
	StopListening();
	Pause();
	M_Editor->GetMission().FinishEdit();
	M_WindowSoundId = Id;
	M_WindowDocument = M_Editor->GetDocument();
	M_WindowDocumentId = M_WindowDocument->Header.Id;
	M_SoundWindow = Window;
	Window->InitWindow(M_Skin, SoundCopy, M_Builder->M_SoundImports.FindOrigin(Id));
	BindSoundWindow(*Window);
	M_Builder->AddSoundWindow(*Window);
	FSlateApplication::Get().ReleaseAllPointerCapture();
	Window->SetIsFocusable(true);
	Window->SetKeyboardFocus();
	return true;
}

void UW_WorldBuilderCuttingRoom::BindSoundWindow(UW_WorldBuilderSoundWindow& Window)
{
	const TWeakObjectPtr<UW_WorldBuilderCuttingRoom> WeakThis(this);
	const TWeakObjectPtr<UW_WorldBuilderSoundWindow> WeakWindow(&Window);
	Window.OnCancel = [WeakThis, WeakWindow]
	{
		UW_WorldBuilderCuttingRoom* const Room = WeakThis.Get();
		if (not IsValid(Room) || Room->GetSoundWindow() != WeakWindow.Get())
		{
			return;
		}
		Room->CancelSoundWindow();
	};
	Window.OnAccept = [WeakThis, WeakWindow](const FWorldBuilderSoundWindowResult& Result)
	{
		UW_WorldBuilderCuttingRoom* const Room = WeakThis.Get();
		if (not IsValid(Room))
		{
			return;
		}
		Room->RunNextTick([Room, WeakWindow, Result]
		{
			if (WeakWindow.Get() && Room->GetSoundWindow() == WeakWindow.Get())
			{
				Room->AcceptSoundWindow(Result);
			}
		});
	};
}

bool UW_WorldBuilderCuttingRoom::GetIsEditingSoundInMap() const
{
	const FWorldBuilderDocument* const Document = M_Editor->GetDocument();
	return Document && Document == M_WindowDocument && Document->Header.Id == M_WindowDocumentId && FindOwnSound(M_WindowSoundId);
}

void UW_WorldBuilderCuttingRoom::UpdateSoundWindow()
{
	UW_WorldBuilderSoundWindow* const Window = GetSoundWindow();
	if (not IsValid(Window))
	{
		return;
	}
	if (not GetIsEditingSoundInMap())
	{
		CloseSoundWindow();
		M_Builder->ShowMessage(LOCTEXT("SoundGone", "This sound left the map."), true);
		return;
	}
	if (not FApp::CanEverRender())
	{
		Window->UpdateWidgets();
	}
}

void UW_WorldBuilderCuttingRoom::AcceptSoundWindow(const FWorldBuilderSoundWindowResult& Result)
{
	UW_WorldBuilderSoundWindow* const Window = GetSoundWindow();
	if (not IsValid(Window) || bM_CancelsSoundWindow)
	{
		return;
	}
	if (not GetIsEditingSoundInMap())
	{
		UpdateSoundWindow();
		return;
	}
	const FString Id = M_WindowSoundId;
	const FWorldBuilderOwnSound& Sound = Result.Sound;
	const bool bSameId = Id.Equals(Sound.Id, ESearchCase::CaseSensitive);
	FText Error;
	if (bSameId)
	{
		Film().EditOwnSound(Id, LOCTEXT("Change", "Edit sound"), [&Sound](FWorldBuilderOwnSound& Edited) { Edited = Sound; });
	}
	else if (not Film().ReplaceOwnSound(Id, Sound, Result.StartMoved, Error))
	{
		Window->ShowError(Error);
		return;
	}
	if (Result.Origin.IsSet())
	{
		M_Builder->M_SoundImports.KeepOrigin(Sound.Id, *Result.Origin);
	}
	if (M_ChosenSoundId.Equals(Id, ESearchCase::CaseSensitive))
	{
		SelectOwnSound(Sound.Id);
	}
	CloseSoundWindow();
}

void UW_WorldBuilderCuttingRoom::CancelSoundWindow()
{
	if (bM_CancelsSoundWindow)
	{
		return;
	}
	// A pack may have finished while Escape was coming through the input queue.
	bM_CancelsSoundWindow = true;
	const TWeakObjectPtr<UW_WorldBuilderSoundWindow> WeakWindow(GetSoundWindow());
	RunNextTick([this, WeakWindow]
	{
		if (WeakWindow.Get() && GetSoundWindow() == WeakWindow.Get())
		{
			CloseSoundWindow();
		}
	});
}

void UW_WorldBuilderCuttingRoom::CloseSoundWindow()
{
	UW_WorldBuilderSoundWindow* const Window = GetSoundWindow();
	if (not IsValid(Window))
	{
		return;
	}
	M_SoundWindow = nullptr;
	bM_CancelsSoundWindow = false;
	M_WindowSoundId.Reset();
	M_WindowDocument = nullptr;
	M_WindowDocumentId.Invalidate();
	Window->RemoveFromParent();
	AWorldBuilderController* const Controller = M_Controller.Get();
	if (not IsValid(Controller))
	{
		return;
	}
	Controller->FocusGame();
}

bool UW_WorldBuilderCuttingRoom::HandleSoundWindowKey(const FKey& Key, const bool bIsRepeat)
{
	UW_WorldBuilderSoundWindow* const Window = GetSoundWindow();
	if (not IsValid(Window))
	{
		return false;
	}
	if (Key == EKeys::Escape)
	{
		CancelSoundWindow();
		return true;
	}
	if (Key == EKeys::SpaceBar && not bIsRepeat)
	{
		Window->TogglePlay();
	}
	return Key == EKeys::SpaceBar;
}

#undef LOCTEXT_NAMESPACE
