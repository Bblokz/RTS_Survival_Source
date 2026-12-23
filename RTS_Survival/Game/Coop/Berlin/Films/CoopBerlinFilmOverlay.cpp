#include "CoopBerlinFilmOverlay.h"

#include "Blueprint/GameViewportSubsystem.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Game/Net/Lobby/UI/W_CoopScreen.h"
#include "RTS_Survival/GameUI/CameraTour/W_MissionCameraTour.h"
#include "RTS_Survival/GameUI/CinematicOverlay/W_CinematicOverlay.h"
#include "RTS_Survival/GameUI/HoldToConfirm/W_HoldToSkip.h"
#include "RTS_Survival/GameUI/LocationIntro/W_LocationIntro.h"
#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/SubtitleStyleDefaults.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/PlayerAudioController/PlayerAudioController.h"
#include "RTS_Survival/Player/PortraitManager/PortraitManager.h"

namespace BerlinFilmUI
{
	const FName Ballot(TEXT("SkipVotes"));
	constexpr int32 FontSize = 15;

	/** The film's own single-player widgets, added while the HUD is suspended. */
	bool BelongsToFilm(const UUserWidget& Panel)
	{
		return Panel.IsA<UW_HoldToSkip>() || Panel.IsA<UW_LocationIntro>() || Panel.IsA<UW_MissionCameraTour>()
			|| Panel.IsA<UW_CinematicOverlay>();
	}
}

UCoopBerlinFilmOverlay::UCoopBerlinFilmOverlay(const FObjectInitializer& Initializer)
	: Super(Initializer)
{
	using namespace BerlinFilmUI;
	static ConstructorHelpers::FObjectFinder<UFont> Readable(SubtitleStyleDefaults::ReadableFontPath);
	M_BallotFont = Readable.Succeeded()
		? FSlateFontInfo(Readable.Object.Get(), FontSize, FName(SubtitleStyleDefaults::ReadableTypeface))
		: FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), FontSize);
}

void UCoopBerlinFilmOverlay::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	UCanvasPanel* const Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	M_Ballot = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), BerlinFilmUI::Ballot);
	M_Ballot->SetFont(M_BallotFont);
	M_Ballot->SetColorAndOpacity(FSlateColor(FLinearColor::White));
	// The take-off shot has no bars, so the line can stand on a bright runway.
	constexpr float ShadowOpacity = 0.75f;
	M_Ballot->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, ShadowOpacity));
	M_Ballot->SetShadowOffset(FVector2D(1.5, 1.5));

	// Centred right above the hold prompt: still inside the bottom bar and below the captions.
	constexpr float Centre = 0.5f;
	constexpr float RowAbovePrompt = -86.f;
	UCanvasPanelSlot* const BallotSlot = Canvas->AddChildToCanvas(M_Ballot);
	BallotSlot->SetAnchors(FAnchors(Centre, 1.f));
	BallotSlot->SetAlignment(FVector2D(Centre, Centre));
	BallotSlot->SetPosition(FVector2D(0.f, RowAbovePrompt));
	BallotSlot->SetAutoSize(true);
}

void UCoopBerlinFilmOverlay::Present_Implementation(const FText& Ballot)
{
	if (IsValid(M_Ballot))
	{
		M_Ballot->SetText(Ballot);
	}
}

void UCoopBerlinFilmOverlay::MatchPrompt(const FSlateFontInfo& Font)
{
	if (IsValid(M_Ballot) && Font.HasValidFont())
	{
		M_Ballot->SetFont(Font);
	}
}

void UCoopBerlinFilmOverlay::SuspendPanel(UWidget* Widget, ULocalPlayer* LocalPlayer)
{
	auto* const Panel = Cast<UUserWidget>(Widget);
	if (not bM_ScreenTaken || not IsValid(Panel) || Panel->GetWorld() != GetWorld() || Panel == this
		|| Panel->IsA<UW_CoopScreen>() || BerlinFilmUI::BelongsToFilm(*Panel) || not Panel->IsInViewport()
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
	if (auto* Audio = Viewer->GetPlayerAudioController(); IsValid(Audio))
	{
		Audio->SetSuppressRegularVoiceLines(true);
	}
	// Holding the line back would block the shared voice channel for the lines the film speaks itself.
	auto* Portraits = Viewer->GetPlayerPortraitManager();
	if (IsValid(Portraits) && Portraits->GetIsPortraitPlaying())
	{
		Portraits->StopCurrentPortraitPlayback();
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
