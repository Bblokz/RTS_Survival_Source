#include "CoopBerlinFilmOverlay.h"

#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Game/Net/Lobby/UI/W_CoopScreen.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"
#include "Styling/CoreStyle.h"
#include "CoopBerlinSpeech.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BerlinFilmUI
{
	const FName Caption(TEXT("FilmCaption"));
	const FName Ballot(TEXT("SkipVotes"));
	constexpr float BarFraction = 0.13f;
	constexpr float Bottom = 1.f - BarFraction;

	void Stretch(UCanvasPanel& Canvas, UWidget& Widget, const FAnchors& Anchors)
	{
		UCanvasPanelSlot* const PanelSlot = Canvas.AddChildToCanvas(&Widget);
		PanelSlot->SetAnchors(Anchors);
		PanelSlot->SetOffsets(FMargin(0.f));
	}

	void AddBar(UWidgetTree& Tree, UCanvasPanel& Canvas, const float Top)
	{
		UBorder* const Bar = Tree.ConstructWidget<UBorder>();
		Bar->SetBrushColor(FLinearColor::Black);
		Stretch(Canvas, *Bar, FAnchors(0.f, Top, 1.f, Top + BarFraction));
	}

	UTextBlock* AddText(UWidgetTree& Tree, const FName Name)
	{
		constexpr float FontSize = 25.f;
		UTextBlock* const Label = Tree.ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FontSize));
		Label->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		Label->SetJustification(ETextJustify::Center);
		return Label;
	}
}

void UCoopBerlinFilmOverlay::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	using namespace BerlinFilmUI;
	UCanvasPanel* const Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	AddBar(*WidgetTree, *Canvas, 0.f);
	AddBar(*WidgetTree, *Canvas, Bottom);

	constexpr float Margin = 0.055f;
	constexpr float Inset = 0.012f;
	UTextBlock* const Label = AddText(*WidgetTree, Caption);
	Label->SetAutoWrapText(true);
	Stretch(*Canvas, *Label, FAnchors(Margin, Inset, 1.f - Margin, BarFraction));

	// The shared hold widget anchors its progress bar at bottom centre.
	constexpr float Centre = 0.5f;
	constexpr float RightOfPrompt = 216.f;
	constexpr float PromptRow = -64.f;
	UCanvasPanelSlot* const VoteSlot = Canvas->AddChildToCanvas(AddText(*WidgetTree, Ballot));
	VoteSlot->SetAnchors(FAnchors(Centre, 1.f));
	VoteSlot->SetAlignment(FVector2D(Centre, Centre));
	VoteSlot->SetPosition(FVector2D(RightOfPrompt, PromptRow));
	VoteSlot->SetAutoSize(true);
}

void UCoopBerlinFilmOverlay::Present_Implementation(const int32 Votes, const FText& Subtitle)
{
	if (auto* Label = Cast<UTextBlock>(WidgetTree->FindWidget(BerlinFilmUI::Caption)))
	{
		Label->SetText(Subtitle);
	}
	if (auto* Count = Cast<UTextBlock>(WidgetTree->FindWidget(BerlinFilmUI::Ballot)))
	{
		Count->SetText(FText::Format(NSLOCTEXT("BerlinFilm", "Votes", "{0}/2"), FText::AsNumber(Votes)));
	}
}

void UCoopBerlinFilmOverlay::SuspendPanel(UWidget* Widget, ULocalPlayer* LocalPlayer)
{
	auto* const Panel = Cast<UUserWidget>(Widget);
	if (not bM_ScreenTaken || not IsValid(Panel) || Panel->GetWorld() != GetWorld() || Panel == this
		|| Panel->IsA<UW_CoopScreen>() || Panel->IsA<UW_HoldToSkip>() || not Panel->IsInViewport()
		|| (LocalPlayer && LocalPlayer != GetOwningLocalPlayer())
		|| (Panel->GetOwningPlayer() && Panel->GetOwningPlayer() != GetOwningPlayer()))
	{
		return;
	}
	M_SavedPanels.Add(Panel, Panel->GetVisibility());
	Panel->SetVisibility(SuspendedLook);
}

void UCoopBerlinFilmOverlay::SuspendSpeech()
{
	auto* Viewer = Cast<ACPPController>(GetOwningPlayer());
	if (not IsValid(Viewer))
	{
		return;
	}
	auto* Audio = Viewer->GetPlayerAudioController();
	if (IsValid(Audio))
	{
		Audio->SetSuppressRegularVoiceLines(true);
	}
	auto* Voice = CoopBerlinSpeech::FindVoice(*Viewer);
	if (Voice && Voice->IsPlaying() && Voice->GetPlayState() != EAudioComponentPlayState::Paused)
	{
		M_PausedVoice = Voice;
		Voice->SetPaused(true);
	}
	auto* Portraits = Viewer->GetPlayerPortraitManager();
	if (not IsValid(Portraits) || not Portraits->GetIsPortraitPlaying())
	{
		return;
	}
	// The shared manager advances its queue by a private reflected duration timer, independently of audio.
	const auto* Property = FindFProperty<FStructProperty>(Portraits->GetClass(), TEXT("M_CurrentPortraitTimerHandle"));
	if (not Property || Property->Struct != StaticStruct<FTimerHandle>())
	{
		RTSFunctionLibrary::ReportError(TEXT("Coop Berlin could not suspend the portrait duration timer."));
		return;
	}
	const auto Handle = *Property->ContainerPtrToValuePtr<FTimerHandle>(Portraits);
	auto& Timers = GetWorld()->GetTimerManager();
	if (Timers.IsTimerActive(Handle))
	{
		M_PausedPortrait = Handle;
		Timers.PauseTimer(Handle);
	}
}

void UCoopBerlinFilmOverlay::ResumeSpeech()
{
	auto* Viewer = Cast<ACPPController>(GetOwningPlayer());
	auto* Audio = IsValid(Viewer) ? Viewer->GetPlayerAudioController() : nullptr;
	if (IsValid(Audio))
	{
		Audio->SetSuppressRegularVoiceLines(false);
	}
	if (auto* Voice = M_PausedVoice.Get(); Voice && Voice->GetPlayState() == EAudioComponentPlayState::Paused)
	{
		Voice->SetPaused(false);
	}
	M_PausedVoice.Reset();
	if (M_PausedPortrait.IsValid() && GetWorld())
	{
		GetWorld()->GetTimerManager().UnPauseTimer(M_PausedPortrait);
		M_PausedPortrait.Invalidate();
	}
}

void UCoopBerlinFilmOverlay::TakeScreen_Implementation()
{
	APlayerController* const Player = GetOwningPlayer();
	if (bM_ScreenTaken || not IsValid(Player))
	{
		return;
	}
	bM_ScreenTaken = true;
	SuspendSpeech();
	bM_ShowCursor = Player->bShowMouseCursor;
	Player->SetShowMouseCursor(false);
	if (AHUD* const Hud = Player->GetHUD(); IsValid(Hud))
	{
		M_SavedHud = Hud;
		bM_ShowHud = Hud->bShowHUD;
		Hud->bShowHUD = false;
	}
	// A reconnect can construct the gameplay HUD after it seeks into a running film.
	if (auto* Viewport = UGameViewportSubsystem::Get())
	{
		Viewport->OnWidgetAdded.AddUObject(this, &ThisClass::SuspendPanel);
	}
	TArray<UUserWidget*> Panels;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, Panels, UUserWidget::StaticClass(), true);
	for (UUserWidget* const Panel : Panels)
	{
		SuspendPanel(Panel, nullptr);
	}
}

void UCoopBerlinFilmOverlay::ReleaseScreen_Implementation()
{
	if (not bM_ScreenTaken)
	{
		return;
	}
	bM_ScreenTaken = false;
	ResumeSpeech();
	if (auto* Viewport = UGameViewportSubsystem::Get())
	{
		Viewport->OnWidgetAdded.RemoveAll(this);
	}
	const auto Panels = MoveTemp(M_SavedPanels);
	for (const auto& Entry : Panels)
	{
		// The Archive is added while a film runs and collapses itself right after: its own later choice wins.
		if (auto* Panel = Entry.Key.Get(); Panel && Panel->IsInViewport() && Panel->GetVisibility() == SuspendedLook)
		{
			Panel->SetVisibility(Entry.Value);
		}
	}
	APlayerController* const Player = GetOwningPlayer();
	if (not IsValid(Player))
	{
		return;
	}
	Player->SetShowMouseCursor(bM_ShowCursor);
	if (AHUD* const Hud = Player->GetHUD(); IsValid(Hud) && Hud == M_SavedHud.Get())
	{
		Hud->bShowHUD = bM_ShowHud;
	}
	M_SavedHud.Reset();
}

void UCoopBerlinFilmOverlay::NativeDestruct()
{
	ReleaseScreen_Implementation();
	Super::NativeDestruct();
}
