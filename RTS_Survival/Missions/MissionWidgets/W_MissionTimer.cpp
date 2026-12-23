#include "W_MissionTimer.h"

#include "W_MissionTimerPanel.h"
#include "Components/CanvasPanel.h"
#include "Components/RichTextBlock.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace MissionTimerWidget
{
	constexpr float TickIntervalSeconds = 1.0f;
	constexpr float MinimumVisibleTime = 0.0f;
	constexpr int32 SecondsPerMinute = 60;

	// Preserve creation order without keeping widgets or PIE worlds alive.
	TArray<TWeakObjectPtr<UW_MissionTimer>> LiveTimers;

	void ApplyTimerFont(URichTextBlock& TextBlock, const UFont& Roboto)
	{
		constexpr float FontSize = 14.f;
		FSlateFontInfo Font = TextBlock.GetCurrentDefaultTextStyle().Font;
		Font.FontObject = &Roboto;
		Font.TypefaceFontName = TEXT("Bold");
		Font.Size = FontSize;
		TextBlock.SetDefaultFont(Font);
	}
}

void UW_MissionTimer::InitMissionTimer(const FText& TimerText,
                                       float TimerInSeconds,
                                       const FMissionTimerLifetimeSettings& LifetimeSettings)
{
	if (not GetIsValidTimerText() || not GetIsValidClockText())
	{
		return;
	}

	M_MissionTimerLifetimeSettings = LifetimeSettings;
	M_NextLifetimeEntryIndex = 0;
	M_RemainingSeconds = FMath::Max(MissionTimerWidget::MinimumVisibleTime, TimerInSeconds);

	SetTimerDisplay(TimerText, FText::FromString(GetFormattedClockText()));
	StartCountdownTimer();
}

void UW_MissionTimer::SetVisibility(ESlateVisibility InVisibility)
{
	const bool bWasVisible = IsVisible();
	Super::SetVisibility(InVisibility);
	if (bWasVisible == IsVisible() || not MissionTimerWidget::LiveTimers.Contains(this))
	{
		return;
	}

	// Counterattack cinematics temporarily collapse the countdown between waves.
	RepackTimerStack();
}

void UW_MissionTimer::RemoveFromParent()
{
	// Slate can retain the removed widget until after the next layout pass.
	LeaveTimerStack();
	Super::RemoveFromParent();
}

void UW_MissionTimer::NativeDestruct()
{
	LeaveTimerStack();
	DestroyWidgetAndStopTimer();
	Super::NativeDestruct();
}

void UW_MissionTimer::OnMissionTimerTick()
{
	M_RemainingSeconds = FMath::Max(MissionTimerWidget::MinimumVisibleTime,
	                                M_RemainingSeconds - MissionTimerWidget::TickIntervalSeconds);
	UpdateClockTextFromRemainingSeconds();

	if (M_RemainingSeconds > MissionTimerWidget::MinimumVisibleTime)
	{
		return;
	}

	HandleTimerExpired();
}

void UW_MissionTimer::HandleTimerExpired()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CountdownTimerHandle);
	}

	if (not M_MissionTimerLifetimeSettings.M_TimerLifetimes.IsValidIndex(M_NextLifetimeEntryIndex))
	{
		DestroyWidgetAndStopTimer();
		RemoveFromParent();
		return;
	}

	const FTimerLifeTime& NextTimerLifeTime = M_MissionTimerLifetimeSettings.M_TimerLifetimes[M_NextLifetimeEntryIndex];
	++M_NextLifetimeEntryIndex;

	M_RemainingSeconds = FMath::Max(MissionTimerWidget::MinimumVisibleTime, NextTimerLifeTime.M_Time);
	SetTimerDisplay(NextTimerLifeTime.M_TimerText, FText::FromString(GetFormattedClockText()));
	StartCountdownTimer();
}

void UW_MissionTimer::SetTimerDisplay(const FText& TimerText, const FText& ClockText)
{
	if (not GetIsValidTimerText() || not GetIsValidClockText())
	{
		return;
	}

	const bool bNewTimer = not MissionTimerWidget::LiveTimers.Contains(this);
	if (bNewTimer)
	{
		if (const UFont* Roboto = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto")))
		{
			MissionTimerWidget::ApplyTimerFont(*M_TimerText, *Roboto);
			MissionTimerWidget::ApplyTimerFont(*M_ClockText, *Roboto);
		}
		MissionTimerWidget::LiveTimers.Add(this);
	}

	SetClockDisplay(ClockText);
	if (not bNewTimer && M_TimerText->GetText().EqualTo(TimerText))
	{
		return;
	}

	M_TimerText->SetText(TimerText);
	RepackTimerStack();
}

void UW_MissionTimer::LeaveTimerStack()
{
	if (MissionTimerWidget::LiveTimers.Remove(this) > 0)
	{
		RestorePrimaryPlate();
		RepackTimerStack();
	}
}

void UW_MissionTimer::RepackTimerStack()
{
	MissionTimerWidget::LiveTimers.RemoveAll([](const TWeakObjectPtr<UW_MissionTimer>& Timer)
	{
		return not Timer.IsValid();
	});

	// The outgoing primary may already have left LiveTimers. Transfer its panel on promotion.
	UW_MissionTimerPanel* Panel = UW_MissionTimerPanel::FindOn(*this);
	TArray<UW_MissionTimer*> VisibleTimers;
	const auto Snapshot = MissionTimerWidget::LiveTimers;
	for (const TWeakObjectPtr<UW_MissionTimer>& Entry : Snapshot)
	{
		UW_MissionTimer* const Timer = Entry.Get();
		if (not Timer || Timer->GetWorld() != GetWorld() || Timer->GetOwningLocalPlayer() != GetOwningLocalPlayer())
		{
			continue;
		}

		if (not Panel)
		{
			Panel = UW_MissionTimerPanel::FindOn(*Timer);
		}
		Timer->RestorePrimaryPlate();
		if (Timer->IsVisible())
		{
			VisibleTimers.Add(Timer);
		}
	}

	UCanvasPanel* Canvas = VisibleTimers.IsEmpty() ? nullptr : Cast<UCanvasPanel>(VisibleTimers[0]->GetRootWidget());
	if (not IsValid(Canvas))
	{
		if (Panel)
		{
			Panel->RemoveFromParent();
		}
		return;
	}
	if (not Panel && VisibleTimers.Num() > 1)
	{
		APlayerController* Owner = VisibleTimers[0]->GetOwningPlayer();
		Panel = IsValid(Owner) ? CreateWidget<UW_MissionTimerPanel>(Owner)
		                       : CreateWidget<UW_MissionTimerPanel>(VisibleTimers[0]);
	}
	if (not IsValid(Panel))
	{
		return;
	}

	Panel->AttachTo(*Canvas);
	if (Panel->GetParent() != Canvas || VisibleTimers.Num() == 1)
	{
		Panel->Close();
		return;
	}
	Panel->BeginRows();
	for (int32 Index = 1; Index < VisibleTimers.Num(); ++Index)
	{
		VisibleTimers[Index]->ShowInPanel(*Panel);
	}
}

void UW_MissionTimer::ShowInPanel(UW_MissionTimerPanel& Panel)
{
	UWidget* Root = GetRootWidget();
	if (not IsValid(Root) || not GetIsValidTimerText() || not GetIsValidClockText())
	{
		return;
	}

	URichTextBlock* Readout = Panel.AddRow(*M_TimerText, *M_ClockText);
	if (not IsValid(Readout))
	{
		return;
	}
	M_PanelClock = Readout;
	M_PlateVisibility = Root->GetVisibility();
	// Keep the outer widget visible to callers and the stack even while its original plate is suppressed.
	Root->SetVisibility(ESlateVisibility::Collapsed);
}

void UW_MissionTimer::RestorePrimaryPlate()
{
	M_PanelClock.Reset();
	if (not M_PlateVisibility.IsSet())
	{
		return;
	}
	if (UWidget* Root = GetRootWidget())
	{
		Root->SetVisibility(M_PlateVisibility.GetValue());
	}
	M_PlateVisibility.Reset();
}

void UW_MissionTimer::SetClockDisplay(const FText& ClockText) const
{
	M_ClockText->SetText(ClockText);
	if (URichTextBlock* Readout = M_PanelClock.Get())
	{
		Readout->SetText(ClockText);
	}
}

void UW_MissionTimer::UpdateClockTextFromRemainingSeconds() const
{
	if (not GetIsValidClockText())
	{
		return;
	}

	SetClockDisplay(FText::FromString(GetFormattedClockText()));
}

FString UW_MissionTimer::GetFormattedClockText() const
{
	const int32 RemainingTotalSeconds = FMath::Max(0, FMath::CeilToInt(M_RemainingSeconds));
	const int32 RemainingMinutes = RemainingTotalSeconds / MissionTimerWidget::SecondsPerMinute;
	const int32 RemainingSeconds = RemainingTotalSeconds % MissionTimerWidget::SecondsPerMinute;

	if (RemainingMinutes > 0)
	{
		return FString::Printf(TEXT("%d:%02d"), RemainingMinutes, RemainingSeconds);
	}

	if (RemainingSeconds < 10)
	{
		return FString::Printf(TEXT("0%d"), RemainingSeconds);
	}

	return FString::Printf(TEXT("%d"), RemainingSeconds);
}

void UW_MissionTimer::StartCountdownTimer()
{
	if (not GetWorld())
	{
		RTSFunctionLibrary::ReportError("Mission timer widget could not start countdown: invalid world.");
		return;
	}

	if (M_RemainingSeconds <= MissionTimerWidget::MinimumVisibleTime)
	{
		HandleTimerExpired();
		return;
	}

	GetWorld()->GetTimerManager().SetTimer(
		M_CountdownTimerHandle,
		this,
		&UW_MissionTimer::OnMissionTimerTick,
		MissionTimerWidget::TickIntervalSeconds,
		true);
}

void UW_MissionTimer::DestroyWidgetAndStopTimer()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CountdownTimerHandle);
	}
}

bool UW_MissionTimer::GetIsValidTimerText() const
{
	if (IsValid(M_TimerText))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("Mission timer widget has invalid M_TimerText on: " + GetName());
	return false;
}

bool UW_MissionTimer::GetIsValidClockText() const
{
	if (IsValid(M_ClockText))
	{
		return true;
	}

	RTSFunctionLibrary::ReportError("Mission timer widget has invalid M_ClockText on: " + GetName());
	return false;
}
