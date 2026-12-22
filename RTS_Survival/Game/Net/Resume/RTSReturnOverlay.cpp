#include "RTSReturnLobby.h"
#include "RTSResumeSession.h"
#include "../Lobby/RTSLobbyService.h"
#include "../Start/RTSMatchStart.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace RTSReturnOverlay
{
	static FReply Click(const TWeakObjectPtr<UWorld> Weak, const FString& Action)
	{
		auto* const World = Weak.Get();
		auto* const Lobby = URTSLobbyService::Active(World);
		if (not Lobby || not Lobby->Return)
		{
			return FReply::Handled();
		}
		if (Action == TEXT("Leave") || Action == TEXT("Back"))
		{
			Lobby->Leave(TEXT("Match left"));
			return FReply::Handled();
		}
		auto* const Start = FRTSMatchStart::Find(World);
		if (not Start || not Start->bHost || not Start->Resume)
		{
			return FReply::Handled();
		}
		auto& Session = *Start->Resume;
		if (Action == TEXT("End Wait") && Session.Host.CanEnd() && not Session.Host.Grant.bRivals)
		{
			Session.bEnd = true;
		}
		else if (Action == TEXT("Open Return Window") && Session.Host.Open(RTSStart::Now()))
		{
			Session.Providers->FenceOrders(true);
		}
		else if (Action == TEXT("P1") || Action == TEXT("P2"))
		{
			Session.Focus(Action == TEXT("P1") ? FRTSMatchSlots::Host : FRTSMatchSlots::Guest);
		}
		return FReply::Handled();
	}

	static TSharedRef<SWidget> Make(UWorld& World, FRTSReturnLobby& Lobby)
	{
		const TWeakPtr<FRTSReturnLobby> Weak = Lobby.AsShared();
		const TWeakObjectPtr<UWorld> Source(&World);
		auto Row = SNew(SHorizontalBox);
		constexpr float Margin = 6.f;
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Margin)
		[
			SNew(STextBlock).Text_Lambda([Weak]()
			{
				const auto Live = Weak.Pin();
				return Live ? FText::FromString(Live->Status) : FText::GetEmpty();
			})
		];
		TArray<FString> Buttons;
		Lobby.Actions.ParseIntoArray(Buttons, TEXT("|"));
		for (const FString& Label : Buttons)
		{
			Row->AddSlot().AutoWidth().Padding(Margin)
			[
				SNew(SButton).Text(FText::FromString(Label)).OnClicked_Lambda([Source, Label]()
				{
					return Click(Source, Label);
				})
			];
		}
		return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Visibility(EVisibility::SelfHitTestInvisible)
		[
			SNew(SBorder).Padding(Margin)[Row]
		];
	}
}

void FRTSReturnLobby::Remove(UWorld& World)
{
	if (auto* const Viewport = World.GetGameViewport(); Viewport && Overlay)
	{
		Viewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	}
	Overlay.Reset();
	Actions.Reset();
}

void FRTSReturnLobby::Update(UWorld& World, FRTSResumeSession* Session, const bool bHost)
{
	auto* const Viewport = World.GetGameViewport();
	if (not Viewport || IsRunningCommandlet() || not FApp::CanEverRender())
	{
		return;
	}
	FString Buttons;
	if (not bHost && bRetrying)
	{
		Buttons = TEXT("Back");
		Status = TEXT("Connection lost. Retrying reserved match...");
	}
	else if (bHost && Session && Session->Host.Phase == ERTSReturnPhase::Delegated && Session->Host.Grant.bRivals)
	{
		Status = TEXT("The other player left the match");
		Buttons = TEXT("Leave");
	}
	else if (bHost && Session && Session->Host.Phase == ERTSReturnPhase::Delegated)
	{
		Status = FString::Printf(TEXT("Controlling both armies   Focus P%u"), Session->Host.Grant.Focus);
		Buttons = TEXT("P1|P2|Open Return Window|Leave");
	}
	else if (bHost && Session && not Session->Host.Playing())
	{
		const auto& Host = Session->Host;
		const auto Seconds = FMath::Max<int64>(0, Host.Deadline - RTSStart::Now() + RTSStart::Second - 1) / RTSStart::Second;
		Status = FString::Printf(TEXT("Waiting for %s   %lld s   Restored %u/%d"), *Name, Seconds,
			Session->Writer.Section, RTSResumeWire::Sections);
		// Ending the wait makes a rival lose: that rival keeps its full time to come back.
		Buttons = Host.CanEnd() && not Host.Grant.bRivals ? TEXT("End Wait|Leave") : TEXT("Leave");
	}
	if (Buttons == Actions && ShownIn.Get() == &World)
	{
		return;
	}
	Remove(World);
	ShownIn = &World;
	if (not Buttons.IsEmpty())
	{
		Actions = Buttons;
		Overlay = RTSReturnOverlay::Make(World, *this);
		constexpr int32 AboveHud = 10000;
		Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), AboveHud);
	}
}
