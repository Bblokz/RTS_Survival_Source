#include "RTSPauseNotice.h"
#include "W_PauseNotice.h"
#include "RTS_Survival/Player/CPPController.h"

void FRTSPauseNotice::Show(ACPPController& Viewer, const FText& Who, const FText& Hint)
{
	auto* Widget = M_Widget.Get();
	if (not Widget)
	{
		Widget = CreateWidget<UW_PauseNotice>(&Viewer, UW_PauseNotice::StaticClass());
		M_Widget = Widget;
	}
	if (not Widget)
	{
		return;
	}
	if (not Widget->IsInViewport())
	{
		// Above the HUD and its timers, below the cursor icons (100), the tactical map (400) and every menu.
		constexpr int32 AboveHud = 12;
		Widget->AddToViewport(AboveHud);
	}
	Widget->SetLines(Who, Hint);
}

void FRTSPauseNotice::Hide()
{
	if (auto* const Widget = M_Widget.Get())
	{
		Widget->RemoveFromParent();
	}
	M_Widget.Reset();
}

FText FRTSPauseNotice::Describe(const bool bOwnPause, const bool bViewerIsHost, const FString& OtherName)
{
	if (bOwnPause)
	{
		return NSLOCTEXT("CoopPause", "ByYou", "Paused by you");
	}
	if (not OtherName.IsEmpty())
	{
		return FText::Format(NSLOCTEXT("CoopPause", "ByName", "Paused by {0}"), FText::FromString(OtherName));
	}
	return bViewerIsHost ? NSLOCTEXT("CoopPause", "ByGuest", "Paused by the other player")
		: NSLOCTEXT("CoopPause", "ByHost", "Paused by the host");
}
