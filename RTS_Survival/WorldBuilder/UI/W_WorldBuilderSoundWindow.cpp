// Copyright (C) Bas Blokzijl - All rights reserved.

#include "W_WorldBuilderSoundWindow.h"

#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSampleWave.h"
#include "RTS_Survival/WorldBuilder/Sounds/WorldBuilderSoundFinder.h"
#include "WorldBuilderControls.h"
#include "WorldBuilderNumberRow.h"
#include "WorldBuilderSoundTrim.h"
#include "WorldBuilderTimeline.h"

#define LOCTEXT_NAMESPACE "WorldBuilderSoundWindow"

namespace WorldBuilderSoundWindowPrivate
{
	using namespace WorldBuilderOwnSoundLimits;

	const FVector2D WindowSize(760.0, 560.0);
	constexpr FLinearColor CoverColor(0.f, 0.f, 0.f, 0.72f);
	constexpr float RowGap = 9.f;
	constexpr float ColumnGap = 12.f;
	constexpr float StripeHeight = 3.f;
	constexpr float ActionHeight = 38.f;
	constexpr float CancelWidth = 142.f;
	constexpr float ApplyWidth = 164.f;
	constexpr float VolumeStep = 0.01f;
	constexpr float Pitch = 1.f;
	constexpr int32 TenthsPerSecond = 10;
	constexpr int32 SecondsPerMinute = 60;
	constexpr EWorldBuilderFilmTrack Tracks[] = {EWorldBuilderFilmTrack::Voice, EWorldBuilderFilmTrack::Music, EWorldBuilderFilmTrack::Sound};

	UTexture2D* LoadIcon(const TCHAR* const Name)
	{
		const FString Short = FString::Printf(TEXT("T_WB_%s"), Name);
		return LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/RTS_Survival/WorldBuilder/EditorIcons/%s.%s"), *Short, *Short));
	}

	FText FormatTime(const int32 Frames)
	{
		const int32 Tenths = FMath::RoundToInt(static_cast<double>(FMath::Max(0, Frames)) * TenthsPerSecond / SampleRate);
		const int32 Seconds = Tenths / TenthsPerSecond;
		return FText::FromString(FString::Printf(TEXT("%d:%02d.%d"), Seconds / SecondsPerMinute, Seconds % SecondsPerMinute,
			Tenths % TenthsPerSecond));
	}

	FText FormatFade(const float Seconds)
	{
		FNumberFormattingOptions Format;
		Format.MaximumFractionalDigits = 1;
		return FText::Format(LOCTEXT("SecondsFormat", "{0} s"), FText::AsNumber(Seconds, &Format));
	}

	FText PlayTip(const bool bIsPlaying)
	{
		return bIsPlaying ? LOCTEXT("Pause", "Pause") : LOCTEXT("Play", "Play");
	}

	UVerticalBox* AddColumn(UHorizontalBox& Row, const FWorldBuilderParts& Parts, const float Left)
	{
		UVerticalBox* const Column = Parts.Tree.ConstructWidget<UVerticalBox>();
		UHorizontalBoxSlot* const Slot = Row.AddChildToHorizontalBox(Column);
		Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Slot->SetPadding(FMargin(Left, 0.f, 0.f, 0.f));
		return Column;
	}
}

void UW_WorldBuilderSoundWindow::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetVisibility(ESlateVisibility::Visible);
}

void UW_WorldBuilderSoundWindow::InitWindow(const FRTSSteelSkin& Skin, const FWorldBuilderOwnSound& Sound,
                                           const TOptional<FWorldBuilderSoundOrigin>& Origin)
{
	StopListening();
	M_Listen = {};
	M_NextTick.Reset();
	bM_Closed = false;
	M_Skin = Skin;
	M_MapError = FText::GetEmpty();
	M_Change.Begin(Sound, Origin);
	BuildWindow();
	RefreshControls();
}

void UW_WorldBuilderSoundWindow::BuildWindow()
{
	using namespace WorldBuilderSoundWindowPrivate;
	if (not IsValid(WidgetTree))
	{
		return;
	}
	const FWorldBuilderParts Parts{*WidgetTree, M_Skin};
	UBorder* const Cover = WidgetTree->ConstructWidget<UBorder>();
	Cover->SetBrushColor(CoverColor);
	Cover->SetHorizontalAlignment(HAlign_Center);
	Cover->SetVerticalAlignment(VAlign_Center);
	Cover->SetVisibility(ESlateVisibility::Visible);
	WidgetTree->RootWidget = Cover;
	UVerticalBox* Body = nullptr;
	Cover->SetContent(Parts.Steel().MakePanel(LOCTEXT("Title", "Edit sound"), FText(), WindowSize, Body));
	M_EditBody = WidgetTree->ConstructWidget<UVerticalBox>();
	Body->AddChildToVerticalBox(M_EditBody)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	BuildName(*M_EditBody, Parts);
	BuildWave(*M_EditBody, Parts);
	BuildTransport(*M_EditBody, Parts);
	BuildRows(*M_EditBody, Parts);
	M_LevelPanel = WidgetTree->ConstructWidget<UVerticalBox>();
	M_EditBody->AddChildToVerticalBox(M_LevelPanel)->SetPadding(FMargin(0.f, RowGap, 0.f, 0.f));
	M_CheckPanel = WidgetTree->ConstructWidget<UVerticalBox>();
	M_EditBody->AddChildToVerticalBox(M_CheckPanel);
	BuildFooter(*Body, Parts);
	bM_RebuildLevels = true;
	bM_RefreshChoices = true;
}

void UW_WorldBuilderSoundWindow::BuildName(UVerticalBox& Body, const FWorldBuilderParts& Parts)
{
	using namespace WorldBuilderSoundWindowPrivate;
	UHorizontalBox* const Row = Parts.Tree.ConstructWidget<UHorizontalBox>();
	UHorizontalBoxSlot* const Label = Row->AddChildToHorizontalBox(
		Parts.Steel().MakeText(LOCTEXT("Name", "Name"), RTSSteel::SmallSize, M_Skin.Muted()));
	Label->SetVerticalAlignment(VAlign_Center);
	Label->SetPadding(FMargin(0.f, 0.f, ColumnGap, 0.f));
	M_Name = Parts.MakeField(FText::FromString(M_Change.GetSettings().Name));
	M_Name->InitAction(MaxNameLength, [Weak = TWeakObjectPtr<UW_WorldBuilderSoundWindow>(this)](const FText& Text)
	{
		UW_WorldBuilderSoundWindow* const Self = Weak.Get();
		if (not Self)
		{
			return;
		}
		Self->M_Change.Change([&Text](FWorldBuilderImportSettings& Settings) { Settings.Name = Text.ToString(); });
		Self->M_MapError = FText::GetEmpty();
	}, [] {});
	Row->AddChildToHorizontalBox(M_Name)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Body.AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 0.f, 0.f, RowGap));
}

void UW_WorldBuilderSoundWindow::BuildWave(UVerticalBox& Body, const FWorldBuilderParts& Parts)
{
	M_Wave = Parts.Tree.ConstructWidget<UWorldBuilderSoundTrim>();
	M_Wave->OnTrim = [Weak = TWeakObjectPtr<UW_WorldBuilderSoundWindow>(this)](const FWorldBuilderSampleRange Range)
	{
		if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
		{
			Self->RunNextTick([Self, Range] { Self->SetRange(Range); });
		}
	};
	M_Wave->OnListen = [Weak = TWeakObjectPtr<UW_WorldBuilderSoundWindow>(this)](const int32 Frame)
	{
		if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
		{
			Self->RunNextTick([Self, Frame] { Self->StartListening(Frame); });
		}
	};
	Body.AddChildToVerticalBox(M_Wave)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
}

void UW_WorldBuilderSoundWindow::BuildTransport(UVerticalBox& Body, const FWorldBuilderParts& Parts)
{
	using namespace WorldBuilderSoundWindowPrivate;
	const TWeakObjectPtr<UW_WorldBuilderSoundWindow> Weak(this);
	M_PlayIcon = LoadIcon(TEXT("FilmPlay"));
	M_PauseIcon = LoadIcon(TEXT("FilmPause"));
	bM_ShowPause = false;
	UTextBlock* Tip = nullptr;
	UWorldBuilderPictureButton* const Play = Parts.MakePictureButton(PlayTip(false), nullptr, true, [Weak]
	{
		if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
		{
			Self->RunNextTick([Self] { Self->TogglePlay(); });
		}
	}, &Tip);
	M_PlayTip = Tip;
	M_PlayPicture = Parts.Steel().MakeImage(RTSSteel::WholeBrush(M_PlayIcon));
	Play->SetContent(Parts.MakeSized(*M_PlayPicture, ActionHeight, ActionHeight));
	UHorizontalBox* const Row = Parts.Tree.ConstructWidget<UHorizontalBox>();
	Row->AddChildToHorizontalBox(Play);
	M_Time = Parts.Steel().MakeText(FText(), RTSSteel::SmallSize, M_Skin.Bright(), true);
	UHorizontalBoxSlot* const Time = Row->AddChildToHorizontalBox(M_Time);
	Time->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Time->SetVerticalAlignment(VAlign_Center);
	Time->SetPadding(FMargin(ColumnGap, 0.f, 0.f, 0.f));
	Row->AddChildToHorizontalBox(Parts.MakeButton(LOCTEXT("Silence", "Cut off the silence"), false, [Weak]
	{
		if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
		{
			Self->RunNextTick([Self] { Self->CutOffSilence(); });
		}
	}));
	Body.AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, RowGap, 0.f, RowGap));
}

void UW_WorldBuilderSoundWindow::BuildRows(UVerticalBox& Body, const FWorldBuilderParts& Parts)
{
	using namespace WorldBuilderSoundWindowPrivate;
	const FText Names[] = {LOCTEXT("Voice", "Voice"), LOCTEXT("Music", "Music"), LOCTEXT("Sound", "Sound")};
	const TCHAR* const Icons[] = {TEXT("FilmVoice"), TEXT("FilmMusic"), TEXT("FilmSound")};
	UHorizontalBox* const Row = Parts.Tree.ConstructWidget<UHorizontalBox>();
	M_RowButtons.Reset();
	for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(Tracks)); ++Index)
	{
		const EWorldBuilderFilmTrack Track = Tracks[Index];
		UWorldBuilderButton* const Button = Parts.MakePictureTextButton(Names[Index], LoadIcon(Icons[Index]), false,
			[Weak = TWeakObjectPtr<UW_WorldBuilderSoundWindow>(this), Track]
			{
				if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
				{
					Self->RunNextTick([Self, Track] { Self->SelectTrack(Track); });
				}
			});
		M_RowButtons.Add(Button);
		UOverlay* const Tile = Parts.Tree.ConstructWidget<UOverlay>();
		Tile->AddChildToOverlay(Button)->SetHorizontalAlignment(HAlign_Fill);
		UImage* const Stripe = Parts.Steel().MakeImage(RTSSteel::RoundedBrush(FLinearColor::White, FLinearColor::Transparent));
		Stripe->SetColorAndOpacity(UWorldBuilderTimeline::GetTrackColor(Track));
		UOverlaySlot* const StripeSlot = Tile->AddChildToOverlay(Parts.MakeSized(*Stripe, 0.f, StripeHeight));
		StripeSlot->SetVerticalAlignment(VAlign_Bottom);
		StripeSlot->SetHorizontalAlignment(HAlign_Fill);
		UHorizontalBoxSlot* const RowSlot = Row->AddChildToHorizontalBox(Tile);
		RowSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		RowSlot->SetPadding(FMargin(Index == 0 ? 0.f : ColumnGap, 0.f, 0.f, 0.f));
	}
	Body.AddChildToVerticalBox(Row);
}

void UW_WorldBuilderSoundWindow::BuildFooter(UVerticalBox& Body, const FWorldBuilderParts& Parts)
{
	using namespace WorldBuilderSoundWindowPrivate;
	const TWeakObjectPtr<UW_WorldBuilderSoundWindow> Weak(this);
	M_ErrorText = Parts.Steel().MakeText(FText(), RTSSteel::SmallSize, M_Skin.Warning());
	M_ErrorText->SetAutoWrapText(true);
	Body.AddChildToVerticalBox(M_ErrorText);
	UHorizontalBox* const Actions = Parts.Tree.ConstructWidget<UHorizontalBox>();
	UWorldBuilderButton* const Cancel = Parts.MakeButton(LOCTEXT("Cancel", "Cancel"), false, [Weak]
	{
		if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
		{
			Self->RunNextTick([Self] { Self->Cancel(); });
		}
	});
	M_Apply = Parts.MakeButton(LOCTEXT("Apply", "Apply"), true, [Weak]
	{
		if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
		{
			Self->RunNextTick([Self] { Self->Accept(); });
		}
	}, false);
	Actions->AddChildToHorizontalBox(Parts.MakeSized(*Cancel, CancelWidth, ActionHeight))->SetPadding(FMargin(0.f, 0.f, ColumnGap, 0.f));
	Actions->AddChildToHorizontalBox(Parts.MakeSized(*M_Apply, ApplyWidth, ActionHeight));
	UVerticalBoxSlot* const ActionSlot = Body.AddChildToVerticalBox(Actions);
	ActionSlot->SetPadding(FMargin(0.f, RowGap, 0.f, 0.f));
	ActionSlot->SetHorizontalAlignment(HAlign_Right);
}

void UW_WorldBuilderSoundWindow::BuildLevels(const FWorldBuilderParts& Parts)
{
	using namespace WorldBuilderSoundWindowPrivate;
	const FWorldBuilderImportSettings& Settings = M_Change.GetSettings();
	M_LevelPanel->ClearChildren();
	UHorizontalBox* const Row = Parts.Tree.ConstructWidget<UHorizontalBox>();
	M_LevelPanel->AddChildToVerticalBox(Row);
	FWorldBuilderNumberSetup Volume;
	Volume.Label = LOCTEXT("Volume", "Volume");
	Volume.Max = WorldBuilderFilmLimits::MaxVolume;
	Volume.Step = VolumeStep;
	Volume.Value = Settings.Volume;
	Volume.BoxScale = WorldBuilderNumberRow::PercentScale;
	Volume.Unit = LOCTEXT("Percent", "%");
	Volume.Action = [Weak = TWeakObjectPtr<UW_WorldBuilderSoundWindow>(this)](const float Value, const bool bFinal)
	{
		if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
		{
			Self->ChangeLevel(ELevel::Volume, Value, bFinal);
		}
	};
	WorldBuilderNumberRow::Add(Parts, *AddColumn(*Row, Parts, 0.f), Volume);
	AddFade(*Row, Parts, LOCTEXT("FadeIn", "Fade in"), ELevel::FadeIn, Settings.FadeIn);
	AddFade(*Row, Parts, LOCTEXT("FadeOut", "Fade out"), ELevel::FadeOut, Settings.FadeOut);
}

void UW_WorldBuilderSoundWindow::AddFade(UHorizontalBox& Row, const FWorldBuilderParts& Parts, const FText& Label, const ELevel Level,
                                       const float Value)
{
	using namespace WorldBuilderSoundWindowPrivate;
	FWorldBuilderSliderSetup Setup;
	Setup.Label = Label;
	Setup.Max = WorldBuilderFilmLimits::MaxFadeSeconds;
	Setup.Value = Value;
	Setup.Format = FormatFade;
	Setup.Action = [Weak = TWeakObjectPtr<UW_WorldBuilderSoundWindow>(this), Level](const float NewValue, const bool bFinal)
	{
		if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
		{
			Self->ChangeLevel(Level, NewValue, bFinal);
		}
	};
	Parts.AddSlider(*AddColumn(Row, Parts, ColumnGap), Setup);
}

bool UW_WorldBuilderSoundWindow::GetHasControls() const
{
	if (IsValid(M_EditBody) && IsValid(M_Name) && IsValid(M_Wave) && IsValid(M_LevelPanel) && IsValid(M_CheckPanel)
		&& IsValid(M_Apply) && IsValid(M_PlayPicture) && IsValid(M_PlayTip) && IsValid(M_Time) && IsValid(M_ErrorText))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("Sound window controls"), TEXT("GetHasControls"), this);
	return false;
}

bool UW_WorldBuilderSoundWindow::GetCanEdit() const
{
	return M_Change.GetIsReady() && not M_Change.GetIsPacking();
}

void UW_WorldBuilderSoundWindow::RefreshChoices()
{
	using namespace WorldBuilderSoundWindowPrivate;
	for (int32 Index = 0; Index < M_RowButtons.Num(); ++Index)
	{
		const bool bActive = Tracks[Index] == M_Change.GetSettings().Track;
		M_RowButtons[Index]->SetStyle(RTSSteel::ButtonLook(bActive ? M_Skin.ConfirmButton : M_Skin.Button));
	}
	M_CheckPanel->ClearChildren();
	M_CheckPanel->SetVisibility(M_Change.GetHasFile() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (not M_Change.GetHasFile())
	{
		return;
	}
	const FWorldBuilderParts Parts{*WidgetTree, M_Skin};
	Parts.AddCheck(*M_CheckPanel, LOCTEXT("LikeGame", "As loud as the sounds of the game"), M_Change.GetSettings().bIsLikeGame,
		[Weak = TWeakObjectPtr<UW_WorldBuilderSoundWindow>(this)]
		{
			if (UW_WorldBuilderSoundWindow* const Self = Weak.Get())
			{
				Self->RunNextTick([Self] { Self->ToggleLikeGame(); });
			}
		});
}

void UW_WorldBuilderSoundWindow::RefreshControls()
{
	if (not IsValid(WidgetTree) || not GetHasControls())
	{
		return;
	}
	if (bM_RebuildLevels)
	{
		bM_RebuildLevels = false;
		BuildLevels(FWorldBuilderParts{*WidgetTree, M_Skin});
	}
	if (bM_RefreshChoices)
	{
		bM_RefreshChoices = false;
		RefreshChoices();
	}
	M_EditBody->SetIsEnabled(GetCanEdit());
	M_Apply->SetIsEnabled(GetCanEdit());
	UTextBlock* const Caption = Cast<UTextBlock>(M_Apply->GetContent());
	if (IsValid(Caption))
	{
		Caption->SetText(M_Change.GetIsPacking() ? LOCTEXT("Working", "Working") : LOCTEXT("Apply", "Apply"));
	}
	M_ErrorText->SetText(M_MapError.IsEmpty() ? M_Change.GetError() : M_MapError);
	M_Wave->SetSource(M_Change.GetSamples(), M_Change.GetPeaks(), M_Change.M_PeakBlocks, M_Change.M_PeakBlockSize);
	M_Wave->SetSettings(M_Change.GetSettings());
	RefreshTransport();
}

void UW_WorldBuilderSoundWindow::RefreshTransport()
{
	using namespace WorldBuilderSoundWindowPrivate;
	const FWorldBuilderSampleRange Range = M_Change.GetSettings().Range;
	const int32 Current = M_Listen.bActive ? GetListeningFrame() : M_Listen.Paused.Get(Range.Start);
	const int32 Frame = FMath::Clamp(Current, Range.Start, Range.End);
	const FText Time = FText::Format(LOCTEXT("Time", "{0} / {1}"), FormatTime(Frame - Range.Start), FormatTime(Range.Num()));
	if (not M_Time->GetText().EqualTo(Time))
	{
		M_Time->SetText(Time);
	}
	M_Wave->SetPlayhead(M_Listen.bActive || M_Listen.Paused.IsSet() ? TOptional<int32>(Frame) : TOptional<int32>());
	if (bM_ShowPause != M_Listen.bActive)
	{
		bM_ShowPause = M_Listen.bActive;
		UTexture2D* const Icon = (bM_ShowPause ? M_PauseIcon : M_PlayIcon).Get();
		M_PlayPicture->SetBrush(IsValid(Icon) ? RTSSteel::WholeBrush(Icon) : RTSSteel::EmptyBrush());
		M_PlayTip->SetText(PlayTip(bM_ShowPause));
	}
}

void UW_WorldBuilderSoundWindow::ChangeLevel(const ELevel Level, const float Value, const bool bIsFinal)
{
	if (not bIsFinal || not GetCanEdit())
	{
		return;
	}
	const float OldFadeOut = M_Change.GetSettings().FadeOut;
	M_Change.Change([Level, Value](FWorldBuilderImportSettings& Settings)
	{
		switch (Level)
		{
		case ELevel::Volume: Settings.Volume = Value; break;
		case ELevel::FadeIn: Settings.FadeIn = Value; break;
		case ELevel::FadeOut: Settings.FadeOut = Value; break;
		}
	});
	const FWorldBuilderImportSettings& Settings = M_Change.GetSettings();
	const bool bFadeInLimited = Level == ELevel::FadeIn && (Settings.FadeIn != Value || Settings.FadeOut != OldFadeOut);
	const bool bFadeOutLimited = Level == ELevel::FadeOut && Settings.FadeOut != Value;
	bM_RebuildLevels |= bFadeInLimited || bFadeOutLimited;
	M_Listen.bRefresh = true;
	M_MapError = FText::GetEmpty();
}

void UW_WorldBuilderSoundWindow::SetRange(const FWorldBuilderSampleRange Range)
{
	M_Change.Change([Range](FWorldBuilderImportSettings& Settings) { Settings.Range = Range; });
	M_Listen.bRefresh = true;
	bM_RebuildLevels = true;
	M_MapError = FText::GetEmpty();
}

void UW_WorldBuilderSoundWindow::SelectTrack(const EWorldBuilderFilmTrack Track)
{
	M_Change.Change([Track](FWorldBuilderImportSettings& Settings) { Settings.Track = Track; });
	M_Listen.bRefresh = true;
	bM_RefreshChoices = true;
	M_MapError = FText::GetEmpty();
}

void UW_WorldBuilderSoundWindow::ToggleLikeGame()
{
	M_Change.Change([](FWorldBuilderImportSettings& Settings) { Settings.bIsLikeGame = not Settings.bIsLikeGame; });
	M_Listen.bRefresh = true;
	bM_RefreshChoices = true;
	M_MapError = FText::GetEmpty();
}

void UW_WorldBuilderSoundWindow::CutOffSilence()
{
	M_Change.CutOffSilence();
	M_Listen.bRefresh = true;
	bM_RebuildLevels = true;
	M_MapError = FText::GetEmpty();
}

void UW_WorldBuilderSoundWindow::RunNextTick(TFunction<void()> Action)
{
	M_NextTick.Add(MoveTemp(Action));
}

void UW_WorldBuilderSoundWindow::UpdateWidgets()
{
	if (bM_Closed)
	{
		return;
	}
	const bool bWasReady = M_Change.GetIsReady();
	M_Change.Update();
	if (not bWasReady && M_Change.GetIsReady())
	{
		bM_RebuildLevels = true;
		bM_RefreshChoices = true;
	}
	const TArray<TFunction<void()>> Actions = MoveTemp(M_NextTick);
	M_NextTick.Reset();
	for (const TFunction<void()>& Action : Actions)
	{
		Action();
		if (bM_Closed)
		{
			return;
		}
	}
	UpdateListening();
	RefreshControls();
	DeliverResult();
}

void UW_WorldBuilderSoundWindow::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdateWidgets();
}

void UW_WorldBuilderSoundWindow::NativeDestruct()
{
	StopListening();
	M_Listen.Requested.Reset();
	bM_Closed = true;
	M_NextTick.Reset();
	M_Change = FWorldBuilderSoundChange();
	if (IsValid(WidgetTree) && WidgetTree->RootWidget && GetHasControls())
	{
		M_Wave->SetSource({}, {});
	}
	Super::NativeDestruct();
}

void UW_WorldBuilderSoundWindow::Accept()
{
	if (bM_Closed)
	{
		return;
	}
	M_MapError = FText::GetEmpty();
	M_Change.Finish();
	DeliverResult();
}

void UW_WorldBuilderSoundWindow::ShowError(const FText& Error)
{
	M_MapError = Error;
}

void UW_WorldBuilderSoundWindow::Cancel()
{
	bM_Closed = true;
	StopListening();
	M_Listen.Requested.Reset();
	const TFunction<void()> Cancelled = OnCancel;
	if (Cancelled)
	{
		Cancelled();
	}
}

void UW_WorldBuilderSoundWindow::DeliverResult()
{
	const TFunction<void(const FWorldBuilderSoundWindowResult&)> Accepted = OnAccept;
	if (not Accepted)
	{
		return;
	}
	TOptional<FWorldBuilderOwnSound> Result = M_Change.TakeResult();
	if (Result.IsSet())
	{
		Accepted({MoveTemp(*Result), M_Change.GetStartMoved(), M_Change.MakeOrigin()});
	}
}

bool UW_WorldBuilderSoundWindow::GetHasPreview() const
{
	if (not M_Listen.bActive)
	{
		return false;
	}
	if (IsValid(M_Preview))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, TEXT("M_Preview"), TEXT("GetHasPreview"), this);
	return false;
}

void UW_WorldBuilderSoundWindow::StartListening(const int32 Frame)
{
	using namespace WorldBuilderSoundWindowPrivate;
	if (not GetCanEdit())
	{
		return;
	}
	if (not M_Change.GetIsGainReady())
	{
		M_Listen.Requested = Frame;
		return;
	}
	M_Listen.Requested.Reset();
	UWorld* const World = GetWorld();
	if (not IsValid(World) || not World->bAllowAudioPlayback || not World->GetAudioDeviceRaw())
	{
		return;
	}
	const FWorldBuilderImportSettings& Settings = M_Change.GetSettings();
	const FWorldBuilderSampleRange Range = Settings.Range;
	const int32 First = Frame >= Range.End ? Range.Start : FMath::Max(Frame, Range.Start);
	const float Gain = M_Change.GetGain();
	const auto& Samples = M_Change.GetSamples();
	const bool bCut = M_Change.GetHasFile() || Range.Num() != Samples->GetFrames() || Settings.FadeIn > 0.f || Settings.FadeOut > 0.f;
	StopListening();
	UWorldBuilderSampleWave* const Wave = UWorldBuilderSampleWave::Make(this, Samples, Settings, Gain, First, bCut);
	if (not IsValid(Wave))
	{
		return;
	}
	constexpr bool bPersistsAcrossLevels = false;
	constexpr bool bAutoDestroy = false;
	UAudioComponent* const Preview = UGameplayStatics::CreateSound2D(World, Wave, Settings.Volume, Pitch, 0.f, nullptr,
		bPersistsAcrossLevels, bAutoDestroy);
	if (not IsValid(Preview))
	{
		return;
	}
	Preview->bIsUISound = true;
	Preview->Play();
	M_Preview = Preview;
	M_Listen = {FPlatformTime::Seconds(), First, Range.End, {}, {}, true, false};
}

void UW_WorldBuilderSoundWindow::StopListening()
{
	if (GetHasPreview())
	{
		WorldBuilderSoundFinder::Stop(M_Preview);
	}
	M_Preview = nullptr;
	M_Listen.bActive = false;
	M_Listen.bRefresh = false;
}

void UW_WorldBuilderSoundWindow::TogglePlay()
{
	if (not GetCanEdit())
	{
		return;
	}
	if (M_Listen.bActive)
	{
		M_Listen.Requested.Reset();
		M_Listen.Paused = GetListeningFrame();
		StopListening();
		return;
	}
	if (M_Listen.Requested.IsSet())
	{
		M_Listen.Requested.Reset();
		return;
	}
	const FWorldBuilderSampleRange Range = M_Change.GetSettings().Range;
	const int32 Frame = M_Listen.Paused.Get(Range.Start);
	StartListening(Frame >= Range.End ? Range.Start : Frame);
}

int32 UW_WorldBuilderSoundWindow::GetListeningFrame() const
{
	using namespace WorldBuilderSoundWindowPrivate;
	const double Elapsed = (FPlatformTime::Seconds() - M_Listen.StartedAt) * SampleRate;
	return M_Listen.First + FMath::FloorToInt(FMath::Clamp(Elapsed, 0.0, static_cast<double>(M_Listen.End - M_Listen.First)));
}

void UW_WorldBuilderSoundWindow::UpdateListening()
{
	const bool bCanRestart = GetCanEdit() && M_Change.GetIsGainReady();
	if (bCanRestart && M_Listen.Requested.IsSet())
	{
		StartListening(*M_Listen.Requested);
		return;
	}
	if (not M_Listen.bActive)
	{
		return;
	}
	const int32 Frame = GetListeningFrame();
	if (Frame >= M_Listen.End || not GetHasPreview() || not M_Preview->IsPlaying())
	{
		StopListening();
		M_Listen.Paused.Reset();
		return;
	}
	if (bCanRestart && M_Listen.bRefresh)
	{
		const FWorldBuilderSampleRange Range = M_Change.GetSettings().Range;
		StartListening(Frame >= Range.End ? Range.Start : Frame);
	}
}

FReply UW_WorldBuilderSoundWindow::NativeOnMouseButtonDown(const FGeometry&, const FPointerEvent&)
{
	return FReply::Handled();
}

FReply UW_WorldBuilderSoundWindow::NativeOnMouseButtonUp(const FGeometry&, const FPointerEvent&)
{
	return FReply::Handled();
}

FReply UW_WorldBuilderSoundWindow::NativeOnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&)
{
	return FReply::Handled();
}

FReply UW_WorldBuilderSoundWindow::NativeOnMouseWheel(const FGeometry&, const FPointerEvent&)
{
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
